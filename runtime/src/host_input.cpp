#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xinput.h>
#else
#include <SDL3/SDL.h>
#endif

#include "runtime/host.h"
#include "runtime/log.h"

namespace host {

namespace {

void press(uint16_t* b, uint32_t offset, uint16_t mask, uint32_t pressure) {
    b[offset] |= mask;
    if (pressure) b[pressure] = 0xFF;
}

void stick(int sx, int sy, int deadzone, uint16_t& ox, uint16_t& oy) {
    float x = static_cast<float>(sx), y = static_cast<float>(sy);
    float mag = std::sqrt(x * x + y * y);
    if (mag <= deadzone) {
        ox = oy = 128;
        return;
    }
    float scale = (std::min(mag, 32767.0f) - deadzone) / (32767.0f - deadzone) / mag;
    x *= scale;
    y *= scale;
    ox = static_cast<uint16_t>(std::clamp(static_cast<int>(std::lround(128.0f + x * 127.0f)), 0, 255));
    oy = static_cast<uint16_t>(std::clamp(static_cast<int>(std::lround(128.0f - y * 127.0f)), 0, 255));
}

#ifdef _WIN32

using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);

XInputGetStateFn g_xinput = nullptr;
std::once_flag g_once;

void load() {
    const wchar_t* names[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
    for (const wchar_t* n : names) {
        if (HMODULE m = LoadLibraryW(n)) {
            g_xinput = reinterpret_cast<XInputGetStateFn>(GetProcAddress(m, "XInputGetState"));
            if (g_xinput) return;
        }
    }
}

bool focused() {
    HWND w = GetForegroundWindow();
    if (!w) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

bool key(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

int g_slot = -1;
ULONGLONG g_next_scan = 0;

/* Scripted pad, Windows side.
 *
 * PS3BASE_VPAD_SCRIPT exists on POSIX through SDL's virtual joystick, which is
 * what a container without /dev/uinput needs. Windows has no such device and no
 * SDL here, so the same script syntax is applied DIRECTLY to the pad bytes at
 * the end of poll_pad. It is the only way to drive a Windows build on a machine
 * with no controller -- and therefore the only way to reach a menu under Wine.
 *
 * Format, unchanged: "name@at:hold,..." in seconds, e.g.
 *   PS3BASE_VPAD_SCRIPT="start@20:0.3,cross@24:0.3"
 * The clock starts at the first poll, like the POSIX version. */
struct ScriptPress {
    int button = -1;
    double at = 0, hold = 0;
    int axis_byte = -1;  /* 0.8.228.0 stick scripts: index into b[] (4=rx,5=ry,6=lx,7=ly) */
    uint16_t axis_val = 128;  /* 0 = min, 255 = max (meme convention que le chemin SDL) */
};
std::vector<ScriptPress> g_script;
bool g_script_loaded = false;
ULONGLONG g_script_t0 = 0;

/* PS3BASE_VPAD_FILE=<path>: the SAME script syntax, but read from a file that is
 * re-read whenever it changes, and replayed from the moment it changed. WHY: on a
 * console the only way to drive the game without a person at the pad is to drop
 * that file through the Device Portal, and a script read once at start-up cannot
 * follow a menu into the world. The real pad keeps working throughout -- the
 * script ADDS presses, it never replaces the pad. */
bool reload_script_file() {
    const char* path = std::getenv("PS3BASE_VPAD_FILE");
    /* ONE-SHOT instrumentation: is the variable seen at all? */
    static bool told = false;
    if (!told) {
        told = true;
        LOG_INFO("input", "reload_script_file: first call, PS3BASE_VPAD_FILE='%s'", path ? path : "(unset)");
    }
    if (!path || !*path) return false;
    static uint64_t last_size = 0;
    static uint64_t last_time = 0;
    struct Stat { uint64_t size, time; };
    Stat st{0, 0};
    {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) {
            /* Is the file missing, or unreadable from the container? The Windows
             * error code says which (measured need: three attempts produced no line
             * at all until the variable and this error were both logged). */
            static bool told_err = false;
            if (!told_err) {
                told_err = true;
                LOG_WARN("input", "vpad: cannot stat '%s' (GetLastError %lu)", path,
                         (unsigned long)GetLastError());
            }
            return false;
        }
        st.size = (uint64_t(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
        st.time = (uint64_t(fad.ftLastWriteTime.dwHighDateTime) << 32) | fad.ftLastWriteTime.dwLowDateTime;
    }
    if (st.size == last_size && st.time == last_time) return false;
    last_size = st.size;
    last_time = st.time;
    FILE* f = std::fopen(path, "rb");
    if (!f) {
        static bool told_open = false;
        if (!told_open) {
            told_open = true;
            LOG_WARN("input", "vpad: cannot open '%s' (GetLastError %lu)", path, (unsigned long)GetLastError());
        }
        return false;
    }
    LOG_INFO("input", "vpad: reading '%s' (%llu bytes)", path, (unsigned long long)st.size);
    std::string text;
    char buf[512];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
    std::fclose(f);
    g_script.clear();
    g_script_t0 = 0;   /* the times in the file are relative to THIS change */
    g_script_loaded = true;
    size_t pos = 0;
    struct B { const char* n; int button; };
    static const B names[] = {
        {"cross", 0}, {"circle", 1}, {"square", 2}, {"triangle", 3},
        {"start", 4}, {"select", 5}, {"up", 6}, {"down", 7}, {"left", 8}, {"right", 9},
        {"l1", 10}, {"r1", 11}, {"l2", 12}, {"r2", 13}, {"l3", 14}, {"r3", 15},
    };
    /* 0.8.228.0 sticks in file scripts (test infrastructure only):
     * the Windows file parser knew buttons only, so a scripted run could
     * not walk with the left stick or turn the camera with the right stick
     * without D-pad presses acting in menus. Same names/bytes as the SDL
     * vscript path (b[6]=LX, b[7]=LY, b[4]=RX, b[5]=RY; - = 0, + = 255). */
    struct A { const char* n; int byte; uint16_t val; };
    static const A axes[] = {
        {"lx-", 6, 0}, {"lx+", 6, 255}, {"ly-", 7, 0}, {"ly+", 7, 255},
        {"rx-", 4, 0}, {"rx+", 4, 255}, {"ry-", 5, 0}, {"ry+", 5, 255},
    };
    while (pos < text.size()) {
        size_t end = text.find(',', pos);
        if (end == std::string::npos) end = text.size();
        const std::string item = text.substr(pos, end - pos);
        pos = end + 1;
        const size_t at = item.find('@');
        if (at == std::string::npos) continue;
        const std::string name = item.substr(0, at);
        const std::string when = item.substr(at + 1);
        const size_t colon = when.find(':');
        int button = -1;
        for (const B& b : names) if (name == b.n) button = b.button;
        int axis_byte = -1; uint16_t axis_val = 128;
        for (const A& a : axes) if (name == a.n) { axis_byte = a.byte; axis_val = a.val; }
        if (button < 0 && axis_byte < 0) { LOG_WARN("input", "vpad file: unknown control '%s'", name.c_str()); continue; }
        ScriptPress sp;
        sp.button = button;
        sp.axis_byte = axis_byte; sp.axis_val = axis_val;
        sp.at = std::atof(when.substr(0, colon).c_str());
        sp.hold = colon == std::string::npos ? 0.25 : std::atof(when.substr(colon + 1).c_str());
        g_script.push_back(sp);
        LOG_INFO("input", "vpad file: %s at %.2fs for %.2fs", name.c_str(), sp.at, sp.hold);
    }
    LOG_INFO("input", "vpad file reloaded: %zu presses", g_script.size());
    return true;
}

void load_script() {
    g_script_loaded = true;
    if (std::getenv("PS3BASE_VPAD_FILE")) return;   /* the file drives it */
    const char* env = std::getenv("PS3BASE_VPAD_SCRIPT");
    if (!env) return;
    struct B { const char* n; int button; };
    static const B names[] = {
        {"cross", 0}, {"circle", 1}, {"square", 2}, {"triangle", 3},
        {"start", 4}, {"select", 5}, {"up", 6}, {"down", 7}, {"left", 8}, {"right", 9},
        {"l1", 10}, {"r1", 11}, {"l2", 12}, {"r2", 13}, {"l3", 14}, {"r3", 15},
    };
    std::string s = env;
    size_t pos = 0;
    while (pos < s.size()) {
        size_t end = s.find(',', pos);
        if (end == std::string::npos) end = s.size();
        const std::string item = s.substr(pos, end - pos);
        pos = end + 1;
        const size_t at = item.find('@');
        if (at == std::string::npos) continue;
        const std::string name = item.substr(0, at);
        const std::string when = item.substr(at + 1);
        const size_t colon = when.find(':');
        int button = -1;
        for (const B& b : names) if (name == b.n) button = b.button;
        if (button < 0) { LOG_WARN("input", "vpad script: unknown control '%s'", name.c_str()); continue; }
        ScriptPress p;
        p.button = button;
        p.at = std::atof(when.substr(0, colon).c_str());
        p.hold = colon == std::string::npos ? 0.25 : std::atof(when.substr(colon + 1).c_str());
        g_script.push_back(p);
        LOG_INFO("input", "vpad script: %s at %.2fs for %.2fs", name.c_str(), p.at, p.hold);
    }
}

void apply_script(uint16_t* b) {
    if (!g_script_loaded) load_script();
    /* Cheap: one file attribute query, about four times a second is plenty for a
     * person dropping a file through the portal. */
    {
        static uint64_t next_check = 0;
        const uint64_t now = GetTickCount64();
        if (now >= next_check) {
            next_check = now + 250;
            reload_script_file();
        }
    }
    if (g_script.empty()) return;
    if (!g_script_t0) g_script_t0 = GetTickCount64();
    const double t = double(GetTickCount64() - g_script_t0) / 1000.0;
    for (const ScriptPress& p : g_script) {
        if (t < p.at || t >= p.at + p.hold) continue;
        switch (p.button) {
        case 0: press(b, 3, 0x40, 14); break;   /* cross */
        case 1: press(b, 3, 0x20, 13); break;   /* circle */
        case 2: press(b, 3, 0x80, 15); break;   /* square */
        case 3: press(b, 3, 0x10, 12); break;   /* triangle */
        case 4: press(b, 2, 0x08, 0); break;    /* start */
        case 5: press(b, 2, 0x01, 0); break;    /* select */
        case 6: press(b, 2, 0x10, 10); break;   /* up */
        case 7: press(b, 2, 0x40, 11); break;   /* down */
        case 8: press(b, 2, 0x80, 9); break;    /* left */
        case 9: press(b, 2, 0x20, 8); break;    /* right */
        case 10: press(b, 3, 0x04, 16); break;  /* l1 */
        case 11: press(b, 3, 0x08, 17); break;  /* r1 */
        case 12: b[3] |= 0x01; b[18] = 255; break;  /* l2 */
        case 13: b[3] |= 0x02; b[19] = 255; break;  /* r2 */
        case 14: press(b, 2, 0x02, 0); break;   /* l3 */
        case 15: press(b, 2, 0x04, 0); break;   /* r3 */
        default:
            if (p.axis_byte >= 0 && p.axis_byte < 20) b[p.axis_byte] = p.axis_val;  /* 0.8.228.0 sticks */
            break;
        }
    }
}
#endif

}

#ifdef _WIN32

void poll_pad(uint16_t* b) {
    { static bool told = false; if (!told) { told = true; LOG_INFO("input", "poll_pad: first call"); } }
    std::call_once(g_once, load);
    if (g_xinput) {
        XINPUT_STATE st{};
        bool have = g_slot >= 0 && g_xinput(static_cast<DWORD>(g_slot), &st) == ERROR_SUCCESS;
        if (!have && GetTickCount64() >= g_next_scan) {
            g_slot = -1;
            for (DWORD i = 0; i < 4 && !have; i++) {
                if (g_xinput(i, &st) == ERROR_SUCCESS) {
                    g_slot = static_cast<int>(i);
                    have = true;
                }
            }
            if (!have) g_next_scan = GetTickCount64() + 1000;
        }
        if (have) {
            WORD w = st.Gamepad.wButtons;
            if (w & XINPUT_GAMEPAD_BACK) press(b, 2, 0x01, 0);
            if (w & XINPUT_GAMEPAD_LEFT_THUMB) press(b, 2, 0x02, 0);
            if (w & XINPUT_GAMEPAD_RIGHT_THUMB) press(b, 2, 0x04, 0);
            if (w & XINPUT_GAMEPAD_START) press(b, 2, 0x08, 0);
            if (w & XINPUT_GAMEPAD_DPAD_UP) press(b, 2, 0x10, 10);
            if (w & XINPUT_GAMEPAD_DPAD_RIGHT) press(b, 2, 0x20, 8);
            if (w & XINPUT_GAMEPAD_DPAD_DOWN) press(b, 2, 0x40, 11);
            if (w & XINPUT_GAMEPAD_DPAD_LEFT) press(b, 2, 0x80, 9);
            if (st.Gamepad.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) {
                b[3] |= 0x01;
                b[18] = st.Gamepad.bLeftTrigger;
            }
            if (st.Gamepad.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) {
                b[3] |= 0x02;
                b[19] = st.Gamepad.bRightTrigger;
            }
            if (w & XINPUT_GAMEPAD_LEFT_SHOULDER) press(b, 3, 0x04, 16);
            if (w & XINPUT_GAMEPAD_RIGHT_SHOULDER) press(b, 3, 0x08, 17);
            if (w & XINPUT_GAMEPAD_Y) press(b, 3, 0x10, 12);
            if (w & XINPUT_GAMEPAD_B) press(b, 3, 0x20, 13);
            if (w & XINPUT_GAMEPAD_A) press(b, 3, 0x40, 14);
            if (w & XINPUT_GAMEPAD_X) press(b, 3, 0x80, 15);
            stick(st.Gamepad.sThumbRX, st.Gamepad.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE, b[4], b[5]);
            stick(st.Gamepad.sThumbLX, st.Gamepad.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE, b[6], b[7]);
        }
    }
    apply_script(b);
    if (!focused()) return;
    if (key(VK_BACK)) press(b, 2, 0x01, 0);
    if (key(VK_RETURN)) press(b, 2, 0x08, 0);
    if (key(VK_UP)) press(b, 2, 0x10, 10);
    if (key(VK_RIGHT)) press(b, 2, 0x20, 8);
    if (key(VK_DOWN)) press(b, 2, 0x40, 11);
    if (key(VK_LEFT)) press(b, 2, 0x80, 9);
    if (key('1')) press(b, 3, 0x01, 18);
    if (key('3')) press(b, 3, 0x02, 19);
    if (key('Q')) press(b, 3, 0x04, 16);
    if (key('E')) press(b, 3, 0x08, 17);
    if (key('S')) press(b, 3, 0x10, 12);
    if (key('X')) press(b, 3, 0x20, 13);
    if (key('Z') || key(VK_SPACE)) press(b, 3, 0x40, 14);
    if (key('A')) press(b, 3, 0x80, 15);
    if (key('J')) b[6] = 0;
    if (key('L')) b[6] = 255;
    if (key('I')) b[7] = 0;
    if (key('K')) b[7] = 255;
}

#else

namespace {

/* Event-edge latch. "xdotool key" emits press and release in the same
 * millisecond, so a 60 Hz poll of SDL_GetKeyboardState never observes it and
 * the press is silently dropped -- which is why the menus appeared to eat
 * random presses. Every key event the window thread sees is latched here for a
 * minimum number of poll frames, so an instantaneous tap still reads as held. */
constexpr int kLatchFrames = 5;
std::atomic<int> g_latch[SDL_SCANCODE_COUNT];

const bool* keys() {
    int n = 0;
    return SDL_GetKeyboardState(&n);
}

bool key(SDL_Scancode sc) {
    const bool* k = keys();
    if (k && k[sc]) return true;
    const int latched = g_latch[sc].load(std::memory_order_relaxed);
    if (latched <= 0) return false;
    g_latch[sc].store(latched - 1, std::memory_order_relaxed);
    return true;
}

SDL_Gamepad* pad() {
    int n = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&n);
    SDL_Gamepad* p = nullptr;
    for (int i = 0; i < n && !p; i++) p = SDL_GetGamepadFromID(ids[i]);
    SDL_free(ids);
    return p;
}

}

}

namespace gpu {
void* native_window();
}

namespace host {

namespace {

/* Virtual gamepad. A container has no /dev/input and no /dev/uinput, so a real
 * pad can never appear; before this, the gamepad path in poll_pad was dead code
 * there and the pad bytes only ever came from the keyboard. SDL 3.2's
 * SDL_AttachVirtualJoystick registers a device with the joystick subsystem, so
 * SDL_GetGamepads() returns it, SDL_OpenGamepad() opens it, and poll_pad reads
 * it through exactly the same calls a physical pad goes through. The state is
 * written with SDL_SetJoystickVirtualButton/Axis. */
SDL_Joystick* g_vpad = nullptr;

bool input_log() {
    static const bool on = std::getenv("PS3BASE_INPUT_LOG") != nullptr;
    return on;
}

double now_s() { return double(SDL_GetTicks()) / 1000.0; }

}  // namespace

void attach_virtual_pad() {
    if (g_vpad) return;
    if (std::getenv("PS3BASE_NO_VIRTUAL_PAD")) {
        LOG_INFO("input", "virtual gamepad disabled by PS3BASE_NO_VIRTUAL_PAD");
        return;
    }
    /* Only when no physical pad is present: a real controller must win. */
    int have = 0;
    SDL_JoystickID* ids = SDL_GetJoysticks(&have);
    bool physical = false;
    for (int i = 0; i < have; i++) {
        if (SDL_IsJoystickVirtual(ids[i])) continue;
        if (SDL_GetGamepadFromID(ids[i]) || SDL_OpenGamepad(ids[i])) physical = true;
    }
    SDL_free(ids);
    if (physical) {
        LOG_INFO("input", "physical gamepad present, not attaching a virtual one");
        return;
    }
    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.vendor_id = 0x054C;   /* Sony, so a title's own pad table recognises it */
    d.product_id = 0x0268;
    d.name = "ps3base virtual pad";
    d.button_mask = 0xFFFFFFFFu;
    d.axis_mask = 0xFFFFFFFFu;
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
    if (!id) {
        LOG_WARN("input", "SDL_AttachVirtualJoystick failed: %s", SDL_GetError());
        return;
    }
    /* Open as a GAMEPAD, not a bare joystick: with SDL_OpenJoystick the
     * virtual axes written via SDL_SetJoystickVirtualAxis read back 0
     * immediately (raw and gamepad views), while buttons stick -- the
     * gamepad mapping is never bound to that handle. SDL_OpenGamepad binds
     * it, and SDL_GetJoystickFromID(id) then resolves to the same device
     * the virtual writers act on. */
    SDL_Gamepad* gp = SDL_OpenGamepad(id);
    g_vpad = gp ? SDL_GetJoystickFromID(id) : SDL_OpenJoystick(id);
    if (!g_vpad) LOG_WARN("input", "virtual pad attached but open failed: %s", SDL_GetError());
    else LOG_INFO("input", "virtual gamepad attached: %s (id %u, gamepad %s)", SDL_GetJoystickName(g_vpad), unsigned(id), gp ? "yes" : "no");
    if (!g_vpad) return;
    /* Centre the sticks and release the triggers, so the first poll is neutral
     * instead of whatever a zeroed descriptor reports. Goes through
     * virtual_pad_axis because a raw trigger axis is not 0 at rest. */
    for (int a : {SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, SDL_GAMEPAD_AXIS_RIGHTX,
                  SDL_GAMEPAD_AXIS_RIGHTY, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER})
        virtual_pad_axis(a, 0);
    SDL_UpdateJoysticks();
}

void virtual_pad_button(int sdl_button, bool down) {
    if (!g_vpad || sdl_button < 0 || sdl_button >= SDL_GAMEPAD_BUTTON_COUNT) return;
    SDL_SetJoystickVirtualButton(g_vpad, sdl_button, down);
    SDL_UpdateJoysticks();
    /* SDL_UpdateJoysticks updates JOYSTICK devices; the GAMEPAD view that
     * poll_pad reads (SDL_GetGamepadButton) is refreshed by pumping events.
     * Measured: without this, SDL_GetGamepadButton returns false right after a
     * successful SDL_SetJoystickVirtualButton, so no press ever reaches the game
     * on the POSIX side -- while Windows, which writes the pad bytes directly,
     * works. */
    SDL_PumpEvents();
    SDL_UpdateGamepads();
    if (input_log()) {
        /* Read it straight back: the press is applied and visible in the log, yet
         * the guest read no non-zero byte, so the question is whether the WRITE
         * takes effect on the joystick or is lost before the gamepad read. */
        SDL_Gamepad* gp = pad();
        const bool seen = gp && SDL_GetGamepadButton(gp, SDL_GamepadButton(sdl_button));
        LOG_INFO("input", "vpad button %d %s t=%.3f -> gamepad reads %d", sdl_button, down ? "down" : "up", now_s(), seen ? 1 : 0);
    }
}

/* Scripted pad input, through the virtual pad rather than through fill().
 * "name@start:hold,..." -- same shape as GOWA_AUTOPAD, but every press is an
 * SDL button/axis on a real SDL gamepad, so this exercises the same path a
 * human's controller takes: SDL state -> SDL_GetGamepadButton -> pad bytes.
 * It is the only way to drive the pad on a machine with no /dev/input, and it
 * is also the regression test for the virtual pad itself. */
struct VPress {
    int button = -1;      /* SDL_GAMEPAD_BUTTON_* */
    int axis = -1;        /* SDL_GAMEPAD_AXIS_* */
    int value = 0;
    double at = 0, hold = 0;
};

std::vector<VPress> g_vscript;
bool g_vscript_loaded = false;
bool g_vscript_started = false;
double g_vscript_t0 = 0;

void load_vscript() {
    g_vscript_loaded = true;
    const char* env = std::getenv("PS3BASE_VPAD_SCRIPT");
    if (!env) return;
    struct B { const char* n; int b; };
    static const B btns[] = {
        {"cross", SDL_GAMEPAD_BUTTON_SOUTH}, {"circle", SDL_GAMEPAD_BUTTON_EAST},
        {"square", SDL_GAMEPAD_BUTTON_WEST}, {"triangle", SDL_GAMEPAD_BUTTON_NORTH},
        {"up", SDL_GAMEPAD_BUTTON_DPAD_UP}, {"down", SDL_GAMEPAD_BUTTON_DPAD_DOWN},
        {"left", SDL_GAMEPAD_BUTTON_DPAD_LEFT}, {"right", SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
        {"l1", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER}, {"r1", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
        {"select", SDL_GAMEPAD_BUTTON_BACK}, {"start", SDL_GAMEPAD_BUTTON_START},
        {"l3", SDL_GAMEPAD_BUTTON_LEFT_STICK}, {"r3", SDL_GAMEPAD_BUTTON_RIGHT_STICK},
    };
    struct A { const char* n; int a; int v; };
    static const A axes[] = {
        {"lx-", SDL_GAMEPAD_AXIS_LEFTX, -32767}, {"lx+", SDL_GAMEPAD_AXIS_LEFTX, 32767},
        {"ly-", SDL_GAMEPAD_AXIS_LEFTY, -32767}, {"ly+", SDL_GAMEPAD_AXIS_LEFTY, 32767},
        {"rx-", SDL_GAMEPAD_AXIS_RIGHTX, -32767}, {"rx+", SDL_GAMEPAD_AXIS_RIGHTX, 32767},
        {"ry-", SDL_GAMEPAD_AXIS_RIGHTY, -32767}, {"ry+", SDL_GAMEPAD_AXIS_RIGHTY, 32767},
        /* L2/R2 are analogue triggers, not buttons: SDL exposes them only as
         * axes, and poll_pad reads them as axes too (press bit at >30/255). */
        {"l2", SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 32767}, {"r2", SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767},
    };
    std::string s = env;
    size_t pos = 0;
    while (pos < s.size()) {
        size_t end = s.find(',', pos);
        if (end == std::string::npos) end = s.size();
        std::string item = s.substr(pos, end - pos);
        pos = end + 1;
        const size_t at = item.find('@');
        if (at == std::string::npos) continue;
        const std::string name = item.substr(0, at);
        const std::string when = item.substr(at + 1);
        const size_t colon = when.find(':');
        VPress p;
        p.at = std::atof(when.substr(0, colon).c_str());
        p.hold = colon == std::string::npos ? 0.25 : std::atof(when.substr(colon + 1).c_str());
        bool ok = false;
        for (const B& b : btns) if (name == b.n) { p.button = b.b; ok = true; }
        for (const A& a : axes) if (name == a.n) { p.axis = a.a; p.value = a.v; ok = true; }
        if (!ok) { LOG_WARN("input", "vpad script: unknown control '%s'", name.c_str()); continue; }
        g_vscript.push_back(p);
        LOG_INFO("input", "vpad script: %s at %.2fs for %.2fs", name.c_str(), p.at, p.hold);
    }
}

void virtual_pad_tick() {
    if (!g_vpad) return;
    if (!g_vscript_loaded) load_vscript();
    if (g_vscript.empty()) return;
    /* The clock starts at the first tick, so a script's times are relative to
     * the moment the pad became usable rather than to process start. */
    if (!g_vscript_started) { g_vscript_started = true; g_vscript_t0 = now_s(); }
    const double t = now_s() - g_vscript_t0;
    static std::vector<bool> held(g_vscript.size(), false);
    if (held.size() != g_vscript.size()) held.assign(g_vscript.size(), false);
    for (size_t i = 0; i < g_vscript.size(); i++) {
        const VPress& p = g_vscript[i];
        const bool want = t >= p.at && t < p.at + p.hold;
        if (want == held[i]) continue;
        held[i] = want;
        if (p.button >= 0) virtual_pad_button(p.button, want);
        if (p.axis >= 0) virtual_pad_axis(p.axis, want ? p.value : 0);
    }
}

void virtual_pad_axis(int sdl_axis, int value) {
    if (!g_vpad || sdl_axis < 0 || sdl_axis >= SDL_GAMEPAD_AXIS_COUNT) return;
    /* SDL_SetJoystickVirtualAxis writes RAW joystick axes, not gamepad axes.
     * The two agree for the sticks (both -32767..32767) but not for the
     * triggers: a gamepad trigger is 0..32767 with 0 at rest, while a raw
     * trigger axis is -32768..32767 with SDL_JOYSTICK_AXIS_MIN at rest
     * (SDL_joystick.h: "a trigger at rest would have the value of
     * SDL_JOYSTICK_AXIS_MIN"). Writing 0 for "released" therefore lands the
     * trigger halfway down, SDL_GetGamepadAxis returns ~16384, the >30/255
     * threshold in poll_pad fires, and L2+R2 read as permanently held
     * (measured: b[3]=0x03 with no key and no button pressed). Convert. */
    const bool trigger = sdl_axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || sdl_axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
    int raw;
    if (value < -32767) value = -32767;
    if (value > 32767) value = 32767;
    if (trigger) raw = value <= 0 ? SDL_JOYSTICK_AXIS_MIN : (value * 2 - 32768);
    else raw = value;
    if (raw < -32768) raw = -32768;
    const bool wrote = SDL_SetJoystickVirtualAxis(g_vpad, sdl_axis, static_cast<Sint16>(raw));
    SDL_UpdateJoysticks();
    static std::atomic<uint32_t> wlog{0};
    if (!wrote && wlog.fetch_add(1) < 4)
        LOG_WARN("input", "SDL_SetJoystickVirtualAxis(axis %d) failed: %s", sdl_axis, SDL_GetError());
    /* Env-gated immediate readback: separates a lost write (value already gone
     * on the next line) from a later reset by another thread pumping events. */
    if (std::getenv("PS3BASE_PAD_TRACE")) {
        SDL_Gamepad* gp = SDL_GetGamepadFromID(SDL_GetJoystickID(g_vpad));
        LOG_INFO("padlog", "vwrite axis %d raw %d readback joy %d gp %d", sdl_axis, raw, SDL_GetJoystickAxis(g_vpad, sdl_axis), gp ? SDL_GetGamepadAxis(gp, static_cast<SDL_GamepadAxis>(sdl_axis)) : 9999);
    }
    if (input_log()) LOG_INFO("input", "vpad axis %d = %d (raw %d) t=%.3f", sdl_axis, value, raw, now_s());
}

void note_key(int scancode, bool down) {
    if (scancode < 0 || scancode >= SDL_SCANCODE_COUNT) return;
    if (input_log() && down) LOG_INFO("input", "key down scancode %d (%s) t=%.3f", scancode, SDL_GetScancodeName(static_cast<SDL_Scancode>(scancode)), now_s());
    if (!down) return;   /* a release never extends the latch */
    g_latch[scancode].store(kLatchFrames, std::memory_order_relaxed);
}

bool allow_unfocused() {
    static const bool on = [] {
        const char* e = std::getenv("PS3BASE_ALLOW_UNFOCUSED_INPUT");
        return e && e[0] == '1';
    }();
    return on;
}

/* No virtual pad available here (a container has neither /dev/input nor
 * /dev/uinput), so apply the scripted presses to the pad BYTES, exactly as the
 * Windows path does in apply_script(). Measured reason: with only the virtual
 * path, PS3BASE_VPAD_SCRIPT was parsed and logged and changed nothing -- the
 * Linux run stayed on the menu (3 surfaces, 4 textures) while the same script
 * drove the Windows build through the menu and the loading phase (22, 58).
 * Without this there is no Linux reference for the loaded phase at all. */
void vscript_fill(uint16_t* b) {
    if (!g_vscript_loaded) load_vscript();
    if (g_vscript.empty()) return;
    if (!g_vscript_started) { g_vscript_started = true; g_vscript_t0 = now_s(); }
    const double t = now_s() - g_vscript_t0;
    for (const VPress& pr : g_vscript) {
        if (t < pr.at || t >= pr.at + pr.hold) continue;
        if (pr.axis >= 0) {
            switch (pr.axis) {
            case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: b[3] |= 0x01; b[18] = 255; break;
            case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: b[3] |= 0x02; b[19] = 255; break;
            case SDL_GAMEPAD_AXIS_LEFTX: b[6] = pr.value < 0 ? 0 : 255; break;
            case SDL_GAMEPAD_AXIS_LEFTY: b[7] = pr.value < 0 ? 0 : 255; break;
            case SDL_GAMEPAD_AXIS_RIGHTX: b[4] = pr.value < 0 ? 0 : 255; break;
            case SDL_GAMEPAD_AXIS_RIGHTY: b[5] = pr.value < 0 ? 0 : 255; break;
            default: break;
            }
            continue;
        }
        switch (pr.button) {
        case SDL_GAMEPAD_BUTTON_SOUTH: press(b, 3, 0x40, 14); break;
        case SDL_GAMEPAD_BUTTON_EAST: press(b, 3, 0x20, 13); break;
        case SDL_GAMEPAD_BUTTON_WEST: press(b, 3, 0x80, 15); break;
        case SDL_GAMEPAD_BUTTON_NORTH: press(b, 3, 0x10, 12); break;
        case SDL_GAMEPAD_BUTTON_BACK: press(b, 2, 0x01, 0); break;
        case SDL_GAMEPAD_BUTTON_START: press(b, 2, 0x08, 0); break;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: press(b, 2, 0x10, 10); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: press(b, 2, 0x40, 11); break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: press(b, 2, 0x80, 9); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: press(b, 2, 0x20, 8); break;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: press(b, 3, 0x04, 16); break;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: press(b, 3, 0x08, 17); break;
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: press(b, 2, 0x02, 0); break;
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: press(b, 2, 0x04, 0); break;
        default: break;
        }
    }
}

void poll_pad(uint16_t* b) {
    /* No window gate. Measured: on Linux the presenter owns the window, so
     * gpu::native_window() is null here and this returned before doing anything.
     * PS3BASE_VPAD_SCRIPT was parsed, the virtual gamepad was attached
     * ("ps3base virtual pad (id 3)"), and not one press ever reached the game --
     * the Linux run stayed on the menu at 60 images per second while the same
     * script drove the Windows build into the loaded phase. Reading a pad does
     * not need a window; only the keyboard does, and that part already checks
     * focus. */
    void* w = gpu::native_window();
    (void)w;
    /* Drive the scripted virtual pad before reading it: SDL applies virtual
     * button/axis writes on SDL_UpdateJoysticks, so the state has to be pushed
     * before SDL_GetGamepadButton in the same frame sees it. */
    virtual_pad_tick();
    /* The scripted presses are applied DIRECTLY to the pad bytes, always -- not
     * only when no virtual pad exists. Measured: on this host
     * SDL_SetJoystickVirtualButton + SDL_UpdateJoysticks + SDL_PumpEvents still
     * leaves SDL_GetGamepadButton returning false for the button just written, so
     * the virtual-pad route delivers nothing to the guest. The direct route is
     * what the Windows side has always used, and it is the one that works. */
    vscript_fill(b);
    if (SDL_Gamepad* p = pad()) {
        auto btn = [&](SDL_GamepadButton x) { return SDL_GetGamepadButton(p, x); };
        if (btn(SDL_GAMEPAD_BUTTON_BACK)) press(b, 2, 0x01, 0);
        if (btn(SDL_GAMEPAD_BUTTON_LEFT_STICK)) press(b, 2, 0x02, 0);
        if (btn(SDL_GAMEPAD_BUTTON_RIGHT_STICK)) press(b, 2, 0x04, 0);
        if (btn(SDL_GAMEPAD_BUTTON_START)) press(b, 2, 0x08, 0);
        if (btn(SDL_GAMEPAD_BUTTON_DPAD_UP)) press(b, 2, 0x10, 10);
        if (btn(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) press(b, 2, 0x20, 8);
        if (btn(SDL_GAMEPAD_BUTTON_DPAD_DOWN)) press(b, 2, 0x40, 11);
        if (btn(SDL_GAMEPAD_BUTTON_DPAD_LEFT)) press(b, 2, 0x80, 9);
        int lt = SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) >> 7, rt = SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) >> 7;
        if (lt > 30) {
            b[3] |= 0x01;
            b[18] = static_cast<uint16_t>(std::min(lt, 255));
        }
        if (rt > 30) {
            b[3] |= 0x02;
            b[19] = static_cast<uint16_t>(std::min(rt, 255));
        }
        if (btn(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) press(b, 3, 0x04, 16);
        if (btn(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) press(b, 3, 0x08, 17);
        if (btn(SDL_GAMEPAD_BUTTON_NORTH)) press(b, 3, 0x10, 12);
        if (btn(SDL_GAMEPAD_BUTTON_EAST)) press(b, 3, 0x20, 13);
        if (btn(SDL_GAMEPAD_BUTTON_SOUTH)) press(b, 3, 0x40, 14);
        if (btn(SDL_GAMEPAD_BUTTON_WEST)) press(b, 3, 0x80, 15);
        auto axis = [&](SDL_GamepadAxis a) { return std::clamp(static_cast<int>(SDL_GetGamepadAxis(p, a)), -32767, 32767); };
        /* PS3BASE_PAD_TRACE also journals the SDL-side reads here, so a scripted
         * virtual axis that never reaches button[] can be split: written value
         * (vpad log) vs SDL_GetGamepadAxis return vs raw joystick slots. */
        static const bool ptrace_on = std::getenv("PS3BASE_PAD_TRACE") != nullptr;
        if (ptrace_on) {
            static std::atomic<uint32_t> pn{0};
            if ((pn.fetch_add(1) & 0xFF) == 0) {
                SDL_Joystick* joy = SDL_GetJoystickFromID(SDL_GetGamepadID(p));
                LOG_INFO("padlog", "sdlread gp LX %d LY %d RX %d RY %d raw %d %d %d %d %d %d", axis(SDL_GAMEPAD_AXIS_LEFTX), axis(SDL_GAMEPAD_AXIS_LEFTY), axis(SDL_GAMEPAD_AXIS_RIGHTX), axis(SDL_GAMEPAD_AXIS_RIGHTY), joy ? SDL_GetJoystickAxis(joy, 0) : 9999, joy ? SDL_GetJoystickAxis(joy, 1) : 9999, joy ? SDL_GetJoystickAxis(joy, 2) : 9999, joy ? SDL_GetJoystickAxis(joy, 3) : 9999, joy ? SDL_GetJoystickAxis(joy, 4) : 9999, joy ? SDL_GetJoystickAxis(joy, 5) : 9999);
            }
        }
        stick(axis(SDL_GAMEPAD_AXIS_RIGHTX), -axis(SDL_GAMEPAD_AXIS_RIGHTY), 8689, b[4], b[5]);
        stick(axis(SDL_GAMEPAD_AXIS_LEFTX), -axis(SDL_GAMEPAD_AXIS_LEFTY), 7849, b[6], b[7]);
    }
    /* Without a window manager the X input focus is PointerRoot, so it moves with
     * the pointer and any second instance on the same display steals it. The
     * escape hatch makes the keyboard path usable on a bare server; on a real
     * desktop it stays off so background windows do not drive the game. */
    if (!allow_unfocused() && SDL_GetKeyboardFocus() != static_cast<SDL_Window*>(w)) return;
    if (key(SDL_SCANCODE_BACKSPACE)) press(b, 2, 0x01, 0);
    if (key(SDL_SCANCODE_RETURN)) press(b, 2, 0x08, 0);
    if (key(SDL_SCANCODE_UP)) press(b, 2, 0x10, 10);
    if (key(SDL_SCANCODE_RIGHT)) press(b, 2, 0x20, 8);
    if (key(SDL_SCANCODE_DOWN)) press(b, 2, 0x40, 11);
    if (key(SDL_SCANCODE_LEFT)) press(b, 2, 0x80, 9);
    if (key(SDL_SCANCODE_1)) press(b, 3, 0x01, 18);
    if (key(SDL_SCANCODE_3)) press(b, 3, 0x02, 19);
    if (key(SDL_SCANCODE_Q)) press(b, 3, 0x04, 16);
    if (key(SDL_SCANCODE_E)) press(b, 3, 0x08, 17);
    if (key(SDL_SCANCODE_S)) press(b, 3, 0x10, 12);
    if (key(SDL_SCANCODE_X)) press(b, 3, 0x20, 13);
    if (key(SDL_SCANCODE_Z) || key(SDL_SCANCODE_SPACE)) press(b, 3, 0x40, 14);
    if (key(SDL_SCANCODE_A)) press(b, 3, 0x80, 15);
    if (key(SDL_SCANCODE_J)) b[6] = 0;
    if (key(SDL_SCANCODE_L)) b[6] = 255;
    if (key(SDL_SCANCODE_I)) b[7] = 0;
    if (key(SDL_SCANCODE_K)) b[7] = 255;
    /* Right stick: the in-game look control had no keyboard binding at all, so
     * the camera could not be aimed and break/place had no target. */
    if (key(SDL_SCANCODE_R)) b[4] = 255;
    if (key(SDL_SCANCODE_F)) b[4] = 0;
    if (key(SDL_SCANCODE_T)) b[5] = 0;
    if (key(SDL_SCANCODE_G)) b[5] = 255;
}

#endif

}
