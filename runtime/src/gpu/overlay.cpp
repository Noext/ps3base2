/* The diagnostic overlay: one runtime feature, four levels, no game condition.
 *
 * Why it lives in its own translation unit: it was first written inside
 * wgpu_backend.cpp, which is compiled only when PS3BASE_HAVE_WGPU is set, and
 * the moment a caller outside that guard existed (the gamepad combination) a
 * build without the wgpu drop failed to link on symbols that have nothing to do
 * with the renderer. Here the overlay is always compiled and always answers.
 *
 * Why the frame is drawn here and not in the renderer: a console has no wgpu
 * surface (uwp_entry deliberately ignores the panel), so the overlay block in
 * present_frame() is unreachable there. The frame the host actually displays is
 * the one ps3base_uwp_read_frame() copies out, so the panel is rasterised into
 * that copy: BGRA, no GPU work, works in every configuration.
 *
 * Cost when off: level() is one relaxed load, and every counter feeder tests it
 * before touching an atomic, so a level-0 run pays a load and a taken branch.
 */
#include "overlay.h"

#include "runtime/build_id.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#else
#include <ctime>
#endif

/* The runtime's own numbers. Declared here rather than pulling their headers,
 * which drag the renderer into this file: these three are the only ones the
 * overlay needs. */
namespace lv2 {
uint64_t rsx_flip_count();
uint64_t mem_used_bytes();
uint64_t live_spu_groups();
bool live_spu_groups_try(uint64_t& out);
}
namespace guest {
uint64_t live_threads();
bool live_threads_try(uint64_t& out);
}

namespace gpu::overlay {
namespace {

/* -1 unseeded, else the level. Owned here once seeded, so the gamepad
 * combination changes it without a restart. */
std::atomic<int> g_level{-1};
/* 1 while the per-frame counters are wanted (level 3). Kept as its own atomic
 * so the hot feeders do not have to compare a range. */
std::atomic<int> g_collect{0};

__attribute__((noinline)) int seed() {
    const char* e = std::getenv("PS3BASE_FPS_OVERLAY");
    if (!e) {
        /* No environment: on a desktop nothing copies <GOWA_ROOT>/fps_overlay
         * into it the way the UWP entry does, so the same file is read here.
         * Without this, the pad chord said "saved" and the level was gone at
         * the next launch. First digit only, same rule as the entry. */
        const char* root = std::getenv("GOWA_ROOT");
        if (!root || !*root) return 0;
        std::string path(root);
        if (path.back() != '\\' && path.back() != '/') path += '/';
        path += "fps_overlay";
        std::FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return 0;
        int lvl = 1;   /* present with no digit still means 1 */
        for (int i = 0; i < 8; ++i) {
            const int c = std::fgetc(f);
            if (c == EOF) break;
            if (c >= '0' && c <= '9') { lvl = c - '0'; break; }
        }
        std::fclose(f);
        return std::min(lvl, 3);
    }
    /* Compatibility: a file that exists but carries nothing means level 1, and
     * so does a non-numeric value. An explicit 0 is the off level, because the
     * levels are now a scale and "0" cannot mean "on". */
    char* end = nullptr;
    const long v = std::strtol(e, &end, 10);
    if (end == e || v < 0) return 1;   /* present, unreadable -> 1 */
    return int(std::min<long>(v, 3));
}

int current() {
    int l = g_level.load(std::memory_order_relaxed);
    if (l < 0) {
        l = seed();
        g_level.store(l, std::memory_order_relaxed);
        g_collect.store(l >= 3 ? 1 : 0, std::memory_order_relaxed);
    }
    return l;
}

/* ---- counters ---------------------------------------------------------- */

std::atomic<uint64_t> c_draws{0}, c_pipes{0}, c_shaders{0}, c_shader_words{0};
std::atomic<uint64_t> c_texb{0}, c_bufb{0}, c_files{0}, c_fileb{0}, c_slowsc{0};
std::atomic<uint64_t> c_texn{0}, c_bufn{0}, t_texn{0}, t_bufn{0};
std::atomic<uint32_t> c_slow_n{0};
std::atomic<uint64_t> c_slow_us{0};
std::atomic<uint64_t> t_draws{0}, t_pipes{0}, t_shaders{0}, t_texb{0}, t_bufb{0},
    t_files{0}, t_fileb{0}, t_slowsc{0};

struct Delta {
    uint64_t draws = 0, pipes = 0, shaders = 0, texb = 0, bufb = 0, files = 0,
             fileb = 0, slowsc = 0;
    uint64_t texn = 0, bufn = 0;
    uint32_t slow_n = 0;
    uint64_t slow_us = 0;
};

uint64_t take(std::atomic<uint64_t>& c) { return c.exchange(0, std::memory_order_relaxed); }
uint32_t take32(std::atomic<uint32_t>& c) { return c.exchange(0, std::memory_order_relaxed); }

Delta take_delta() {
    Delta d;
    d.draws = take(c_draws);
    d.pipes = take(c_pipes);
    d.shaders = take(c_shaders);
    d.texb = take(c_texb);
    d.bufb = take(c_bufb);
    d.files = take(c_files);
    d.fileb = take(c_fileb);
    d.slowsc = take(c_slowsc);
    d.texn = take(c_texn);
    d.bufn = take(c_bufn);
    d.slow_n = take32(c_slow_n);
    d.slow_us = take(c_slow_us);
    return d;
}

}  // namespace

/* ---- level ------------------------------------------------------------- */

int level() { return current(); }

void set_level(int lvl) {
    const int l = std::max(0, std::min(3, lvl));
    if (l >= 3) {
        /* The totals count only while level 3 collects, so they are totals
         * SINCE LEVEL 3: every entry into 3 restarts them at zero, which is what
         * the label on screen says. */
        t_draws = t_pipes = t_shaders = t_texb = t_bufb = 0;
        t_files = t_fileb = t_slowsc = t_texn = t_bufn = 0;
    }
    g_level.store(l, std::memory_order_relaxed);
    g_collect.store(l >= 3 ? 1 : 0, std::memory_order_relaxed);
}

void cycle_level() { set_level((current() + 1) & 3); }

bool enabled() { return current() > 0; }

bool persist() {
    const char* root = std::getenv("GOWA_ROOT");
    if (!root || !*root) return false;
    std::string path(root);
    if (path.back() != '\\' && path.back() != '/') path += '/';
    path += "fps_overlay";
    const int l = current();
    if (l <= 0) {
        /* Absence IS the off state: removing a file that is not there reached
         * the requested state, and reporting NOT saved would be a false alarm. */
        const int rc = std::remove(path.c_str());
        return rc == 0 || errno == ENOENT;
    }
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool put = std::fputc('0' + l, f) != EOF;
    const bool closed = std::fclose(f) == 0;
    return put && closed;
}

bool fps_enabled() { return enabled(); }
void fps_set(bool on) { set_level(on ? 1 : 0); }
/* The counter is level 1; leaving a higher level with the same button means
 * "off", which is what a toggle is expected to do from any state. */
void fps_toggle() { set_level(current() > 0 ? 0 : 1); }
bool fps_persist() { return persist(); }

/* ---- feeders ----------------------------------------------------------- */

namespace stats {

void draw() {
    if (!g_collect.load(std::memory_order_relaxed)) return;
    c_draws.fetch_add(1, std::memory_order_relaxed);
    t_draws.fetch_add(1, std::memory_order_relaxed);
}

void pipeline_created() {
    if (!g_collect.load(std::memory_order_relaxed)) return;
    c_pipes.fetch_add(1, std::memory_order_relaxed);
    t_pipes.fetch_add(1, std::memory_order_relaxed);
}

void shader_created(uint64_t words) {
    if (!g_collect.load(std::memory_order_relaxed)) return;
    c_shaders.fetch_add(1, std::memory_order_relaxed);
    t_shaders.fetch_add(1, std::memory_order_relaxed);
    c_shader_words.fetch_add(words, std::memory_order_relaxed);
}

void tex_upload(uint64_t bytes) {
    if (!g_collect.load(std::memory_order_relaxed)) return;
    c_texb.fetch_add(bytes, std::memory_order_relaxed);
    t_texb.fetch_add(bytes, std::memory_order_relaxed);
    c_texn.fetch_add(1, std::memory_order_relaxed);
    t_texn.fetch_add(1, std::memory_order_relaxed);
}

void buf_upload(uint64_t bytes) {
    if (!g_collect.load(std::memory_order_relaxed)) return;
    c_bufb.fetch_add(bytes, std::memory_order_relaxed);
    t_bufb.fetch_add(bytes, std::memory_order_relaxed);
    c_bufn.fetch_add(1, std::memory_order_relaxed);
    t_bufn.fetch_add(1, std::memory_order_relaxed);
}

void file_read(uint64_t bytes, double ms) {
    if (!g_collect.load(std::memory_order_relaxed)) return;
    c_files.fetch_add(1, std::memory_order_relaxed);
    c_fileb.fetch_add(bytes, std::memory_order_relaxed);
    t_files.fetch_add(1, std::memory_order_relaxed);
    t_fileb.fetch_add(bytes, std::memory_order_relaxed);
    (void)ms;   /* the dispatcher times the syscall itself; counting the read
                 * here too would report one slow operation twice */
}

void syscall_slow(uint32_t number, uint64_t us) {
    if (!g_collect.load(std::memory_order_relaxed)) return;
    c_slowsc.fetch_add(1, std::memory_order_relaxed);
    t_slowsc.fetch_add(1, std::memory_order_relaxed);
    /* Name the worst call of the frame: "a syscall was slow" is not actionable,
     * "sys_fs_read took 41 ms" is. */
    if (us > c_slow_us.load(std::memory_order_relaxed)) {
        c_slow_us.store(us, std::memory_order_relaxed);
        c_slow_n.store(number, std::memory_order_relaxed);
    }
}

}  // namespace stats

/* ---- rasteriser -------------------------------------------------------- */

namespace {

constexpr int kScale = 4;                    /* 3x5 glyph at 4x = 12x20 px */
constexpr int kAdvance = 4 * kScale;         /* 3 columns + one blank */
constexpr int kLineH = 6 * kScale;

struct Glyph { char c; unsigned char row[5]; };
const Glyph kGlyphs[] = {
    {'0', {0x7, 0x5, 0x5, 0x5, 0x7}}, {'1', {0x2, 0x6, 0x2, 0x2, 0x7}},
    {'2', {0x7, 0x1, 0x7, 0x4, 0x7}}, {'3', {0x7, 0x1, 0x7, 0x1, 0x7}},
    {'4', {0x5, 0x5, 0x7, 0x1, 0x1}}, {'5', {0x7, 0x4, 0x7, 0x1, 0x7}},
    {'6', {0x7, 0x4, 0x7, 0x5, 0x7}}, {'7', {0x7, 0x1, 0x1, 0x1, 0x1}},
    {'8', {0x7, 0x5, 0x7, 0x5, 0x7}}, {'9', {0x7, 0x5, 0x7, 0x1, 0x7}},
    {'A', {0x2, 0x5, 0x7, 0x5, 0x5}}, {'B', {0x6, 0x5, 0x6, 0x5, 0x6}},
    {'C', {0x3, 0x4, 0x4, 0x4, 0x3}}, {'D', {0x6, 0x5, 0x5, 0x5, 0x6}},
    {'E', {0x7, 0x4, 0x6, 0x4, 0x7}}, {'F', {0x7, 0x4, 0x6, 0x4, 0x4}},
    {'G', {0x3, 0x4, 0x5, 0x5, 0x3}}, {'H', {0x5, 0x5, 0x7, 0x5, 0x5}},
    {'I', {0x7, 0x2, 0x2, 0x2, 0x7}}, {'J', {0x1, 0x1, 0x1, 0x5, 0x2}},
    {'K', {0x5, 0x5, 0x6, 0x5, 0x5}}, {'L', {0x4, 0x4, 0x4, 0x4, 0x7}},
    {'M', {0x5, 0x7, 0x7, 0x5, 0x5}}, {'N', {0x5, 0x7, 0x7, 0x7, 0x5}},
    {'O', {0x2, 0x5, 0x5, 0x5, 0x2}}, {'P', {0x6, 0x5, 0x6, 0x4, 0x4}},
    {'Q', {0x2, 0x5, 0x5, 0x6, 0x3}}, {'R', {0x6, 0x5, 0x6, 0x5, 0x5}},
    {'S', {0x7, 0x4, 0x7, 0x1, 0x7}}, {'T', {0x7, 0x2, 0x2, 0x2, 0x2}},
    {'U', {0x5, 0x5, 0x5, 0x5, 0x7}}, {'V', {0x5, 0x5, 0x5, 0x5, 0x2}},
    {'W', {0x5, 0x5, 0x7, 0x7, 0x5}}, {'X', {0x5, 0x5, 0x2, 0x5, 0x5}},
    {'Y', {0x5, 0x5, 0x2, 0x2, 0x2}}, {'Z', {0x7, 0x1, 0x2, 0x4, 0x7}},
    {':', {0x0, 0x2, 0x0, 0x2, 0x0}}, {'.', {0x0, 0x0, 0x0, 0x0, 0x2}},
    {'/', {0x1, 0x1, 0x2, 0x4, 0x4}}, {'%', {0x5, 0x1, 0x2, 0x4, 0x5}},
    {'-', {0x0, 0x0, 0x7, 0x0, 0x0}}, {'+', {0x0, 0x2, 0x7, 0x2, 0x0}},
    {'>', {0x4, 0x2, 0x1, 0x2, 0x4}}, {'(', {0x1, 0x2, 0x2, 0x2, 0x1}},
    {')', {0x4, 0x2, 0x2, 0x2, 0x4}}, {'=', {0x0, 0x7, 0x0, 0x7, 0x0}},
    {'#', {0x5, 0x7, 0x5, 0x7, 0x5}},
    {' ', {0x0, 0x0, 0x0, 0x0, 0x0}},
};

const Glyph* glyph_for(char c) {
    for (const Glyph& g : kGlyphs)
        if (g.c == c) return &g;
    return &kGlyphs[sizeof kGlyphs / sizeof kGlyphs[0] - 1];
}

/* A dark, semi-transparent panel: the frame behind it keeps 28 % of its light,
 * which is enough contrast for white text at 1080p without hiding the game. */
void darken(uint8_t* px, unsigned w, unsigned h, int x, int y, int rw, int rh) {
    for (int yy = y; yy < y + rh && yy < int(h); ++yy) {
        if (yy < 0) continue;
        for (int xx = x; xx < x + rw && xx < int(w); ++xx) {
            if (xx < 0) continue;
            uint8_t* o = px + (size_t(yy) * w + unsigned(xx)) * 4;
            o[0] = uint8_t(o[0] * 72 / 255);
            o[1] = uint8_t(o[1] * 72 / 255);
            o[2] = uint8_t(o[2] * 72 / 255);
        }
    }
}

void glyph(uint8_t* px, unsigned w, unsigned h, const Glyph* g, int x, int y,
           uint8_t r, uint8_t gr, uint8_t b) {
    for (int row = 0; row < 5; ++row) {
        const unsigned char bits = g->row[row];
        for (int col = 0; col < 3; ++col) {
            if (!(bits & (1u << (2 - col)))) continue;
            for (int dy = 0; dy < kScale; ++dy) {
                for (int dx = 0; dx < kScale; ++dx) {
                    const int px_x = x + col * kScale + dx, px_y = y + row * kScale + dy;
                    if (px_x < 0 || px_y < 0 || px_x >= int(w) || px_y >= int(h)) continue;
                    uint8_t* o = px + (size_t(px_y) * w + unsigned(px_x)) * 4;
                    o[0] = b; o[1] = gr; o[2] = r; o[3] = 0xFF;
                }
            }
        }
    }
}

int text(uint8_t* px, unsigned w, unsigned h, const char* s, int x, int y,
         uint8_t r = 0xFF, uint8_t g = 0xFF, uint8_t b = 0xFF) {
    int cx = x;
    for (const char* c = s; *c; ++c, cx += kAdvance) glyph(px, w, h, glyph_for(*c), cx, y, r, g, b);
    return cx - x;
}

double cpu_seconds() {
#if defined(_WIN32)
    FILETIME create, exit, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &create, &exit, &kernel, &user)) return 0.0;
    auto to_s = [](const FILETIME& f) {
        return (double((uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime)) / 1e7;
    };
    return to_s(kernel) + to_s(user);
#else
    timespec ts{};
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts) != 0) return 0.0;
    return double(ts.tv_sec) + double(ts.tv_nsec) / 1e9;
#endif
}

struct Window { double ms; std::chrono::steady_clock::time_point at; };

/* Frame history: 168 samples is the graph, a little over two seconds at 60. */
constexpr int kHist = 168;
double g_hist[kHist] = {};
int g_hist_at = 0;
std::vector<Window> g_window;      /* last one second, for min/avg/max */
std::string g_spike;               /* cause of the last frame above 50 ms */
double g_spike_ms = 0.0;

void remember(double ms) {
    g_hist[g_hist_at] = ms;
    g_hist_at = (g_hist_at + 1) % kHist;
    const auto now = std::chrono::steady_clock::now();
    g_window.push_back({ms, now});
    while (!g_window.empty() &&
           std::chrono::duration<double>(now - g_window.front().at).count() > 1.0)
        g_window.erase(g_window.begin());
}

void graph(uint8_t* px, unsigned w, unsigned h, int x, int y, int gw, int gh) {
    const int bars = std::min(kHist, gw / 3);
    for (int i = 0; i < bars; ++i) {
        /* Oldest on the left. */
        const int idx = (g_hist_at + kHist - bars + i) % kHist;
        const double ms = g_hist[idx];
        if (ms <= 0.0) continue;
        double frac = ms / 100.0;   /* 100 ms fills the column */
        frac = std::min(1.0, std::max(0.0, frac));
        const int bh = int(frac * gh + 0.5);
        uint8_t r = 0x40, g = 0xE0, b = 0x40;   /* under 20 ms: green */
        if (ms >= 50.0) { r = 0xE0; g = 0x30; b = 0x30; }
        else if (ms >= 20.0) { r = 0xE0; g = 0xC0; b = 0x30; }
        for (int yy = y + gh - bh; yy < y + gh; ++yy)
            for (int xx = x + i * 3; xx < x + i * 3 + 2; ++xx) {
                if (xx < 0 || yy < 0 || xx >= int(w) || yy >= int(h)) continue;
                uint8_t* o = px + (size_t(yy) * w + unsigned(xx)) * 4;
                o[0] = b; o[1] = g; o[2] = r; o[3] = 0xFF;
            }
    }
    /* The 16.7 ms budget, so "over budget" is visible without arithmetic. */
    const int by = y + gh - int(gh * 16.7 / 100.0 + 0.5);
    for (int xx = x; xx < x + bars * 3; ++xx) {
        if (xx < 0 || by < 0 || xx >= int(w) || by >= int(h)) continue;
        uint8_t* o = px + (size_t(by) * w + unsigned(xx)) * 4;
        o[0] = 0x80; o[1] = 0x80; o[2] = 0x80; o[3] = 0xFF;
    }
}

/* CPU busy over the sampling interval: the process's own CPU seconds against
 * wall time, so 100 % is one core and 400 % is four. Sampled at most twice a
 * second, which is the rate a human reads it at. */
double cpu_percent() {
    static double last_cpu = 0.0;
    static std::chrono::steady_clock::time_point last_wall{};
    static double pct = 0.0;
    const auto now = std::chrono::steady_clock::now();
    const double cpu = cpu_seconds();
    if (last_wall.time_since_epoch().count() == 0) {
        last_wall = now;
        last_cpu = cpu;
        return 0.0;
    }
    const double wall = std::chrono::duration<double>(now - last_wall).count();
    if (wall >= 0.5) {
        pct = (cpu - last_cpu) / wall * 100.0;
        last_cpu = cpu;
        last_wall = now;
    }
    return pct;
}

}  // namespace

/* ---- the frame --------------------------------------------------------- */

void stamp_frame(uint8_t* bgra, size_t bytes) {
    /* The shell's presentation gate compares a 64-bit hash of this buffer with
     * the previous reading -- one byte every 4096, starting at 0, plus the last
     * 64 -- and calls Present only when it differs; it also drops the very
     * first reading (reads > 1). A still picture therefore never reaches the
     * television: the guest flips at 30 Hz, the panel keeps its initial black,
     * and the two are indistinguishable from a failed render.
     *
     * Toggling the low bit of byte 0 makes each new guest frame count as new.
     * Byte 0 is sampled by the gate and is one bit of the top-left pixel's blue
     * channel, so it is invisible. When the guest is idle the same bit is
     * toggled every 250 ms, which also covers the first frame: the panel shows
     * the newest published frame within a quarter second, whatever the title.
     * This is a property of how the console presents, not of any game. */
    if (!bgra || bytes == 0) return;
    static uint64_t seen = ~0ull;
    static bool bit = false;
    static std::chrono::steady_clock::time_point last{};
    const uint64_t flips = lv2::rsx_flip_count();
    const auto now = std::chrono::steady_clock::now();
    const bool new_frame = flips != seen;
    const bool tick = last.time_since_epoch().count() == 0 ||
                      std::chrono::duration<double>(now - last).count() >= 0.25;
    if (!new_frame && !tick) return;
    seen = flips;
    last = now;
    bit = !bit;
    bgra[0] = uint8_t((bgra[0] & 0xFEu) | (bit ? 1u : 0u));
}


void draw_frame(uint8_t* bgra, unsigned w, unsigned h) {
    const int lvl = current();
    if (lvl <= 0 || !bgra || w < 240 || h < 80) return;

    /* Rate from the guest's own flips, not from how often the host polls. */
    static uint64_t last_flips = 0;
    static uint64_t rate_flips = 0;
    static std::chrono::steady_clock::time_point last_t{};
    static std::chrono::steady_clock::time_point rate_t{};
    static double fps = 0.0;
    static double frame_ms = 0.0;

    const uint64_t flips = lv2::rsx_flip_count();
    const auto now = std::chrono::steady_clock::now();
    const bool first = last_t.time_since_epoch().count() == 0;
    if (first) {
        last_t = rate_t = now;
        last_flips = rate_flips = flips;
    }
    const uint64_t new_flips = flips > last_flips ? flips - last_flips : 0;
    double interval_ms = 0.0;
    if (new_flips && !first) {
        const double dt = std::chrono::duration<double>(now - last_t).count();
        interval_ms = dt * 1000.0;
        frame_ms = interval_ms / double(new_flips);
        if (lvl >= 2 && frame_ms > 0.0) remember(frame_ms);
        last_flips = flips;
        last_t = now;
    }
    /* The displayed rate is an average over at least half a second, so it does
     * not flicker between one frame and the next. */
    const double span = std::chrono::duration<double>(now - rate_t).count();
    if (span >= 0.5) {
        fps = double(flips - rate_flips) / span;
        rate_flips = flips;
        rate_t = now;
    }
    if (!first && frame_ms > 100000.0) frame_ms = 100000.0;   /* nonsense guard */

    /* One drain per COMPLETED guest frame. Draining on every host poll would
     * overwrite the cause with the empty delta of the poll that follows the
     * stall -- the read_frame path is polled faster than the guest flips. */
    static Delta d;
    if (lvl >= 3 && new_flips) d = take_delta();
    /* The trigger is the whole interval, not its mean: a 200 ms stall followed
     * by nine fast frames has a mean of 25 ms, and gating on the mean made the
     * stall disappear from the line that exists to name it. The line prints the
     * interval and how many frames it held, so the two readings cannot be
     * confused. */
    if (lvl >= 3 && new_flips && interval_ms > 50.0) {
        char buf[256];
        std::snprintf(buf, sizeof buf,
                      "LVL %d SPIKE %.0fMS/%lluF PIPE %llu SHAD %llu TEX %lluKB READ %llu/%lluKB DRAW %llu SC %llu #%u %lluUS",
                      lvl, interval_ms, (unsigned long long)new_flips,
                      (unsigned long long)d.pipes, (unsigned long long)d.shaders,
                      (unsigned long long)(d.texb >> 10), (unsigned long long)d.files,
                      (unsigned long long)(d.fileb >> 10), (unsigned long long)d.draws,
                      (unsigned long long)d.slowsc, d.slow_n, (unsigned long long)d.slow_us);
        g_spike = buf;
        g_spike_ms = frame_ms;
    }

    /* THR and SPUGRP come from mutex-protected registries. Taking those locks
     * on the publish path can wait on a thread that is itself waiting for a
     * frame -- the panel then stops the frames it is drawn into, which is what a
     * black screen with sound looked like. try_lock: busy keeps the last value. */
    static uint64_t thr = 0, grp = 0;
    if (lvl >= 2) {
        uint64_t v = 0;
        if (guest::live_threads_try(v)) thr = v;
        if (lv2::live_spu_groups_try(v)) grp = v;
    }

    char lines[13][128];   /* level 3 uses eleven (build-id line + ten) */
    int n = 0;
    const int ms = fps > 0.5 ? int(1000.0 / fps + 0.5) : 0;
    /* First line, at every level above 0: which DLL is being tested. The
     * packaged identity is "DLL_COMMIT-DATE" (tools/xbox/package.sh); it is
     * rendered uppercase because the 3x5 rasteriser has A-Z, digits and
     * '-'/'+' only. The hex commit is the identifying part; the date is
     * truncated away cleanly on a narrow frame. Bound: the line must fit
     * the frame minus the 16 px padding, so the panel never widens past
     * the screen. The macro is used directly, not ps3base_build_id():
     * package.sh replaces build_id.h with a one-line stub that defines
     * only the macro, so the accessor declaration is absent there. */
    {
        const int fit = std::max(0, (int(w) - 16) / kAdvance);
        const int room = std::min(int(sizeof lines[0]) - 1, fit);
        std::string bid("BUILD ");
        const char* raw = PS3BASE_BUILD_ID;
        for (const char* p = raw; *p && int(bid.size()) < room; ++p) {
            char c = *p;
            if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
            /* The rasteriser has no glyph for '_' or most punctuation and
             * would fall back to the space glyph, silently eating a commit
             * character. A dash stays readable as "something was here". */
            const bool known = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                               c == '-' || c == '+' || c == '/' || c == '.' ||
                               c == ':' || c == '%' || c == ' ';
            bid.push_back(known ? c : '-');
        }
        std::snprintf(lines[n++], sizeof lines[0], "%s", bid.c_str());
    }
    std::snprintf(lines[n++], sizeof lines[0], "FPS %d %dMS", int(fps + 0.5), ms);

    if (lvl >= 2) {
        double mn = 1e9, mx = 0.0, sum = 0.0;
        for (const Window& x : g_window) {
            mn = std::min(mn, x.ms);
            mx = std::max(mx, x.ms);
            sum += x.ms;
        }
        const double avg = g_window.empty() ? 0.0 : sum / double(g_window.size());
        std::snprintf(lines[n++], sizeof lines[0], "MIN %.0f AVG %.0f MAX %.0f MS",
                      g_window.empty() ? 0.0 : mn, avg, mx);
        std::snprintf(lines[n++], sizeof lines[0], "CPU %.0f%% THR %llu MEM %lluMB",
                      cpu_percent(), (unsigned long long)thr,
                      (unsigned long long)(lv2::mem_used_bytes() >> 20));
    }
    if (lvl >= 3) {
        std::snprintf(lines[n++], sizeof lines[0], "DRAW %llu TOT %llu SINCE L3",
                      (unsigned long long)d.draws, (unsigned long long)t_draws.load());
        std::snprintf(lines[n++], sizeof lines[0], "PIPE %llu/%llu SHAD %llu/%llu %lluKW",
                      (unsigned long long)d.pipes, (unsigned long long)t_pipes.load(),
                      (unsigned long long)d.shaders, (unsigned long long)t_shaders.load(),
                      (unsigned long long)(c_shader_words.exchange(0) >> 10));
        std::snprintf(lines[n++], sizeof lines[0], "TEX %lluN/%lluN %llu/%lluKB BUF %lluN/%lluN %llu/%lluKB",
                      (unsigned long long)d.texn, (unsigned long long)t_texn.load(),
                      (unsigned long long)(d.texb >> 10),
                      (unsigned long long)(t_texb.load() >> 10),
                      (unsigned long long)d.bufn, (unsigned long long)t_bufn.load(),
                      (unsigned long long)(d.bufb >> 10),
                      (unsigned long long)(t_bufb.load() >> 10));
        std::snprintf(lines[n++], sizeof lines[0], "READ %lluF %lluKB TOT %lluF %lluKB",
                      (unsigned long long)d.files, (unsigned long long)(d.fileb >> 10),
                      (unsigned long long)t_files.load(),
                      (unsigned long long)(t_fileb.load() >> 10));
        std::snprintf(lines[n++], sizeof lines[0], "SLOWSC %llu/%llu WORST #%u %lluUS",
                      (unsigned long long)d.slowsc, (unsigned long long)t_slowsc.load(),
                      d.slow_n, (unsigned long long)d.slow_us);
        std::snprintf(lines[n++], sizeof lines[0], "SPUGRP %llu", (unsigned long long)grp);
        const int fit = std::max(16, (int(w) - 16) / kAdvance);   /* 2*8 px padding */
        std::snprintf(lines[n++], sizeof lines[0], "%.*s",
                      std::min(120, fit),
                      g_spike.empty() ? "SPIKE: NONE YET" : g_spike.c_str());
    }

    int maxlen = 0;
    for (int i = 0; i < n; ++i) maxlen = std::max(maxlen, int(std::strlen(lines[i])));
    const int pad = 8;
    const int panel_w = maxlen * kAdvance + 2 * pad;
    const int graph_h = lvl >= 2 ? 56 : 0;
    const int panel_h = n * kLineH + graph_h + 2 * pad;

    darken(bgra, w, h, 0, 0, panel_w, panel_h);
    int y = pad;
    for (int i = 0; i < n; ++i) {
        /* The spike line is the one that must shout. */
        const bool hot = lines[i][0] == 'L' && lines[i][1] == 'V' && lvl >= 3;
        text(bgra, w, h, lines[i], pad, y, hot ? 0xFF : 0xFF, hot ? 0x60 : 0xFF, hot ? 0x60 : 0xFF);
        y += kLineH;
    }
    if (lvl >= 2) graph(bgra, w, h, pad, n * kLineH + pad, panel_w - 2 * pad, graph_h);
}

}  // namespace gpu::overlay
