/* ps3base -- what draw_frame() is allowed to touch, checked without a device.
 *
 * overlay.cpp rasterises the panel straight into the BGRA copy the host
 * presents (overlay.cpp:9-13), so a defect here does not raise an error: it
 * either paints over a frame that should have been untouched, or it writes past
 * the caller's buffer. Both are silent, which is why each is pinned by compare
 * rather than by eye:
 *
 *   1. level 0 must not write a single byte -- the whole 320x180 buffer is
 *      compared after the call;
 *   2. level 1 (build-id line + FPS line) writes inside the top-left panel
 *      only, and the darkening keeps
 *      the alpha channel (overlay.cpp:304-307 writes o[0..2] and nothing else);
 *   3. level 3 on a 240x80 frame -- smaller than the panel -- writes nothing
 *      past w*h*4, checked with 64 canary bytes behind the frame;
 *   4. w=239 or h=79 is below the 240x80 floor (overlay.cpp:429) and draws
 *      nothing at all;
 *   5. a nullptr frame returns without changing the level, at every level in
 *      the scale.
 *
 * This links only runtime/src/gpu/overlay.cpp. draw_frame() references six
 * runtime counters; they are stubbed here and nowhere else, so the test stays
 * device-free and a second definition can never appear at link time.
 *
 * The flip stub returns a constant 0 ON PURPOSE. The level-1 panel is sized by
 * the text it holds (overlay.cpp:547-552), and the FPS line is "FPS 0 0MS" only
 * while the rate is 0; an incrementing stub would grow that line after the
 * first second and make the panel bound below non-deterministic. The bound is
 * the real layout, computed from the constants in overlay.cpp:257-259 and the
 * same 8 px padding the renderer uses.
 */
#include "gpu/overlay.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

/* ---- link stubs for the counters draw_frame() reads ---------------------- */
namespace lv2 {
uint64_t rsx_flip_count() { return 0; }
uint64_t mem_used_bytes() { return 0; }
uint64_t live_spu_groups() { return 0; }
bool live_spu_groups_try(uint64_t& out) { out = 0; return true; }
}  // namespace lv2
namespace guest {
uint64_t live_threads() { return 0; }
bool live_threads_try(uint64_t& out) { out = 0; return true; }
}  // namespace guest

namespace {

using gpu::overlay::draw_frame;
using gpu::overlay::level;
using gpu::overlay::set_level;

/* Rasteriser constants, copied from overlay.cpp:257-259 and 549. If the
 * renderer changes them, the level-1 panel assertion below has to change with
 * it -- that is the point: the test pins the layout rather than assuming it. */
constexpr int kAdvance = 4 * 4;   /* 3 glyph columns + a blank, at 4x */
constexpr int kLineH = 6 * 4;
constexpr int kPad = 8;

/* Level 1 prints the build-id line then the FPS line, so the panel is the
 * wider of the two by two lines plus the padding. With no PS3BASE_BUILD_ID
 * defined the macro is "unversioned", rendered "BUILD UNVERSIONED" (17
 * glyphs) -- wider than "FPS 0 0MS" (9). If the test target ever defines a
 * different identity, this bound must follow it: the panel is sized by the
 * text it holds (overlay.cpp draw_frame). */
constexpr int kLevel1BuildLine = sizeof("BUILD UNVERSIONED") - 1;
constexpr int kLevel1FpsLine = sizeof("FPS 0 0MS") - 1;
constexpr int kLevel1PanelW =
    (kLevel1BuildLine > kLevel1FpsLine ? kLevel1BuildLine : kLevel1FpsLine) *
        kAdvance +
    2 * kPad;
constexpr int kLevel1PanelH = 2 * kLineH + 2 * kPad;

int g_checks = 0;
int g_failures = 0;

void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        std::printf("FAIL %s\n", what);
        ++g_failures;
    }
}

void check_level(int want, const char* what) {
    ++g_checks;
    const int got = level();
    if (got != want) {
        std::printf("FAIL %s: level() == %d, expected %d\n", what, got, want);
        ++g_failures;
    }
}

/* A frame of the given size, in BGRA, filled with a pattern that differs in
 * every byte position, so a write anywhere is visible in a memcmp. */
std::vector<uint8_t> patterned(unsigned w, unsigned h) {
    std::vector<uint8_t> px(size_t(w) * h * 4);
    for (size_t i = 0; i < px.size(); ++i) px[i] = uint8_t((i * 37 + 11) & 0xFF);
    return px;
}

struct Bbox {
    bool any = false;
    unsigned x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

/* Bounding box of every pixel whose four bytes differ. */
Bbox changed_bbox(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b,
                  unsigned w, unsigned h) {
    Bbox box;
    for (unsigned y = 0; y < h; ++y) {
        for (unsigned x = 0; x < w; ++x) {
            const size_t o = (size_t(y) * w + x) * 4;
            if (std::memcmp(&a[o], &b[o], 4) == 0) continue;
            if (!box.any) {
                box = {true, x, y, x, y};
            } else {
                if (x < box.x0) box.x0 = x;
                if (y < box.y0) box.y0 = y;
                if (x > box.x1) box.x1 = x;
                if (y > box.y1) box.y1 = y;
            }
        }
    }
    return box;
}

}  // namespace

int main() {
    /* Settle the level before anything else: level() seeds from the environment
     * once, and the environment of a ctest run is not part of this contract. */
    set_level(0);

    /* ---- (1) level 0 writes not one byte ------------------------------- */
    {
        const unsigned w = 320, h = 180;
        std::vector<uint8_t> frame = patterned(w, h);
        const std::vector<uint8_t> before = frame;

        draw_frame(frame.data(), w, h);

        check(std::memcmp(frame.data(), before.data(), frame.size()) == 0,
              "level 0: the whole 320x180 frame is byte-identical after draw_frame");
        /* Also the counter side: nothing is collected at 0, so the level did
         * not move either. */
        check_level(0, "level 0 stays 0 after drawing");
    }

    /* ---- (2) level 1 only touches the top-left panel ------------------- */
    {
        const unsigned w = 320, h = 180;
        /* Solid BGRA with alpha 0x33: not opaque, so a glyph's 0xFF is
         * distinguishable from the background that must keep its alpha. */
        const uint8_t bg[4] = {0x10, 0x20, 0x30, 0x33};
        std::vector<uint8_t> frame(size_t(w) * h * 4);
        for (size_t i = 0; i < frame.size(); i += 4) std::memcpy(&frame[i], bg, 4);
        const std::vector<uint8_t> before = frame;

        set_level(1);
        draw_frame(frame.data(), w, h);

        /* Outside the panel: every byte, alpha included, is identical. */
        bool outside_ok = true;
        for (unsigned y = 0; y < h && outside_ok; ++y) {
            for (unsigned x = 0; x < w; ++x) {
                if (x < unsigned(kLevel1PanelW) && y < unsigned(kLevel1PanelH)) continue;
                const size_t o = (size_t(y) * w + x) * 4;
                if (std::memcmp(&frame[o], &before[o], 4) != 0) {
                    std::printf("FAIL level 1: byte changed outside the panel at %ux%u\n", x, y);
                    outside_ok = false;
                    break;
                }
            }
        }
        check(outside_ok, "level 1: every byte outside the top-left panel is unchanged");

        /* Inside: nothing but the panel's darkening (RGB only) and the glyphs
         * (RGB + alpha 0xFF). */
        bool alpha_ok = true;
        bool background_kept_alpha = false;
        bool glyph_seen = false;
        for (int y = 0; y < kLevel1PanelH; ++y) {
            for (int x = 0; x < kLevel1PanelW; ++x) {
                const size_t o = (size_t(y) * w + unsigned(x)) * 4;
                const bool rgb_changed = std::memcmp(&frame[o], &before[o], 3) != 0;
                const uint8_t a = frame[o + 3];
                if (a == 0xFF) {
                    glyph_seen = true;
                    continue;
                }
                if (a != bg[3]) {
                    std::printf("FAIL level 1: alpha forced to 0x%02X at %dx%d\n", a, x, y);
                    alpha_ok = false;
                    continue;
                }
                if (rgb_changed) background_kept_alpha = true;
            }
        }
        check(alpha_ok, "level 1: the panel only leaves the frame alpha or sets a glyph to 0xFF");
        check(background_kept_alpha,
              "level 1: the darkened background changes RGB and keeps its alpha");
        check(glyph_seen, "level 1: the panel actually contains text");

        /* And the changed rectangle is contained in the panel, computed from
         * the rasteriser's own metrics rather than from a guess. */
        const Bbox box = changed_bbox(before, frame, w, h);
        check(box.any, "level 1: something was drawn");
        check(box.any && box.x1 < unsigned(kLevel1PanelW) &&
                  box.y1 < unsigned(kLevel1PanelH),
              "level 1: every changed pixel is inside the computed panel rect");

        check_level(1, "level 1 stays 1 after drawing");
    }

    /* ---- (3) level 3 never writes past w*h*4 --------------------------- */
    {
        const unsigned w = 240, h = 80;
        const size_t frame_bytes = size_t(w) * h * 4;
        constexpr size_t kCanary = 64;
        std::vector<uint8_t> buf(frame_bytes + kCanary, 0x5A);
        std::memset(&buf[frame_bytes], 0xA5, kCanary);
        const std::vector<uint8_t> before(buf.begin(), buf.begin() + frame_bytes);

        set_level(3);
        draw_frame(buf.data(), w, h);

        bool canary_ok = true;
        for (size_t i = 0; i < kCanary; ++i) {
            if (buf[frame_bytes + i] != 0xA5) {
                std::printf("FAIL level 3: canary byte %zu overwritten (0x%02X)\n", i,
                            buf[frame_bytes + i]);
                canary_ok = false;
                break;
            }
        }
        check(canary_ok, "level 3: 64 bytes after 240x80*4 are untouched");

        /* Not vacuous: the panel with ten lines is taller than the frame, so
         * the clamping paths are the ones exercised here. */
        const Bbox box = changed_bbox(before, std::vector<uint8_t>(buf.begin(), buf.begin() + frame_bytes), w, h);
        check(box.any, "level 3: the clamped panel still drew inside the 240x80 frame");
    }

    /* ---- (4) below 240x80 nothing is drawn ----------------------------- */
    {
        set_level(3);   /* the most drawing the overlay can do */

        const unsigned w1 = 239, h1 = 180;
        std::vector<uint8_t> narrow = patterned(w1, h1);
        const std::vector<uint8_t> narrow_before = narrow;
        draw_frame(narrow.data(), w1, h1);
        check(std::memcmp(narrow.data(), narrow_before.data(), narrow.size()) == 0,
              "w=239: draw_frame writes nothing");

        const unsigned w2 = 240, h2 = 79;
        std::vector<uint8_t> shortf = patterned(w2, h2);
        const std::vector<uint8_t> short_before = shortf;
        draw_frame(shortf.data(), w2, h2);
        check(std::memcmp(shortf.data(), short_before.data(), shortf.size()) == 0,
              "h=79: draw_frame writes nothing");

        /* The floor is inclusive: 240x80 is drawn, so the size check above is
         * a threshold and not an accident of these two values. */
        std::vector<uint8_t> exact = patterned(240, 80);
        const std::vector<uint8_t> exact_before = exact;
        draw_frame(exact.data(), 240, 80);
        check(std::memcmp(exact.data(), exact_before.data(), exact.size()) != 0,
              "240x80: the frame at the floor is drawn into");
    }

    /* ---- (5) a nullptr frame changes nothing --------------------------- */
    {
        for (int lvl = 0; lvl <= 3; ++lvl) {
            set_level(lvl);
            draw_frame(nullptr, 320, 180);
            char what[96];
            std::snprintf(what, sizeof what,
                          "nullptr frame: level %d is unchanged after the call", lvl);
            check_level(lvl, what);
        }
    }

    std::printf("fps_overlay: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}

/* ---- CMakeLists.txt, and where it goes --------------------------------
 *
 * Place this block IMMEDIATELY AFTER the `overlay_levels` block -- the
 * add_test(NAME overlay_levels ...) line around CMakeLists.txt:1745 -- and
 * before the `spu_segments` block. Same group as its neighbour: device-free
 * unit tests on a runtime translation unit, linked directly rather than
 * through the runtime library.
 *
 * It links only runtime/src/gpu/overlay.cpp; the six counters draw_frame()
 * references are stubbed inside the test, so nothing else is pulled in. The
 * include directory is runtime/src because the header is
 * runtime/src/gpu/overlay.h (overlay_levels uses the same one). The arch flags
 * are there for consistency with the neighbours; the test is integer-only.
 *
 * add_executable(fps_overlay tests/fps_overlay.cpp runtime/src/gpu/overlay.cpp)
 * target_compile_options(fps_overlay PRIVATE ${PS3BASE_ARCH_FLAGS})
 * target_include_directories(fps_overlay PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/runtime/src")
 * add_test(NAME fps_overlay COMMAND fps_overlay)
 */
