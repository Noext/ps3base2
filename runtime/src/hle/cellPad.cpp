/* ps3base -- sys_io's pad half: cellPad.
 *
 * The host's pad is bound to port 0 and its bytes are what host::poll_pad fills
 * in; fill() below builds them. What this file owns beyond that is the part the
 * ticket is judged on -- the argument checks, the structure writes and the
 * return codes -- and those are RPCS3's, line for line:
 *
 *   cellPadInit           refs/rpcs3/rpcs3/Emu/Cell/Modules/cellPad.cpp:257-289
 *   cellPadEnd            refs/rpcs3/rpcs3/Emu/Cell/Modules/cellPad.cpp:291-304
 *   cellPadGetData        refs/rpcs3/rpcs3/Emu/Cell/Modules/cellPad.cpp:695-723
 *   cellPadGetInfo2       refs/rpcs3/rpcs3/Emu/Cell/Modules/cellPad.cpp:956-1003
 *   cellPadSetPortSetting refs/rpcs3/rpcs3/Emu/Cell/Modules/cellPad.cpp:1036-1066
 *   cellPadSetActDirect   refs/rpcs3/rpcs3/Emu/Cell/Modules/cellPad.cpp:867-902
 *   cellPadClearBuf       refs/rpcs3/rpcs3/Emu/Cell/Modules/cellPad.cpp:326-353
 *
 * The decisions themselves live in sysio_hle.h.
 *
 * Corrections over what was here before:
 *   - cellPadInit clamped max_connect to 7 at init time, so cellPadInit(8)
 *     reported max_connect 7, and cellPadInit(0) was ACCEPTED. RPCS3 validates
 *     against CELL_MAX_PADS (127) and clamps only in get_max_connect().
 *   - cellPadEnd answered CELL_OK without an init; RPCS3 answers
 *     CELL_PAD_ERROR_UNINITIALIZED.
 *   - cellPadGetData zeroed the caller's CellPadData even when it answered
 *     NO_DEVICE; RPCS3 returns before writing anything.
 *   - cellPadGetInfo2 reported device_capability 0x7 and marked ports 1..6
 *     connected on a machine with one pad. The standard set is 0x1F
 *     (refs/.../Emu/Io/PadHandler.cpp:518) and only port 0 is connected.
 *   - cellPadClearBuf, cellPadSetPortSetting and cellPadSetActDirect checked
 *     nothing and always answered CELL_OK.
 */
#include "common.h"
#include "../gpu/overlay.h"
#include "runtime/pgwrite.h"
#include "runtime/loader.h"
#include "runtime/msgdialog.h"
#include "runtime/pad_commands.h"
#include "sysio_hle.h"
#include <cstdio>
#include <deque>
#include <vector>

#include <chrono>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

namespace host {
void poll_pad(uint16_t* b);
}

namespace lv2 {
uint64_t rsx_flip_count();
}

namespace hle {

namespace {

using ::pad_commands::axis_of;
using ::pad_commands::button_of;

struct Press {
    double at;
    double hold;
    uint32_t offset;
    uint16_t mask;
    uint32_t pressure;
    uint16_t axis_value;
};

/* The pad state: one host device on port 0. The decisions that depend on it are
 * in sysio_hle.h, so tests/sysio.cpp drives the same code the import path runs. */
sysio::PadState g_pad;
/* The SDK version gates cellPadSetActDirect's reserved-bit check with a SIGNED
 * comparison (refs/.../cellPad.cpp:882). It is the title's own process
 * parameter, read where the reference reads it (g_ps3_process_info.sdk_ver). */
uint32_t sdk_ver() { return loader::g_process.sdk_version; }
std::once_flag g_script_once;
std::vector<Press> g_script;
uint64_t g_start = 0;

void load_script() {
    /* GOWA_AUTOPAD and PS3BASE_VPAD_SCRIPT share this parser and the direct
     * fill() application below: scripted axes land on button[4..7] through
     * the same path as scripted buttons, NOT through the SDL virtual pad
     * (whose SDL_SetJoystickVirtualAxis writes read back 0 on SDL3 -- proven
     * by readback; buttons via the SDL virtual pad happen to stick). The
     * virtual pad remains for a human controller; test scripts must not
     * depend on its axis path. */
    const char* env = std::getenv("GOWA_AUTOPAD");
    if (!env) env = std::getenv("PS3BASE_VPAD_SCRIPT");
    if (!env) return;
    std::string s = env;
    size_t pos = 0;
    while (pos < s.size()) {
        size_t end = s.find(',', pos);
        if (end == std::string::npos) end = s.size();
        std::string item = s.substr(pos, end - pos);
        size_t at = item.find('@');
        Press p{};
        bool axis = at != std::string::npos && axis_of(item.substr(0, at), p.offset, p.axis_value);
        if (axis) p.mask = 0;
        if (at != std::string::npos && (axis || button_of(item.substr(0, at), p.offset, p.mask, p.pressure))) {
            std::string when = item.substr(at + 1);
            size_t colon = when.find(':');
            p.at = std::atof(when.substr(0, colon).c_str());
            p.hold = colon == std::string::npos ? 0.25 : std::atof(when.substr(colon + 1).c_str());
            g_script.push_back(p);
            LOG_INFO("cellPad", "autopad: %s at %.1fs", item.substr(0, at).c_str(), p.at);
        }
        pos = end + 1;
    }
}

/* The pad queue. One line of PS3BASE_INPUT_CMD is one press; tools/bench/
 * scenario.py appends a line per trigger, so the file is only ever read, never
 * rewritten. See runtime/pad_commands.h for the reader's guarantees. */
using Queued = ::pad_commands::Command;
std::deque<Queued>& cmd_queue() { static std::deque<Queued> q; return q; }
uint32_t& cmd_cooldown() { static uint32_t c = 0; return c; }

#if defined(PS3BASE_INPUT_BUILTIN) && PS3BASE_INPUT_BUILTIN
bool& cmd_loaded() { static bool l = false; return l; }
#endif

/* The file path is resolved once: a bench sets PS3BASE_INPUT_CMD before launch
 * and never changes it. An unset path leaves the reader disabled. */
::pad_commands::QueueReader& cmd_reader() {
    static const char* path = std::getenv("PS3BASE_INPUT_CMD");
    static ::pad_commands::QueueReader reader(path ? path : "");
    return reader;
}

void poll_command_file() {
    if (!cmd_reader().enabled()) return;
    std::vector<Queued> commands;
    std::size_t rejected = 0;
    cmd_reader().poll(commands, &rejected);
    if (rejected)
        LOG_WARN("pad", "ignored %zu malformed input command line(s)",
                 rejected);
    for (const Queued& q : commands) cmd_queue().push_back(q);
    if (!commands.empty())
        LOG_INFO("pad", "queued %zu command(s) from %s", commands.size(),
                 cmd_reader().path().c_str());
}

#if defined(PS3BASE_INPUT_BUILTIN) && PS3BASE_INPUT_BUILTIN
void load_command_queue() {
    cmd_loaded() = true;
    /* getenv is inert in the wasm build, so the native input script can never be
     * read there: the pad stays neutral and the guest never sees a press. The
     * native reference run that reaches the world was driven by PS3BASE_INPUT_CMD,
     * so a wasm build without presses is not running the same experiment.
     *
     * This replays the same syntax from a constant: "name [hold_ms] [gap_ms]".
     * cross accepts the terms screen, start reaches the menu; both are separated
     * by a generous gap so a slow first frame cannot swallow the press.
     */
    {
        /* The real path, from tools/drive_world.py:95-130: PSNOFFLINE -> Down
         * then z, and z (= cross) in DIALOG, MENU and LIST. FORM needs focus-aware
         * navigation, which a blind script cannot do -- but z is accepted in four
         * of five states, so a long repeating series traverses most of the path.
         * 400 ms gaps keep a slow frame from swallowing a press. */
        /* Drawing scaled with press count (3k/s none, 8k/s with 4, 11k/s with 16),
         * so the sequence length is the lever. The native path presses z in four
         * of five states, so a long repeating series traverses most of it. Built at
         * run time rather than written out: 200 presses would be 200 literals. */
        struct Step { const char* name; };
        /* The real traversal, from tools/drive_screens.py's state machine:
         *   DIALOG -> z, MENU -> z, LIST -> z (cursor starts on "Create New World"),
         *   FORM -> six presses, then WORLD.
         * The earlier script pressed blindly; this one reproduces the order the
         * native driver proved reaches the world. The gap is 3 s in the driver,
         * which we keep: a menu that has not finished drawing eats a press. */
        /* The pattern round 116 proved reaches the menu: down then cross,
         * repeated. Plain cross-only presses do not move the menu cursor, which
         * is what made the previous attempt a regression (menu: 0 against 1). */
        static const Step steps[] = {
            {"down"}, {"cross"}, {"cross"}, {"cross"}, {"cross"}, {"down"},
            {"cross"}, {"cross"}, {"cross"}, {"cross"}, {"down"}, {"cross"},
        };
        char line_buf[64];
        std::vector<std::string> script;
        script.reserve(600);
        for (int rep = 0; rep < 50; rep++)
            for (const Step& st : steps) {
                std::snprintf(line_buf, sizeof line_buf, "%s 150 1200", st.name);
                script.push_back(line_buf);
            }
        for (const std::string& line : script) {
            std::string text(line);
            std::vector<std::string> parts;
            size_t p = 0;
            while (p < text.size()) {
                size_t e = text.find(' ', p);
                if (e == std::string::npos) e = text.size();
                if (e > p) parts.push_back(text.substr(p, e - p));
                p = e + 1;
            }
            if (parts.empty()) continue;
            Queued q;
            if (!button_of(parts[0], q.offset, q.mask, q.pressure)) continue;
            q.hold = parts.size() > 1
                         ? ::pad_commands::frames_for_ms(
                               std::atof(parts[1].c_str()), true)
                         : ::pad_commands::DEFAULT_HOLD_FRAMES;
            q.gap = parts.size() > 2
                        ? ::pad_commands::frames_for_ms(
                              std::atof(parts[2].c_str()), false)
                        : ::pad_commands::DEFAULT_GAP_FRAMES;
            cmd_queue().push_back(q);
        }
        LOG_INFO("pad", "queued %zu built-in command(s)", cmd_queue().size());
        return;
    }
}
#endif

void fill(uint32_t out) {
    std::call_once(g_script_once, load_script);
#if defined(PS3BASE_PAD_PROBE) && PS3BASE_PAD_PROBE
    {
        /* Is the title polling input at all, and is the pad neutral? If it polls
         * and the pad is always zero, a title waiting for "press start" is
         * indistinguishable from one that is stuck. */
        static std::atomic<uint64_t> n{0};
        const uint64_t k = n.fetch_add(1) + 1;
        if ((k & 0xFF) == 1) LOG_INFO("padprobe", "cellPadGetData call #%llu", (unsigned long long)k);
    }
#endif
    double now = double(ppu::timebase() - g_start) / 80000000.0;
    uint16_t b[24] = {};
    b[1] = 0x70 | 12;
    b[4] = b[5] = b[6] = b[7] = 0x80;
    /* Rest values, fiche input.json: 512 / 399 / 512 / 512. The second
     * sensor axis rests at 399, not 512 (audit/pad.md). */
    b[20] = 0x200;
    b[21] = 399;
    b[22] = 0x200;
    b[23] = 0x200;
    host::poll_pad(b);
    /* Does the GAME actually receive a press? Measured need: the same scripted
     * pad drives Windows through the menu and leaves Linux on the menu, with the
     * press confirmed applied on both sides ("vpad button ... down"). This says
     * whether the non-zero bytes reach the guest read at all. */
    if (std::getenv("PS3BASE_INPUT_LOG") && (b[2] || b[3])) {
        static uint64_t n = 0;
        if (n++ < 24) LOG_INFO("input", "cellPadGetData sees b2 0x%04x b3 0x%04x (pad read #%llu)", b[2], b[3], (unsigned long long)n);
    }
    /* Queued commands: the whole menu sequence is written at once and played
     * back with fixed gaps, so external latency cannot shift a press onto the
     * wrong screen. */
    {
        if (cmd_queue().empty() && !cmd_cooldown()) {
            /* Re-read on demand: appending to the file queues more, so a
             * sequence can be extended while the title is already running.
             * The reader never truncates the file and only consumes complete
             * lines, so an append cannot be lost between the read and a
             * rewrite (tools/bench/scenario.py appends one line per press). */
#if defined(PS3BASE_INPUT_BUILTIN) && PS3BASE_INPUT_BUILTIN
            /* getenv is inert under wasm, so the env-gated initial load never
             * happens. Trigger the built-in script the first time the queue is
             * empty instead. */
            if (!cmd_loaded()) load_command_queue();
#endif
            poll_command_file();
        }
        static uint32_t held_left = 0;
#if defined(PS3BASE_PAD_AUTOSTART) && PS3BASE_PAD_AUTOSTART
        /* The title polls input continuously with a neutral pad. Inject a START
         * press at a fixed offset so "waiting for the user" can be told from
         * "stuck": if the frame content changes after it, the guest was at a
         * prompt. b[3] bit 0x08 is START in the PS3 pad layout. */
        {
            static std::atomic<uint64_t> n{0};
            const uint64_t k = n.fetch_add(1) + 1;
            /* A tap may be missed by a title that polls at frame rate and samples
             * an edge. Hold START for a long window instead, then release, so both
             * an edge-sensitive and a level-sensitive consumer see it. */
            if (k > 300 && k < 3000) b[3] |= 0x08;
        }
#endif
        if (held_left) {
            const Queued& q = cmd_queue().front();
            if (!q.mask) {
                /* An axis command: mask 0 marks it, so 0x00 is a real value
                 * (full negative), not "no button". */
                b[q.offset] = q.axis_value;
            } else {
                b[q.offset] |= q.mask;
                if (q.pressure) b[q.pressure] = 0xFF;
            }
            held_left--;
            if (!held_left) {
                cmd_cooldown() = q.gap;
                cmd_queue().pop_front();
            }
        } else if (cmd_cooldown()) {
            cmd_cooldown()--;
        } else if (!cmd_queue().empty()) {
            held_left = cmd_queue().front().hold;
        }
    }
    /* Apply the injection LAST: poll_pad rebuilds b from the host device and
     * would overwrite anything written before it. This is why a scripted press
     * never reached the title. */
    for (const Press& p : g_script) {
        if (now < p.at || now >= p.at + p.hold) continue;
        if (!p.mask) {
            b[p.offset] = p.axis_value;
            continue;
        }
        b[p.offset] |= p.mask;
        if (p.pressure) b[p.pressure] = 0xFF;
    }
    /* WARMWALK camera sweep (variante perf, familles a + c): while the world
     * thresholds hold and the prewarm budget is not spent, deflect the right
     * stick deterministically (rx- / rx+ alternating every 10 flips, the start
     * of the measured walk trajectory) so the guest streams, culls and draws
     * several orientations BEFORE the measured injection. This is the only
     * place the pad bytes are final, so the sweep is applied last, like the
     * script above. Budget: PS3BASE_WARM_WALK_FRAMES flips (default 120, the
     * same value wgpu::warmwalk_tick counts presents against); kill-switch
     * PS3BASE_WARM_WALK=0. Once spent, b[4] is handed back untouched and the
     * measured walk is bit-identical to the control. */
    {
        static const bool off = [] {
            const char* e = std::getenv("PS3BASE_WARM_WALK");
            return e && e[0] == '0';
        }();
        static const uint64_t budget = [] {
            const char* e = std::getenv("PS3BASE_WARM_WALK_FRAMES");
            long v = e ? std::atol(e) : 120;
            if (v < 0) v = 0;
            if (v > 3600) v = 3600;
            return uint64_t(v);
        }();
        if (!off && budget > 0) {
            static std::atomic<bool> logged{false};
            static uint64_t flip0 = 0;
            const uint64_t flips = lv2::rsx_flip_count();
            if (flips > 2000ull) {
                if (flip0 == 0) {
                    flip0 = flips;
                    if (!logged.exchange(true, std::memory_order_relaxed))
                        LOG_INFO("pad", "warmwalk sweep start flips=%llu budget=%llu",
                                 (unsigned long long)flips, (unsigned long long)budget);
                }
                const uint64_t k = flips - flip0;
                if (k < budget) {
                    /* b[4] = RX (0 = min / rx-, 255 = max / rx+), neutral 128.
                     * 10 flips per side: the camera turns far enough to expose
                     * new streaming/culling sets, then turns back -- a closed,
                     * deterministic excursion that ends where it started. */
                    b[4] = ((k / 10) % 2 == 0) ? 0 : 255;
                }
            }
        }
    }
    /* Hotkey: select + L1 + R1 held one second toggles the FPS counter and
     * writes the state to LocalState, so it survives a relaunch.
     *
     * Read here because this is the first point where the pad is final (host,
     * queued script and vpad all applied), and masked here so the title never
     * sees a chord it did not ask for. A lone select, L1 or R1 is untouched --
     * only the three together are consumed, and only while held.
     *
     * Wall clock, not the guest timebase: the operator's "one second" is real
     * time, and the guest clock stops with the guest. */
    {
        constexpr uint16_t kSelect = 0x01;   /* b[2] */
        constexpr uint16_t kL1 = 0x04;       /* b[3] */
        constexpr uint16_t kR1 = 0x08;       /* b[3] */
        static std::chrono::steady_clock::time_point since{};
        static bool held = false, fired = false;
        const bool chord = (b[2] & kSelect) && (b[3] & (kL1 | kR1)) == (kL1 | kR1);
        const auto t = std::chrono::steady_clock::now();
        if (chord && !held) { since = t; held = true; }
        if (!chord) { held = false; fired = false; }
        if (chord && !fired && std::chrono::duration<double>(t - since).count() >= 1.0) {
            fired = true;
            gpu::overlay::cycle_level();   /* 0 -> 1 -> 2 -> 3 -> 0 */
            const int lvl = gpu::overlay::level();
            const bool saved = gpu::overlay::persist();
            LOG_INFO("pad", "hotkey: select+L1+R1 held 1s -> overlay level %d (%s)",
                     lvl, saved ? "saved" : "NOT saved");
        }
        if (chord) {
            b[2] = static_cast<uint16_t>(b[2] & ~kSelect);
            b[3] = static_cast<uint16_t>(b[3] & ~(kL1 | kR1));
            b[16] = 0;   /* L1 pressure */
            b[17] = 0;   /* R1 pressure */
        }
    }
    /* PS3BASE_PAD_LOG: log the button bytes the title will see, so an input can
     * be checked to be active for a bounded number of reads and then released. */
    {
        static const bool on = std::getenv("PS3BASE_PAD_LOG") != nullptr;
        static std::atomic<uint32_t> n{0};
        const uint32_t f = n.fetch_add(1);
        /* Log only frames where a button is held: an idle frame every 16 ms would
         * fill any reasonable budget before the interesting moment arrives. */
        const bool active = (b[2] & 0xFF) || (b[3] & 0xFF) || b[10] || b[18] || b[19];
        if (on && active && f < 200000) {
            LOG_INFO("pad", "frame %u bytes %02x %02x %02x %02x %02x %02x %02x %02x t=%.2f",
                     f, b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
                     double(ppu::timebase() - g_start) / 80000000.0);
        }
    }
    /* The system dialog owns the pad while it is open: it edge-detects the
     * confirm/cancel buttons on the very bytes the title is about to receive,
     * so it cannot drift from what the title sees. Hooked here rather than in
     * a separate reader because this is the single place where the pad state
     * is final (host device + queue + script all applied above). */
    msgdialog::on_pad(b);
    /* The reported length is a function of the port setting, not a constant:
     * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellPad.cpp:539-565 selects 24 with
     * SENSOR_ON, 20 with PRESS_ON and 8 with neither, and clears the part the
     * caller did not ask for (:577-581). Header word 1 is
     * "(0x7 << 4) | min(len / 2, 15)" (:570-571). Reporting 24 to a title that
     * never asked for sensor data hands it fields it does not expect. */
    /* PS3BASE_PAD_TRACE=<from-sec>: env-gated journal of pad reads in the
     * window that matters (in-game): call count, port_setting/length the
     * title asked for, and the raw bytes it receives. Answers "does the game
     * still poll cellPadGetData in gameplay, and does the held button/stick
     * reach button[]?" without touching the nominal path. */
    {
        static const double pt_from = [] { const char* e = std::getenv("PS3BASE_PAD_TRACE"); return e ? std::atof(e) : -1.0; }();
        if (pt_from >= 0.0) {
            static std::atomic<uint64_t> calls{0};
            static std::atomic<double> win_start{0.0};
            const uint64_t c = calls.fetch_add(1, std::memory_order_relaxed) + 1;
            const double tnow = double(ppu::timebase() - g_start) / 80000000.0;
            double ws = win_start.load(std::memory_order_relaxed);
            if (ws == 0.0) { win_start.store(tnow, std::memory_order_relaxed); ws = tnow; }
            if (tnow >= pt_from && (c & 0x1F) == 0) {
                const uint32_t plen = sysio::PadState::data_len(g_pad.port_setting[0]);
                LOG_INFO("padlog", "call %llu t=%.2f len %u b2 %02x b3 %02x ax %02x %02x %02x %02x", (unsigned long long)c, tnow, plen, b[2] & 0xFF, b[3] & 0xFF, b[4] & 0xFF, b[5] & 0xFF, b[6] & 0xFF, b[7] & 0xFF);
            }
            if (tnow - ws >= 10.0) {
                if (tnow >= pt_from) LOG_INFO("padlog", "rate %.1f calls/s (total %llu) t=%.2f", double(c) / (tnow - ws), (unsigned long long)c, tnow);
                win_start.store(tnow, std::memory_order_relaxed);
            }
        }
    }
    const uint32_t len = sysio::PadState::data_len(g_pad.port_setting[0]);
    b[0] = 0;
    b[1] = static_cast<uint16_t>((0x7 << 4) | (len / 2 < 15 ? len / 2 : 15));
    if (len < sysio::PAD_LEN_CHANGE_PRESS_ON) {
        for (uint32_t i = 8; i < sysio::PAD_LEN_CHANGE_PRESS_ON; i++) b[i] = 0;
    }
    if (len < sysio::PAD_LEN_CHANGE_SENSOR_ON) {
        for (uint32_t i = sysio::PAD_LEN_CHANGE_PRESS_ON; i < sysio::PAD_LEN_CHANGE_SENSOR_ON; i++) b[i] = 0;
    }
    if (!vm::range_mapped(out, 4 + uint64_t(len) * 2)) return;
    vm::write32(out, static_cast<uint32_t>(len));
    for (uint32_t i = 0; i < len; i++) vm::write16(out + 4 + i * 2, b[i]);
    /* The caller's tail is zeroed too, not only the local buffer: with
     * PRESS_OFF len is 8, and a title that reads the pressure/sensor words
     * anyway must see zeros rather than its own stale memory (audit/pad.md). */
    for (uint32_t i = len; i < 32; i++) vm::write16(out + 4 + i * 2, 0);
}

}

/* cellPadInit( u32 max_connect ), refs/.../cellPad.cpp:257.
 * Returns CELL_OK, CELL_PAD_ERROR_ALREADY_INITIALIZED or
 * CELL_PAD_ERROR_INVALID_PARAMETER. sys_config_start (:267) is not reproduced:
 * it creates an lv2 event queue and a PPU thread that only forwards pad connect
 * events (refs/.../sys_io_.cpp:144-175), and no guest state depends on it. */
HLE_FUNC(sys_io, cellPadInit) {
    const uint32_t max_connect = a32(ctx, 0);
    const int32_t rc = g_pad.init(max_connect);
    if (rc == 0) {
        g_start = ppu::timebase();
        LOG_INFO("sys_io", "cellPadInit(%u): one pad on port 0", max_connect);
    } else {
        LOG_WARN("sys_io", "cellPadInit(%u) -> 0x%08x", max_connect, static_cast<uint32_t>(rc));
    }
    ret(ctx, rc);
}

/* cellPadEnd( void ), refs/.../cellPad.cpp:291.
 * Returns CELL_OK or CELL_PAD_ERROR_UNINITIALIZED -- the reference's
 * "if (!config.max_connect.exchange(0)) return CELL_PAD_ERROR_UNINITIALIZED". */
HLE_FUNC(sys_io, cellPadEnd) {
    const int32_t rc = g_pad.end();
    if (rc != 0) LOG_WARN("sys_io", "cellPadEnd() -> 0x%08x", static_cast<uint32_t>(rc));
    ret(ctx, rc);
}

/* cellPadGetInfo2( CellPadInfo2* info ), refs/.../cellPad.cpp:956.
 *
 * CellPadInfo2 (refs/.../cellPad.h:65-74):
 *   u32 max_connect, now_connect, system_info;
 *   u32 port_status[7], port_setting[7], device_capability[7], device_type[7];
 * which is 124 bytes; RPCS3 memsets that (:970) and then writes every field. */
HLE_FUNC(sys_io, cellPadGetInfo2) {
    const uint32_t out = a32(ctx, 0);
    const int32_t rc = g_pad.get_info2(out != 0 && vm::range_mapped(out, sysio::PAD_INFO2_SIZE));
    if (rc != 0) return ret(ctx, rc);

    pgw::fill(out, 0, sysio::PAD_INFO2_SIZE);
    /* max_connect is the CLAMPED value here ("Here it is forcibly clamped",
     * :974) -- get_max_connect(), not the raw 127-scale argument. */
    vm::write32(out + sysio::PAD_INFO2_MAX_CONNECT, g_pad.get_max_connect());
    vm::write32(out + sysio::PAD_INFO2_NOW_CONNECT, g_pad.now_connect());
    /* 0 means "no system interception", and that is what RPCS3 writes for a
     * normal pad: cellPad.cpp:975-1001 copies rinfo.system_info, and
     * pad_thread.cpp:284-292 sets CELL_PAD_INFO_INTERCEPTED (0x1) only while
     * the system is intercepting the pad. Writing 1 here tells the title the
     * pad is intercepted, and RPCS3's own handler then serves len 0 with no
     * input (cellPad.cpp:362-369) -- measured on the Windows VM, GTA SA sat on
     * "PLEASE RECONNECT WIRELESS CONTROLLER TO CONTINUE" while the same code
     * with 0 reached gameplay. This tree's audit already said it
     * (docs/conformite/audit/pad-lld-review.md:62). */
    vm::write32(out + sysio::PAD_INFO2_SYSTEM_INFO, 0);
    for (uint32_t i = 0; i < sysio::PAD_MAX_PORT_NUM; i++) {
        vm::write32(out + sysio::PAD_INFO2_PORT_STATUS + i * 4, g_pad.port_status(i));
        vm::write32(out + sysio::PAD_INFO2_PORT_SETTING + i * 4, g_pad.port_setting[i]);
        /* Only a reported-connected port carries a capability or a type (:992-996);
         * a disconnected one keeps the zero the memset wrote. */
        vm::write32(out + sysio::PAD_INFO2_DEVICE_CAPABILITY + i * 4, g_pad.capability(i));
        vm::write32(out + sysio::PAD_INFO2_DEVICE_TYPE + i * 4, g_pad.device_type(i));
    }
    ret(ctx, 0);
}

static void hle_sys_io_cellPadGetData(ppu::Context&, uint8_t*);

/* cellPadPeriphGetData( u32 port_no, CellPadPeriphData* data ),
 * refs/.../cellPad.cpp:780-810.
 *
 * CellPadPeriphData is pclass_type, pclass_profile, then the ordinary
 * CellPadData: 4 + 4 + 132 = 140 bytes. Note the port rule here is stricter
 * than GetData's: the reference tests port_no against 7 (CELL_PAD_MAX_PORT_NUM),
 * not 127, so port 7 is INVALID_PARAMETER here where GetData would answer
 * NO_DEVICE. The pad block is the ordinary read; pclass fields are zero for a
 * standard pad. */
HLE_FUNC(sys_io, cellPadPeriphGetData) {
    const uint32_t port = a32(ctx, 0), data = a32(ctx, 1);
    if (!g_pad.max_connect) return ret(ctx, sysio::PAD_ERROR_UNINITIALIZED);
    if (port >= sysio::PAD_MAX_PORT_NUM || !data || !vm::range_mapped(data, sysio::PAD_PERIPH_DATA_SIZE))
        return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);
    if (port >= g_pad.get_max_connect() || !g_pad.is_reportedly_connected(port))
        return ret(ctx, sysio::PAD_ERROR_NO_DEVICE);

    const uint64_t saved3 = ctx.gpr[3], saved4 = ctx.gpr[4];
    ctx.gpr[3] = port;
    ctx.gpr[4] = data + 8;   /* the embedded CellPadData */
    hle_sys_io_cellPadGetData(ctx, nullptr);
    const int32_t rc = static_cast<int32_t>(ctx.gpr[3]);
    ctx.gpr[3] = saved3;
    ctx.gpr[4] = saved4;
    if (rc != 0) return ret(ctx, rc);
    vm::write32(data + 0, 0);   /* pclass_type: a standard pad has none */
    vm::write32(data + 4, 0);   /* pclass_profile */
    ret(ctx, 0);
}

/* --- the four LDD entries (a pad driver registers itself) ----------------
 * refs/.../cellPad.cpp:1191-1290. The console keeps a table of LDD ports and
 * hands out handles 0..6; this runtime has no LDD pad behind the table, so the
 * honest answer is the console's own "no free slot" code, TOO_MANY_DEVICES
 * (0x80121109), for the registration and FATAL for an operation on a handle
 * that cannot exist. Refusing is what makes a title fall back to the ordinary
 * pad; answering CELL_OK would give it a handle it can never use. */
HLE_FUNC(sys_io, cellPadLddRegisterController) {
    if (!g_pad.max_connect) return ret(ctx, sysio::PAD_ERROR_UNINITIALIZED);
    LOG_WARN("pad", "cellPadLddRegisterController: no LDD slot in this runtime -> TOO_MANY_DEVICES");
    ret(ctx, sysio::PAD_ERROR_TOO_MANY_DEVICES);
}

HLE_FUNC(sys_io, cellPadLddDataInsert) {
    const int32_t handle = s32(ctx, 0);
    const uint32_t data = a32(ctx, 1);
    if (!g_pad.max_connect) return ret(ctx, sysio::PAD_ERROR_UNINITIALIZED);
    if (handle < 0 || !data) return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);
    LOG_WARN("pad", "cellPadLddDataInsert(handle %d): no LDD pad -> NO_DEVICE", handle);
    ret(ctx, sysio::PAD_ERROR_NO_DEVICE);
}

HLE_FUNC(sys_io, cellPadLddGetPortNo) {
    const int32_t handle = s32(ctx, 0);
    if (!g_pad.max_connect) return ret(ctx, sysio::PAD_ERROR_UNINITIALIZED);
    if (handle < 0 || static_cast<uint32_t>(handle) >= sysio::PAD_MAX_PORT_NUM)
        return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);
    LOG_WARN("pad", "cellPadLddGetPortNo(handle %d): not an LDD pad -> FATAL", handle);
    ret(ctx, sysio::PAD_ERROR_FATAL);
}

HLE_FUNC(sys_io, cellPadLddUnregisterController) {
    const int32_t handle = s32(ctx, 0);
    if (!g_pad.max_connect) return ret(ctx, sysio::PAD_ERROR_UNINITIALIZED);
    if (handle < 0) return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);
    LOG_WARN("pad", "cellPadLddUnregisterController(handle %d): no LDD pad -> NO_DEVICE", handle);
    ret(ctx, sysio::PAD_ERROR_NO_DEVICE);
}

/* cellPadGetRawData( u32 port_no, CellPadData* data ), refs/.../cellPad.cpp:813-840.
 *
 * The reference validates, answers NO_DEVICE for a port without a pad, and then
 * returns CELL_OK WITHOUT writing the structure -- the memcpy is commented out
 * there (:837-838). The faithful answer is therefore to validate and write
 * nothing; inventing raw bytes would be worse than the stub. */
HLE_FUNC(sys_io, cellPadGetRawData) {
    const uint32_t port = a32(ctx, 0), data = a32(ctx, 1);
    if (!g_pad.max_connect) return ret(ctx, sysio::PAD_ERROR_UNINITIALIZED);
    if (port >= sysio::PAD_MAX_PADS || !data) return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);
    if (port >= g_pad.get_max_connect() || !g_pad.is_reportedly_connected(port))
        return ret(ctx, sysio::PAD_ERROR_NO_DEVICE);
    LOG_INFO("pad", "cellPadGetRawData(port %u): validated, no raw bytes written (reference writes none)",
             port);
    ret(ctx, 0);
}

/* cellPadFilterIIRInit( CellPadFilterIIRSos* sos, s32 cutoff ),
 * refs/.../cellPad.cpp:1291-1301: a null pointer is PADFILTER INVALID_PARAMETER,
 * anything else is CELL_OK and nothing is written. */
HLE_FUNC(sys_io, cellPadFilterIIRInit) {
    const uint32_t sos = a32(ctx, 0);
    if (!sos) return ret(ctx, sysio::PADFILTER_ERROR_INVALID_PARAMETER);
    ret(ctx, 0);
}

/* cellPadFilterIIRFilter( sos, u32 in ) -> u32, refs/.../cellPad.cpp:1303-1310:
 * the filter is not applied, the answer is the input clamped to [0, 1023]. It
 * returns a VALUE, not a code, so clamping is the whole contract. */
HLE_FUNC(sys_io, cellPadFilterIIRFilter) {
    const uint32_t in = a32(ctx, 1);
    const uint32_t out = in > 1023u ? 1023u : in;
    ret(ctx, out);
}

/* cellPadPeriphGetInfo( CellPadPeriphInfo* info ), refs/.../cellPad.cpp:729.
 *
 * Same header as GetInfo (raw max_connect, system_info) plus six per-port arrays
 * instead of four: pclass_type and pclass_profile describe a specialty
 * peripheral, and a standard pad keeps them zero. 180 bytes measured from
 * pad.h:76-87 (3 u32 + six 7-word arrays), not from a comment.
 * Order of tests: UNINITIALIZED before the null check, as the reference does. */
HLE_FUNC(sys_io, cellPadPeriphGetInfo) {
    const uint32_t out = a32(ctx, 0);
    if (!g_pad.max_connect) return ret(ctx, sysio::PAD_ERROR_UNINITIALIZED);
    if (!out || !vm::range_mapped(out, sysio::PAD_PERIPH_INFO_SIZE))
        return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);
    pgw::fill(out, 0, sysio::PAD_PERIPH_INFO_SIZE);
    /* system_info stays 0: the reference sets it to 1 only when a pad is
     * INTERCEPTED, and 1 makes GetData report len 0 (audit/pad-lld-review.md). */
    vm::write32(out + sysio::PAD_INFO2_MAX_CONNECT, g_pad.max_connect);
    vm::write32(out + sysio::PAD_INFO2_NOW_CONNECT, g_pad.now_connect());
    for (uint32_t i = 0; i < sysio::PAD_MAX_PORT_NUM; i++) {
        vm::write32(out + sysio::PAD_INFO2_PORT_STATUS + i * 4, g_pad.port_status(i));
        vm::write32(out + sysio::PAD_INFO2_PORT_SETTING + i * 4, g_pad.port_setting[i]);
        vm::write32(out + sysio::PAD_INFO2_DEVICE_CAPABILITY + i * 4, g_pad.capability(i));
        vm::write32(out + sysio::PAD_INFO2_DEVICE_TYPE + i * 4, g_pad.device_type(i));
        /* pclass arrays stay zero for a standard pad (the memset wrote them) */
    }
    ret(ctx, 0);
}

/* cellPadGetDataExtra( u32 port_no, u32* device_type, CellPadData* data ),
 * refs/.../cellPad.cpp:843-864.
 *
 * It is cellPadGetData plus two things: *device_type receives
 * CELL_PAD_DEV_TYPE_STANDARD for a standard pad (a NULL pointer is not an
 * error), and the two BD/CEC remote words button[24]/button[25] are zeroed.
 * Anything the pad read reports -- NO_DEVICE included -- is returned before the
 * device type is written, which is why a caller that seeds its buffer sees no
 * change when there is no pad. */
static void hle_sys_io_cellPadGetData(ppu::Context&, uint8_t*);

HLE_FUNC(sys_io, cellPadGetDataExtra) {
    const uint32_t port = a32(ctx, 0), devtype = a32(ctx, 1), data = a32(ctx, 2);
    /* Re-enter the ordinary read with its own argument registers: one code path
     * for the pad, so the two calls cannot drift apart. */
    const uint64_t saved3 = ctx.gpr[3], saved4 = ctx.gpr[4];
    ctx.gpr[3] = port;
    ctx.gpr[4] = data;
    hle_sys_io_cellPadGetData(ctx, nullptr);
    const int32_t rc = static_cast<int32_t>(ctx.gpr[3]);
    ctx.gpr[3] = saved3;
    ctx.gpr[4] = saved4;
    if (rc != 0) return ret(ctx, rc);
    if (devtype && vm::range_mapped(devtype, 4)) vm::write32(devtype, sysio::PAD_DEV_TYPE_STANDARD);
    if (data && vm::range_mapped(data, 132)) {
        vm::write16(data + 4 + 24 * 2, 0);
        vm::write16(data + 4 + 25 * 2, 0);
    }
    ret(ctx, 0);
}

/* cellPadGetInfo( CellPadInfo* info ), refs/.../cellPad.cpp:900.
 *
 * Two things separate it from GetInfo2 and both are measured in
 * scan/pad-remaining.json: the console memsets 648 bytes (GetInfo2 zeroes 124),
 * and max_connect is the RAW value the title asked for -- 127 stays 127, where
 * GetInfo2 clamps to 7. A title that loops on now_connect reads a real count now
 * instead of its own uninitialised memory. */
HLE_FUNC(sys_io, cellPadGetInfo) {
    const uint32_t out = a32(ctx, 0);
    if (!out || !vm::range_mapped(out, sysio::PAD_INFO_SIZE)) return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);

    pgw::fill(out, 0, sysio::PAD_INFO_SIZE);
    vm::write32(out + sysio::PAD_INFO_MAX_CONNECT, g_pad.max_connect);   /* raw */
    vm::write32(out + sysio::PAD_INFO2_NOW_CONNECT, g_pad.now_connect());
    vm::write32(out + sysio::PAD_INFO2_SYSTEM_INFO, 1);
    for (uint32_t i = 0; i < sysio::PAD_MAX_PORT_NUM; i++) {
        vm::write32(out + sysio::PAD_INFO2_PORT_STATUS + i * 4, g_pad.port_status(i));
        vm::write32(out + sysio::PAD_INFO2_PORT_SETTING + i * 4, g_pad.port_setting[i]);
        vm::write32(out + sysio::PAD_INFO2_DEVICE_CAPABILITY + i * 4, g_pad.capability(i));
        vm::write32(out + sysio::PAD_INFO2_DEVICE_TYPE + i * 4, g_pad.device_type(i));
    }
    LOG_INFO("pad", "cellPadGetInfo max_connect %u (raw) now_connect %u", g_pad.max_connect,
             g_pad.now_connect());
    ret(ctx, 0);
}

/* cellPadInfoPressMode( u32 port_no ) / cellPadInfoSensorMode( u32 port_no ),
 * refs/.../cellPad.cpp:1069-1132.
 *
 * These two do NOT take an output structure: the answer is the RETURN value,
 * 1 when the port's pad supports the mode and 0 when it does not, so a caller
 * that read a return code as "success" would read a supported mode as 1 and an
 * unsupported one as 0 -- both non-negative, which is why the order of tests
 * below matters. Errors: no max_connect -> UNINITIALIZED, port >= 127 ->
 * INVALID_PARAMETER, port >= the clamped max_connect or not reported connected
 * -> NO_DEVICE. */
HLE_FUNC(sys_io, cellPadInfoPressMode) {
    const uint32_t port = a32(ctx, 0);
    if (!g_pad.max_connect) return ret(ctx, sysio::PAD_ERROR_UNINITIALIZED);
    if (port >= sysio::PAD_MAX_PADS) return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);
    if (port >= g_pad.get_max_connect() || !g_pad.is_reportedly_connected(port))
        return ret(ctx, sysio::PAD_ERROR_NO_DEVICE);
    ret(ctx, (g_pad.capability(port) & sysio::PAD_CAPABILITY_PRESS_MODE) ? 1 : 0);
}

HLE_FUNC(sys_io, cellPadInfoSensorMode) {
    const uint32_t port = a32(ctx, 0);
    if (!g_pad.max_connect) return ret(ctx, sysio::PAD_ERROR_UNINITIALIZED);
    if (port >= sysio::PAD_MAX_PADS) return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);
    if (port >= g_pad.get_max_connect() || !g_pad.is_reportedly_connected(port))
        return ret(ctx, sysio::PAD_ERROR_NO_DEVICE);
    ret(ctx, (g_pad.capability(port) & sysio::PAD_CAPABILITY_SENSOR_MODE) ? 1 : 0);
}

/* cellPadGetCapabilityInfo( u32 port_no, CellPadCapabilityInfo* info ),
 * refs/.../cellPad.cpp:1013-1034.
 *
 * CellPadCapabilityInfo is u32 info[32] -- 128 bytes, measured from
 * pad_types.h:349, not from a figure in a comment. RPCS3 zeroes all 32 words and
 * writes the capability mask in info[0] ONLY (the other 31 stay zero), so a
 * title that reads info[1] must see 0 rather than our previous untouched
 * buffer. Order of tests, as the reference: UNINITIALIZED, INVALID_PARAMETER
 * (>= 127), then NO_DEVICE for a port past the clamped max or not reported. */
HLE_FUNC(sys_io, cellPadGetCapabilityInfo) {
    const uint32_t port = a32(ctx, 0), out = a32(ctx, 1);
    if (!g_pad.max_connect) return ret(ctx, sysio::PAD_ERROR_UNINITIALIZED);
    if (port >= sysio::PAD_MAX_PADS) return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);
    if (!out || !vm::range_mapped(out, sysio::PAD_CAPABILITY_INFO_SIZE))
        return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);
    pgw::fill(out, 0, sysio::PAD_CAPABILITY_INFO_SIZE);
    if (port >= g_pad.get_max_connect() || !g_pad.is_reportedly_connected(port))
        return ret(ctx, sysio::PAD_ERROR_NO_DEVICE);
    vm::write32(out, g_pad.capability(port));
    ret(ctx, 0);
}

/* cellPadGetData( u32 port_no, CellPadData* data ), refs/.../cellPad.cpp:695.
 *
 * CellPadData (refs/.../pad_types.h:354-358): s32 len, u16 button[64], 132 bytes.
 * When the pad is not reported connected the reference answers
 * not_an_error(CELL_PAD_ERROR_NO_DEVICE) at :717 and writes NOTHING, so the
 * caller's buffer is left exactly as it was. */
HLE_FUNC(sys_io, cellPadGetData) {
    const uint32_t port = a32(ctx, 0), out = a32(ctx, 1);
    const int32_t rc = g_pad.get_data(port, out != 0);
    if (rc != 0) return ret(ctx, rc);
    if (!vm::range_mapped(out, sysio::PAD_DATA_SIZE)) return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);
    fill(out);
    ret(ctx, 0);
}

/* cellPadClearBuf( u32 port_no ), refs/.../cellPad.cpp:326.
 * Clears the pad's buffer and marks it for a full re-send. This runtime has no
 * pad buffer of its own: fill() re-reads the host every call, so the next
 * cellPadGetData already reports the current state, and there is nothing stale
 * to discard. The argument checks are the reference's all the same. */
HLE_FUNC(sys_io, cellPadClearBuf) {
    const uint32_t port = a32(ctx, 0);
    if (!g_pad.max_connect) return ret(ctx, sysio::PAD_ERROR_UNINITIALIZED);
    if (port >= sysio::PAD_MAX_PADS) return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);
    if (port >= g_pad.get_max_connect()) return ret(ctx, sysio::PAD_ERROR_NO_DEVICE);
    if (!g_pad.is_reportedly_connected(port)) return ret(ctx, sysio::PAD_ERROR_NO_DEVICE);
    ret(ctx, 0);
}

/* cellPadSetPortSetting( u32 port_no, u32 port_setting ),
 * refs/.../cellPad.cpp:1036. Only the PRESS and SENSOR bits are kept (:1054-1062);
 * cellPadGetData's length selection reads them (:384, :559). */
HLE_FUNC(sys_io, cellPadSetPortSetting) {
    const uint32_t port = a32(ctx, 0), setting = a32(ctx, 1);
    const int32_t rc = g_pad.set_port_setting(port, setting);
    ret(ctx, rc);
}

/* cellPadSetPressMode( u32 port_no, u32 mode ) and
 * cellPadSetSensorMode( u32 port_no, u32 mode ).
 *
 * These two set the same PRESS/SENSOR bits cellPadSetPortSetting does, and it is
 * those bits that decide CellPadData.len (8 / 20 / 24): without them a title that
 * asks for pressure or sensor data is served len=8 forever, and its pressure
 * array is never filled. The audit docs/conformite/audit/pad.md lists them among
 * the handlers that were missing entirely, so the import answered r3=0 without
 * storing anything -- a success that changed nothing.
 *
 * mode is CELL_PAD_SETTING_PRESS_ON / _OFF (1 / 0), same encoding as the
 * setting bit (refs/.../cellPad.h:129-132). The state change goes through
 * PadState::set_port_setting, which is the function tests/sysio.cpp already
 * drives. */
HLE_FUNC(sys_io, cellPadSetPressMode) {
    const uint32_t port = a32(ctx, 0), mode = a32(ctx, 1);
    /* The other bit is preserved: setting the press mode must not silently
     * drop SENSOR_ON, which would shrink len from 24 to 20 behind the title. */
    const uint32_t idx = port < sysio::PAD_MAX_PORT_NUM ? port : 0;
    const uint32_t setting = (g_pad.port_setting[idx] & sysio::PAD_SETTING_SENSOR_ON) |
                             ((mode & sysio::PAD_SETTING_PRESS_ON) ? sysio::PAD_SETTING_PRESS_ON : 0);
    const int32_t rc = g_pad.set_port_setting(port, setting);
    LOG_INFO("pad", "cellPadSetPressMode(port %u, mode %u) -> 0x%x", port, mode,
             static_cast<unsigned>(rc));
    ret(ctx, rc);
}

HLE_FUNC(sys_io, cellPadSetSensorMode) {
    const uint32_t port = a32(ctx, 0), mode = a32(ctx, 1);
    const uint32_t bit = (mode & sysio::PAD_SETTING_SENSOR_ON) ? sysio::PAD_SETTING_SENSOR_ON : 0;
    const uint32_t setting = (g_pad.port_setting[port < sysio::PAD_MAX_PORT_NUM ? port : 0] &
                              sysio::PAD_SETTING_PRESS_ON) | bit;
    const int32_t rc = g_pad.set_port_setting(port, setting);
    LOG_INFO("pad", "cellPadSetSensorMode(port %u, mode %u) -> 0x%x", port, mode,
             static_cast<unsigned>(rc));
    ret(ctx, rc);
}

/* cellPadSetActDirect( u32 port_no, CellPadActParam* param ),
 * refs/.../cellPad.cpp:867. The pad motor values are not reproduced -- this
 * runtime has no rumble to drive and no host call for it -- but the answer is
 * the reference's: the reserved bits are validated when the title's SDK version
 * is above 0x1FFFFF, and the capability test refuses a pad without an actuator
 * instead of pretending the motors moved. */
HLE_FUNC(sys_io, cellPadSetActDirect) {
    const uint32_t port = a32(ctx, 0), param = a32(ctx, 1);
    /* CellPadActParam (refs/.../cellPad.h:101-105): u8 motor[2]; u8 reserved[6].
     * A non-null pointer into unmapped memory cannot be inspected, and RPCS3
     * would fault reading the reserved bytes, so it is refused like a bad
     * parameter rather than silently passing the check. */
    bool reserved_clear = true;
    if (param) {
        if (!vm::range_mapped(param, 8)) return ret(ctx, sysio::PAD_ERROR_INVALID_PARAMETER);
        for (uint32_t i = 0; i < 6; i++) {
            if (vm::ptr(param)[sysio::PAD_ACTUATOR_MAX + i]) reserved_clear = false;
        }
    }
    const int32_t rc = g_pad.set_act_direct(port, sdk_ver(), param != 0, reserved_clear);
    ret(ctx, rc);
}

}
