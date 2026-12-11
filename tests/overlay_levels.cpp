/* ps3base -- the overlay's level scale, checked without a device.
 *
 * runtime/src/gpu/overlay.cpp is the one place the level lives: a single
 * atomic that is seeded once from PS3BASE_FPS_OVERLAY, then owned by
 * set_level()/cycle_level() so the gamepad combination changes it without a
 * restart. Three things could regress there and none of them needs a GPU:
 *
 *   1. the seed table -- unset is off, "0" is off because the levels are now a
 *      scale and "0" cannot mean "on", an empty or non-numeric value is level 1
 *      for compatibility with the old fps_overlay file, and anything above the
 *      top of the scale clamps to 3;
 *   2. the cycle -- 0 -> 1 -> 2 -> 3 -> 0, which is what the button does;
 *   3. the pre-levels API -- fps_enabled/fps_set/fps_toggle, where the level-1
 *      rule and the "toggle from anywhere above 0 is off" rule are easy to
 *      get wrong (a naive toggle from 2 would land on 3).
 *
 * LIMITATION, and why the seed table runs in child processes: the level is
 * seeded ONCE (g_level starts at -1 and is replaced the first time level() is
 * called). set_level() stores a real 0..3, so there is no public way to put it
 * back to -1 and re-seed -- the seed function is not exposed. Calling
 * set_level() before level() therefore proves nothing about the seed. The only
 * place the seed is observable is a process whose first call to level() is the
 * one that seeds, which is exactly what a forked child is. Each probe below
 * forks before the parent has touched the API, installs one environment value
 * in the child, reads level() there, and reports the int back over a pipe.
 * On a host without fork() the table is printed as skipped rather than faked.
 *
 * This links only runtime/src/gpu/overlay.cpp. draw_frame() is in the same
 * translation unit and calls four runtime counters, so the linker needs them
 * even though no test here draws a frame; the four stubs below exist for that
 * and nothing else. They must not be replaced by linking the runtime objects:
 * a second definition of any of them is a duplicate symbol.
 */
#include "gpu/overlay.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

#if !defined(_WIN32)
#include <sys/wait.h>
#include <unistd.h>
#endif

/* ---- link stubs for the rasteriser, never called ------------------------- */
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

int g_failures = 0;
int g_checks = 0;

void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        std::printf("FAIL %s\n", what);
        ++g_failures;
    }
}

void check_level(int got, int want, const char* what) {
    ++g_checks;
    if (got != want) {
        std::printf("FAIL %s: level() == %d, expected %d\n", what, got, want);
        ++g_failures;
    }
}

/* Only the fork path below uses this; on a host without fork() the seed table
 * is skipped, so the function is legitimately unreferenced there. */
[[maybe_unused]] void set_env(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value)
        setenv(name, value, 1);
    else
        unsetenv(name);
#endif
}

#if !defined(_WIN32)
/* level() in a fresh process whose only claim on it is the environment.
 * value == nullptr means the variable is not set at all.
 * -1 means the probe itself failed and is reported as a failure, not as a
 * level: a child that did not report must not be mistaken for level 0. */
int probe_seed(const char* value) {
    int fd[2];
    if (::pipe(fd) != 0) {
        std::printf("FAIL seed probe: pipe() failed\n");
        ++g_failures;
        return -1;
    }
    const pid_t pid = ::fork();
    if (pid < 0) {
        std::printf("FAIL seed probe: fork() failed\n");
        ::close(fd[0]);
        ::close(fd[1]);
        ++g_failures;
        return -1;
    }
    if (pid == 0) {
        ::close(fd[0]);
        set_env("GOWA_ROOT", nullptr);   /* otherwise a stale LocalState file decides the answer */
        set_env("PS3BASE_FPS_OVERLAY", value);
        const int l = gpu::overlay::level();
        const ssize_t n = ::write(fd[1], &l, sizeof l);
        /* _exit, not exit: nothing of the parent's stdio is flushed twice. */
        _exit(n == static_cast<ssize_t>(sizeof l) ? 0 : 1);
    }
    ::close(fd[1]);
    int l = -1;
    const ssize_t n = ::read(fd[0], &l, sizeof l);
    int status = 0;
    ::waitpid(pid, &status, 0);
    ::close(fd[0]);
    if (n != static_cast<ssize_t>(sizeof l)) {
        std::printf("FAIL seed probe: the child reported no level\n");
        ++g_failures;
        return -1;
    }
    return l;
}
#endif

void check_seed(const char* value, int want, const char* what) {
#if !defined(_WIN32)
    check_level(probe_seed(value), want, what);
#else
    (void)value;
    (void)want;
    std::printf("[skip] %s -- needs a fresh process, no fork() on this host\n", what);
#endif
}

}  // namespace

int main() {
    /* ---- (1) the seed table -------------------------------------------
     * Run first, before the parent calls level() or set_level(): after either
     * of those g_level is no longer -1 and a fork would inherit a settled
     * level instead of seeding. */
    check_seed(nullptr, 0, "PS3BASE_FPS_OVERLAY unset -> 0, off");
    check_seed("0", 0, "\"0\" -> 0, an explicit off");
    check_seed("1", 1, "\"1\" -> 1, the counter");
    check_seed("2", 2, "\"2\" -> 2, the medium level");
    check_seed("3", 3, "\"3\" -> 3, everything");
    check_seed("", 1, "empty -> 1, a file that exists and carries nothing");
    check_seed("abc", 1, "non-numeric -> 1, the compatibility rule");
    check_seed("9", 3, "\"9\" clamps to the top of the scale");
    check_seed("-1", 1, "a negative -> 1, the v < 0 branch of the seed");

    /* ---- (2) the cycle: 0 -> 1 -> 2 -> 3 -> 0 -------------------------- */
    gpu::overlay::set_level(0);
    check_level(gpu::overlay::level(), 0, "set_level(0) is off");
    gpu::overlay::cycle_level();
    check_level(gpu::overlay::level(), 1, "cycle 0 -> 1");
    gpu::overlay::cycle_level();
    check_level(gpu::overlay::level(), 2, "cycle 1 -> 2");
    gpu::overlay::cycle_level();
    check_level(gpu::overlay::level(), 3, "cycle 2 -> 3");
    gpu::overlay::cycle_level();
    check_level(gpu::overlay::level(), 0, "cycle 3 -> 0, the scale wraps");
    gpu::overlay::cycle_level();
    check_level(gpu::overlay::level(), 1, "and 0 -> 1 again after the wrap");

    /* ---- (3) the pre-levels API ---------------------------------------
     * fps_set(true) is level 1, not "on at whatever the scale was". A toggle
     * from 2 is off, not 3: the button means on/off above level 1. */
    gpu::overlay::fps_set(true);
    check_level(gpu::overlay::level(), 1, "fps_set(true) -> level 1");
    check(gpu::overlay::fps_enabled(), "fps_enabled() after fps_set(true)");

    gpu::overlay::fps_set(false);
    check_level(gpu::overlay::level(), 0, "fps_set(false) -> level 0");
    check(!gpu::overlay::fps_enabled(), "not fps_enabled() after fps_set(false)");

    gpu::overlay::set_level(2);
    check(gpu::overlay::fps_enabled(), "level 2 counts as enabled for the old callers");
    gpu::overlay::fps_toggle();
    check_level(gpu::overlay::level(), 0, "fps_toggle from 2 -> 0, not 3");
    check(!gpu::overlay::fps_enabled(), "not fps_enabled() after toggling off from 2");

    gpu::overlay::fps_toggle();
    check_level(gpu::overlay::level(), 1, "fps_toggle from 0 -> 1, the counter");
    check(gpu::overlay::fps_enabled(), "fps_enabled() after toggling on from 0");

    gpu::overlay::set_level(3);
    check(gpu::overlay::enabled(), "level 3 is enabled()");
    gpu::overlay::set_level(0);
    check(!gpu::overlay::enabled(), "level 0 is not enabled()");

    /* ---- (4) clamping -------------------------------------------------- */
    gpu::overlay::set_level(-5);
    check_level(gpu::overlay::level(), 0, "set_level(-5) clamps to 0");
    gpu::overlay::set_level(99);
    check_level(gpu::overlay::level(), 3, "set_level(99) clamps to 3");
    gpu::overlay::set_level(1);
    check_level(gpu::overlay::level(), 1, "set_level(1) is untouched");

    std::printf("overlay_levels: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}

/* ---- CMakeLists.txt, and where it goes ---------------------------------
 *
 * Place this block immediately AFTER the `guest_range` block and BEFORE the
 * `spu_segments` block (CMakeLists.txt around line 1736, in the group of
 * device-free unit tests that call the real function). It links only the
 * overlay translation unit: no renderer, no guest memory, no title.
 *
 * add_executable(overlay_levels tests/overlay_levels.cpp runtime/src/gpu/overlay.cpp)
 * target_compile_options(overlay_levels PRIVATE ${PS3BASE_ARCH_FLAGS})
 * target_include_directories(overlay_levels PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/runtime/src")
 * add_test(NAME overlay_levels COMMAND overlay_levels)
 *
 * If PS3BASE_ARCH_FLAGS is ever unavailable at that point, drop that line: the
 * test is integer-only and does not need the arch flags, only consistency with
 * its neighbours.
 */
