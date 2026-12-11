/* The FPS overlay switch lives in its own translation unit on purpose.
 *
 * It was first written inside wgpu_backend.cpp, which is compiled only when
 * PS3BASE_HAVE_WGPU is set. The moment a caller outside that guard exists (the
 * gamepad combo handler, or a host tool), a build without the wgpu drop fails
 * to link on three symbols that have nothing to do with the renderer. Here the
 * switch is always compiled and always answers.
 */
#include "overlay.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace lv2 { uint64_t rsx_flip_count(); }

namespace gpu::overlay {
namespace {

/* -1 unseeded, 0 off, 1 on. Seeded once from the environment, then owned by
 * fps_toggle()/fps_set() so the counter can change without a restart. */
std::atomic<int> g_fps{-1};

}  // namespace

bool fps_enabled() {
    int s = g_fps.load(std::memory_order_relaxed);
    if (s < 0) {
        s = std::getenv("PS3BASE_FPS_OVERLAY") ? 1 : 0;
        g_fps.store(s, std::memory_order_relaxed);
    }
    return s != 0;
}

void fps_toggle() {
    const bool on = fps_enabled();
    g_fps.store(on ? 0 : 1, std::memory_order_relaxed);
}

void fps_set(bool on) { g_fps.store(on ? 1 : 0, std::memory_order_relaxed); }

/* ---- FPS counter drawn into the frame the shell presents -------------------
 *
 * The overlay used to be drawn in present_frame() into the wgpu surface. A
 * console has no surface (uwp_entry deliberately ignores the panel), so on the
 * console that code is unreachable and the counter never appeared. The frame
 * the shell actually displays is the one ps3base_uwp_read_frame() copies out;
 * drawing here costs nothing on the GPU and works in every configuration.
 *
 * The rate comes from the guest's own flip counter, not from how often the host
 * polls, so the number is the game's frame rate. */
namespace {

constexpr int kScale = 4;   /* 3x5 glyph at 4x = 12x20 px on a 1280x720 frame */

/* 3x5 glyphs, one byte per row, bit 2 = leftmost column. Only the characters
 * the line can contain: FPS, digits, space, M, dash. */
struct Glyph { char c; unsigned char row[5]; };
const Glyph kGlyphs[] = {
    {'0', {0x7, 0x5, 0x5, 0x5, 0x7}}, {'1', {0x2, 0x6, 0x2, 0x2, 0x7}},
    {'2', {0x7, 0x1, 0x7, 0x4, 0x7}}, {'3', {0x7, 0x1, 0x7, 0x1, 0x7}},
    {'4', {0x5, 0x5, 0x7, 0x1, 0x1}}, {'5', {0x7, 0x4, 0x7, 0x1, 0x7}},
    {'6', {0x7, 0x4, 0x7, 0x5, 0x7}}, {'7', {0x7, 0x1, 0x1, 0x1, 0x1}},
    {'8', {0x7, 0x5, 0x7, 0x5, 0x7}}, {'9', {0x7, 0x5, 0x7, 0x1, 0x7}},
    {'F', {0x7, 0x4, 0x6, 0x4, 0x4}}, {'P', {0x7, 0x5, 0x7, 0x4, 0x4}},
    {'S', {0x7, 0x4, 0x7, 0x1, 0x7}}, {'M', {0x5, 0x7, 0x7, 0x5, 0x5}},
    {'-', {0x0, 0x0, 0x7, 0x0, 0x0}}, {' ', {0x0, 0x0, 0x0, 0x0, 0x0}},
};

const Glyph* glyph_for(char c) {
    for (const Glyph& g : kGlyphs)
        if (g.c == c) return &g;
    return &kGlyphs[sizeof kGlyphs / sizeof kGlyphs[0] - 1];   /* space */
}

void blit_glyph(uint8_t* px, unsigned w, unsigned h, const Glyph* g, unsigned x, unsigned y) {
    for (int row = 0; row < 5; ++row) {
        const unsigned char bits = g->row[row];
        for (int col = 0; col < 3; ++col) {
            if (!(bits & (1u << (2 - col)))) continue;
            for (int dy = 0; dy < kScale; ++dy) {
                for (int dx = 0; dx < kScale; ++dx) {
                    const unsigned px_x = x + col * kScale + dx, px_y = y + row * kScale + dy;
                    if (px_x >= w || px_y >= h) continue;
                    uint8_t* o = px + (size_t(px_y) * w + px_x) * 4;   /* BGRA */
                    o[0] = o[1] = o[2] = 0xFF;
                    o[3] = 0xFF;
                }
            }
        }
    }
}

void fill_rect(uint8_t* px, unsigned w, unsigned h, unsigned x, unsigned y, unsigned rw, unsigned rh) {
    for (unsigned yy = y; yy < y + rh && yy < h; ++yy)
        for (unsigned xx = x; xx < x + rw && xx < w; ++xx) {
            uint8_t* o = px + (size_t(yy) * w + xx) * 4;
            o[0] = 0x00; o[1] = 0x00; o[2] = 0x00; o[3] = 0xB0;
        }
}

}  // namespace

void draw_frame(uint8_t* bgra, unsigned w, unsigned h) {
    if (!fps_enabled() || !bgra || w < 200 || h < 60) return;

    static uint64_t last_flips = 0;
    static std::chrono::steady_clock::time_point last_t{};
    static double fps = 0.0;

    const uint64_t flips = lv2::rsx_flip_count();
    const auto now = std::chrono::steady_clock::now();
    if (last_t.time_since_epoch().count() == 0) {
        last_t = now;
        last_flips = flips;
    } else {
        const double dt = std::chrono::duration<double>(now - last_t).count();
        if (dt >= 0.5) {
            fps = double(flips - last_flips) / dt;
            last_flips = flips;
            last_t = now;
        }
    }

    char line[32];
    const int ms = fps > 0.5 ? int(1000.0 / fps + 0.5) : 0;
    std::snprintf(line, sizeof line, "FPS %d %dMS", int(fps + 0.5), ms);

    const unsigned padding = 4;
    const unsigned text_w = unsigned(std::strlen(line)) * 4u * kScale;   /* 3 cols + 1 gap */
    const unsigned text_h = 5u * kScale;
    fill_rect(bgra, w, h, padding / 2, padding / 2, text_w + padding, text_h + padding);

    unsigned x = padding;
    for (const char* c = line; *c; ++c) {
        blit_glyph(bgra, w, h, glyph_for(*c), x, padding / 2 + padding / 2);
        x += 4u * kScale;
    }
}


}  // namespace gpu::overlay
