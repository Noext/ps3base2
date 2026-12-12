#include "runtime/guest_argv.h"
#include "runtime/stack_budget.h"
#include "runtime/bench_events.h"
#include "runtime/build_id.h"
#include "runtime/placement.h"
#include "runtime/pgwrite.h"
#include "runtime/cbwatch.h"
#include "runtime/codewatch.h"
#include "runtime/host.h"
#include "runtime/image.h"
#include "runtime/kernel.h"
#include "runtime/loader.h"
#include "runtime/log.h"
#include "spu/aot.h"
#include "spu/thread.h"
#include "runtime/stacks.h"
#include "runtime/sysutil_events.h"
#include "hle/common.h"
#include "runtime/trace.h"
#include "runtime/critpath.h"
#include "runtime/hooks.h"
#include "runtime/memory.h"
#include "gpu/presenter.h"
#if defined(PS3BASE_HAVE_WGPU)
#include "gpu/wgpu_backend.h"
#include "gpu/draw_capture.h"
#endif
#include "runtime/thread.h"
#include "runtime/game_profile.h"

#include "runtime/vfs.h"
#include "runtime/settings.h"
#include "runtime/session.h"
#ifdef GOWA_HAVE_LAUNCHER
#include "runtime/launcher.h"
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#else
#include <dirent.h>
#include <unistd.h>
#endif

namespace spu {
void status_dump();
void stack_dump();
void lowfps_tick(uint64_t flips);
}

namespace lv2 {
void rsx_status();
uint64_t rsx_flip_count();
}

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include <map>
#include <algorithm>
#include <filesystem>
#include <fstream>

namespace {

uint32_t push_strings(uint32_t& sp, const char* const* list, int count) {
    return guestargv::push_strings(sp, list, count);
}

}

namespace crash {
void install();
void arm_watch();
void rearm_watch();
}


namespace {

struct CensusRow {
    double user, kernel;
    std::string name;
    unsigned long tid;
};

void census_log(std::vector<CensusRow>& rows, double total, int period) {
    std::sort(rows.begin(), rows.end(), [](const CensusRow& a, const CensusRow& b) { return a.user + a.kernel > b.user + b.kernel; });
    std::string line;
    char b[160];
    for (const CensusRow& r : rows) {
        std::snprintf(b, sizeof b, " [%s#%lu %.0f%%u %.0f%%k]", r.name.empty() ? "?" : r.name.c_str(), r.tid, r.user, r.kernel);
        line += b;
    }
    LOG_INFO("census", "process cpu %.0f%% of one core over %ds:%s", total, period, line.c_str());
}

#ifdef _WIN32
void thread_census(int period) {
    static std::map<DWORD, std::pair<uint64_t, uint64_t>> prev;
    static auto prev_wall = std::chrono::steady_clock::now();
    auto now = std::chrono::steady_clock::now();
    double wall = std::chrono::duration<double>(now - prev_wall).count();
    prev_wall = now;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    THREADENTRY32 te{sizeof te};
    DWORD pid = GetCurrentProcessId();
    using Row = CensusRow;
    std::vector<Row> rows;
    std::map<DWORD, std::pair<uint64_t, uint64_t>> cur;
    double total = 0;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid) continue;
        HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, te.th32ThreadID);
        if (!h) continue;
        FILETIME c, e, k, u;
        if (GetThreadTimes(h, &c, &e, &k, &u)) {
            uint64_t ku = (uint64_t(k.dwHighDateTime) << 32) | k.dwLowDateTime, uu = (uint64_t(u.dwHighDateTime) << 32) | u.dwLowDateTime;
            cur[te.th32ThreadID] = {uu, ku};
            auto it = prev.find(te.th32ThreadID);
            if (it != prev.end() && wall > 0) {
                Row r;
                r.user = (uu - it->second.first) / 1e7 / wall * 100.0;
                r.kernel = (ku - it->second.second) / 1e7 / wall * 100.0;
                r.tid = te.th32ThreadID;
                PWSTR desc = nullptr;
                if (SUCCEEDED(GetThreadDescription(h, &desc)) && desc) {
                    char b[128] = {};
                    WideCharToMultiByte(CP_UTF8, 0, desc, -1, b, sizeof b - 1, nullptr, nullptr);
                    r.name = b;
                    LocalFree(desc);
                }
                total += r.user + r.kernel;
                if (r.user + r.kernel >= 1.0) rows.push_back(r);
            }
        }
        CloseHandle(h);
    }
    CloseHandle(snap);
    prev.swap(cur);
    census_log(rows, total, period);
}
#else
void thread_census(int period) {
    static std::map<unsigned long, std::pair<uint64_t, uint64_t>> prev;
    static auto prev_wall = std::chrono::steady_clock::now();
    static const double hz = static_cast<double>(sysconf(_SC_CLK_TCK));
    auto now = std::chrono::steady_clock::now();
    double wall = std::chrono::duration<double>(now - prev_wall).count();
    prev_wall = now;
    std::vector<CensusRow> rows;
    std::map<unsigned long, std::pair<uint64_t, uint64_t>> cur;
    double total = 0;
    DIR* d = opendir("/proc/self/task");
    if (!d) return;
    while (dirent* e = readdir(d)) {
        if (e->d_name[0] == '.') continue;
        unsigned long tid = std::strtoul(e->d_name, nullptr, 10);
        std::string base = std::string("/proc/self/task/") + e->d_name;
        std::ifstream sf(base + "/stat");
        std::string st;
        std::getline(sf, st);
        size_t rp = st.rfind(')');
        if (rp == std::string::npos) continue;
        unsigned long long uu = 0, ku = 0;
        if (std::sscanf(st.c_str() + rp + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu", &uu, &ku) != 2) continue;
        cur[tid] = {uu, ku};
        auto it = prev.find(tid);
        if (it == prev.end() || wall <= 0) continue;
        CensusRow r;
        r.user = (uu - it->second.first) / hz / wall * 100.0;
        r.kernel = (ku - it->second.second) / hz / wall * 100.0;
        r.tid = tid;
        std::ifstream cf(base + "/comm");
        std::getline(cf, r.name);
        total += r.user + r.kernel;
        if (r.user + r.kernel >= 1.0) rows.push_back(r);
    }
    closedir(d);
    prev.swap(cur);
    census_log(rows, total, period);
}
#endif

}


/* The layout fingerprint, compared against what is loaded.
 *
 * recomp/ppu/codegen.py writes layout.txt next to the generated code: one line
 * per image, name text_lo text_hi. If a module is lifted at one base and loaded
 * at another, every indirect call into it lands on an address the table does not
 * describe, and the runtime reports an unknown indirect target -- pointing at a
 * perfectly healthy module and sending the diagnosis the wrong way. This turns
 * that into one sentence naming both bases. */
static void check_layout_fingerprint() {
    const char* dir = std::getenv("PS3BASE_GENERATED_DIR");
    if (!dir || !*dir) return;
    std::string path = std::string(dir) + "/layout.txt";
    std::FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return;
    char name[128];
    unsigned lo = 0, hi = 0;
    int bad = 0;
    while (std::fscanf(f, "%127s %x %x", name, &lo, &hi) == 3) {
        const int idx = loader::find_image(name);
        if (idx < 0) {
            LOG_ERROR("layout", "%s is in the lift fingerprint but not in this build", name);
            ++bad;
            continue;
        }
        const image::ImageEntry& im = image::images[idx];
        if (im.text_lo != lo || im.text_hi != hi) {
            LOG_ERROR("layout", "%s was LIFTED at 0x%08x-0x%08x but is LOADED at 0x%08x-0x%08x; refusing to start",
                      name, lo, hi, im.text_lo, im.text_hi);
            ++bad;
        }
    }
    std::fclose(f);
    if (bad) {
        LOG_ERROR("layout", "%d image(s) misplaced between lift and load; re-run tools/setup.py", bad);
        std::exit(2);
    }
}

int main(int argc, char** argv) {
    /* Before settings and the launcher: whichever branch this run takes, the log
     * says which binary took it. */
    ps3base_log_build_id();
#if defined(PS3BASE_HAVE_WGPU)
    /* perf-draws: replay a real captured draw stream through the WebGPU backend
     * instead of booting a title. The bench drives this; a normal run never sets
     * the variable, so nothing changes for a player. */
    if (const char* cap = std::getenv("PS3BASE_DRAW_REPLAY")) {
#ifdef _WIN32
        _putenv_s("PS3BASE_WGPU", "1");
#else
        setenv("PS3BASE_WGPU", "1", 1);
#endif
        return gpu::wgpu::replay_capture(cap);
    }
#endif
    settings::load();
#ifdef GOWA_HAVE_LAUNCHER
    if (launcher::wanted(argc, argv) && launcher::run() == launcher::Result::Quit) return 0;
#endif
    settings::apply_env();
    /* Opt-in bench event stream (PS3BASE_BENCH_EVENTS): generic boot landmarks
     * and successful presentations, no title or licence data. Unset means no
     * file is opened and the only cost is the in-process present counter. */
    bench_events::init();
    bench_events::stage("boot");
    session::begin();
    crash::install();
    check_layout_fingerprint();
    trace::init();
    bench_events::stage("trace");
    cw::current_context = [] {
        cw::Context c{0, 0, nullptr};
        guest::Thread* t = guest::current();
        if (t) {
            c.lr = static_cast<uint32_t>(t->ctx.lr);
            c.cia = static_cast<uint32_t>(t->ctx.cia);
            c.thread = t->name.c_str();
        }
        return c;
    };
    {
        std::vector<uint32_t> entries;
        entries.reserve(image::function_count);
        for (uint32_t i = 0; i < image::function_count; i++) entries.push_back(image::functions[i].addr);
        cw::set_known_entries(entries.data(), static_cast<uint32_t>(entries.size()));
    }
    cw::init();
    critpath::init();
    hooks::init();
    bench_events::stage("hooks");
    host::init_timers();
    gpu::init();
    bench_events::stage(gpu::enabled() ? "gpu" : "gpu_headless");
    if (const char* root = std::getenv("GOWA_ROOT")) loader::g_root = root;
    if (const char* lvl = std::getenv("GOWA_LOG")) {
        if (!std::strcmp(lvl, "trace")) logging::set_level(logging::Level::Trace);
        else if (!std::strcmp(lvl, "debug")) logging::set_level(logging::Level::Debug);
    }
    LOG_INFO("main", "ps3base: %u images, %u functions, %u imports, %u exports, root %s", image::image_count, image::function_count, image::import_count, image::export_count, loader::g_root.c_str());
#if defined(PS3BASE_HAVE_WGPU)
    /* PS3BASE_WGPU=1: bring the WebGPU device up beside Vulkan, before any
     * guest code runs. Provenance: the backend comes from explore/rR2 of this
     * repository, where it was measured on the web build; this call is what
     * turns it from a translation unit into something the Windows binary
     * actually exercises, on the D3D12 path the console requires. Inert, and
     * silent, unless the variable is set. */
    if (gpu::wgpu::enabled()) {
        const bool ok = gpu::wgpu::init(1280, 720);
        if (ok) LOG_INFO("wgpu", "device ready beside the Vulkan renderer");
        else LOG_WARN("wgpu", "device init failed; Vulkan-only run");
    }
#endif
    /* Print the landmarks at boot, once, with their resolved addresses. A
     * landmark exists to make a later report readable, and a mapping that is
     * only visible when something goes wrong cannot be checked before it does.
     * The addresses are resolved at LIFT time from (image, offset) seeds, so
     * this line also proves the seed named the right byte of the right module. */
    if (&image::landmark_count && image::landmark_count) {
        for (uint32_t i = 0; i < image::landmark_count; i++) {
            const image::LandmarkEntry& l = image::landmarks[i];
            LOG_INFO("main", "landmark '%s' at 0x%08x = %s", l.label, l.addr,
                     lv2::describe_address(l.addr).c_str());
        }
    }
    if (!vm::init()) return 1;
    bench_events::stage("vm");
    /* PS3BASE_GUARD=lo-hi[,...]: arm the non-fatal diagnostic page guard, which
     * reports every guest load and store on a page and cannot kill the run. This
     * is the read watch: GOWA_TRAP can only watch addresses named before the run
     * starts, and it does not distinguish a read from a write unless told. */
    vm::guard_init_from_env();
    /* The title image is whatever the profile names; a build with no profile
     * uses the first image in the manifest, which for a generated tree is the
     * game itself. The runtime never spells a game name. */
    /* A profile is selected by name before anything else looks at one. The
     * name comes from PS3BASE_PROFILE, or from the first image in the manifest
     * when the build ships exactly one. A build with no profiles compiled in,
     * or a name nothing registered, falls back to the empty profile and the
     * generic runtime, which is a supported configuration rather than an
     * error: that is how a foreign disc is measured. */
    {
        const char* want_profile = std::getenv("PS3BASE_PROFILE");
        const game::Profile* chosen = want_profile ? game::find(want_profile) : nullptr;
        /* No count-based auto-selection: "this build has exactly one profile"
         * is a fact about the BUILD, not about the disc in the drive, and it
         * used to pick a profile whose image was absent and return 1 before
         * liblv2. With no profile named, the boot takes image 0 of the
         * manifest -- the lifted title -- which is what a generic boot wants. */
        game::set_profile(chosen);
        const char* active = game::current().name();
        LOG_INFO("main", "game profile: '%s'%s", active[0] ? active : "(none)",
                 chosen ? "" : " -- generic runtime only");
    }
    const game::Profile& profile = game::current();
    const char* want = profile.name()[0] ? profile.name() : nullptr;
    int game = want ? loader::find_image(want) : 0;
    int lv2 = loader::find_image("liblv2");
    if (game < 0 || lv2 < 0 || !loader::load_image(game) || !loader::load_image(lv2)) return 1;
    /* libsysmodule is the module whose service loads every other PRX at run
     * time (`cellSysmoduleLoadModule` -> sys_prx_load_module). Nothing used to
     * load it before the guest asked, so the chain could never start: the
     * guest's first LoadModule had no image to call into and waited for an
     * async completion that no worker would ever signal. */
    if (int sysmodule = loader::find_image("libsysmodule"); sysmodule >= 0) {
        if (!loader::load_image(sysmodule)) LOG_WARN("main", "libsysmodule could not be loaded");
    }
    bench_events::stage("images");
    const loader::ProcessInfo& pi = loader::g_process;
    LOG_INFO("main", "sdk 0x%x prio %d stack 0x%x malloc page 0x%x tls 0x%x/0x%x/0x%x", pi.sdk_version, pi.primary_prio, pi.primary_stacksize, pi.malloc_pagesize, pi.tls_vaddr, pi.tls_filesz, pi.tls_memsz);
    uint32_t stack_size = pi.primary_stacksize;
    switch (stack_size) {
    case 0x10: stack_size = 32 * 1024; break;
    case 0x20: stack_size = 64 * 1024; break;
    case 0x30: stack_size = 96 * 1024; break;
    case 0x40: stack_size = 128 * 1024; break;
    case 0x50: stack_size = 256 * 1024; break;
    case 0x60: stack_size = 512 * 1024; break;
    case 0x70: stack_size = 1024 * 1024; break;
    default: stack_size = std::max<uint32_t>(0x10000, (stack_size + 0xFFF) & ~0xFFFu); break;
    }
    auto main_thread = guest::create("main_thread", image::images[lv2].entry, 0, 0, pi.primary_prio, stack_size, 0, true);
    if (!main_thread) return 1;
    bench_events::stage("main_thread");
    uint32_t sp = main_thread->stack_addr + main_thread->stack_size;
    /* argv[0] for the CRT. A profile may override it; otherwise it is derived
     * from the disc metadata, which is what a generic boot wants. */
    /* Match cellGameBootCheck choice of SFO: a PSN/HDD title has no disc SFO. */
    std::string title_id = vfs::disc_sfo().str("CATEGORY") == "DG" || vfs::patch_sfo().strings.empty()
        ? vfs::disc_sfo().str("TITLE_ID")
        : vfs::patch_sfo().str("TITLE_ID");
    if (title_id.empty()) title_id = vfs::disc_sfo().str("TITLE_ID");
    std::string self_path = [&] {
        const std::string dir = vfs::patch_sfo().strings.empty()
            ? std::string("/dev_bdvd/PS3_GAME/USRDIR")
            : "/dev_hdd0/game/" + (title_id.empty() ? std::string("UNKNOWN") : title_id) + "/USRDIR";
        return dir + "/" + (want ? want : "EBOOT") + ".SELF";
    }();
    std::vector<std::string> arg_list = {self_path};
    if (const char* extra = std::getenv("GOWA_ARGS")) {
        std::string e = extra;
        size_t pos = 0;
        while (pos < e.size()) {
            size_t end = e.find(' ', pos);
            if (end == std::string::npos) end = e.size();
            if (end > pos) arg_list.push_back(e.substr(pos, end - pos));
            pos = end + 1;
        }
    }
    std::vector<const char*> args;
    for (const std::string& a : arg_list) args.push_back(a.c_str());
    LOG_INFO("main", "argc %zu%s%s", args.size(), args.size() > 1 ? " extra: " : "", std::getenv("GOWA_ARGS") ? std::getenv("GOWA_ARGS") : "");
    uint32_t argv_addr = push_strings(sp, args.data(), static_cast<int>(args.size()));
    uint32_t envp_addr = push_strings(sp, nullptr, 0);
    ppu::Context& c = main_thread->ctx;
    c.gpr[1] = (sp - 0x70) & ~15u;
    c.gpr[3] = args.size();
    c.gpr[4] = argv_addr;
    c.gpr[5] = envp_addr;
    c.gpr[6] = 0;
    c.gpr[7] = main_thread->id;
    c.gpr[8] = pi.tls_vaddr;
    c.gpr[9] = pi.tls_filesz;
    c.gpr[10] = pi.tls_memsz;
    c.gpr[11] = pi.entry_opd;
    c.gpr[12] = pi.malloc_pagesize;
    int watch_delay = std::getenv("GOWA_TRAP_AT") ? std::atoi(std::getenv("GOWA_TRAP_AT")) : std::getenv("GOWA_WATCH_DELAY") ? std::atoi(std::getenv("GOWA_WATCH_DELAY")) : 0;
    if (!watch_delay) crash::arm_watch();
    guest::start(main_thread);
    bench_events::stage("run");
    bool status = std::getenv("GOWA_STATUS") != nullptr;
    int memdump_at = std::getenv("GOWA_MEMDUMP_AT") ? std::atoi(std::getenv("GOWA_MEMDUMP_AT")) : -1;
    if (const char* e = std::getenv("GOWA_HITCH_DUMP_MS")) {
        int limit = std::atoi(e);
        std::thread([limit] {
            host::set_thread_name("hitch watchdog");
            uint64_t last = lv2::rsx_flip_count();
            int snap_sec = 0;
            auto since = std::chrono::steady_clock::now();
            bool dumped = false;
            for (;;) {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                uint64_t f = lv2::rsx_flip_count();
                auto now = std::chrono::steady_clock::now();
                if (f != last) {
                    last = f;
                    since = now;
                    dumped = false;
                    continue;
                }
                if (dumped || f < 60 || now - since < std::chrono::milliseconds(limit)) continue;
                dumped = true;
                LOG_INFO("hitch", "no flip for %d ms after flip %llu", limit, static_cast<unsigned long long>(f));
                guest::status_dump();
                spu::stack_dump();
                lv2::rsx_status();
            }
        }).detach();
    }
    /* PS3BASE_SYSUTIL_EVENTS: deliver the per-frame system events a real PS3
     * pushes to every registered sysutil callback (DRAWING_BEGIN/END and the
     * periodic system-command notification). The title registers three slots and
     * never calls CheckCallback itself in our environment, so without a producer
     * its callback queue stays empty forever. Field order matches the guest
     * handler: cb(status, param, userdata).
     *
     * Two things keep the producer from outrunning its consumer. It posts a pair
     * only when the queue is EMPTY, so a title that stops calling
     * cellSysutilCheckCallback accumulates one pair instead of 120 entries a
     * second (the queue's own bound, SYSUTIL_QUEUE_MAX, is the backstop for the
     * other producers); and it stops when the title does. */
    if (std::getenv("PS3BASE_SYSUTIL_EVENTS")) {
        std::thread([] {
            host::set_thread_name("sysutil events");
            uint64_t last = 0;
            bool posted = false;
            for (;;) {
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
                if (hle::sysutil_stopped()) break;
                const uint64_t now = lv2::rsx_flip_count();
                /* The first delivery must not wait for a flip. A title parked in
                 * cellSysutilCheckCallback waiting for DRAWING_BEGIN never draws
                 * anything, so gating the producer on the flip counter makes the
                 * wait permanent: measured on R&C 2, 7148 CheckCallback calls and
                 * zero deliveries in 12 s, no flip in 200 s. Post once
                 * unconditionally, then one pair per flip. */
                if (posted && now == last) continue;
                /* Not drained since the last pair: the title is not polling, and
                 * a second pair would describe a frame it has not seen the first
                 * one of. The flip is not recorded as delivered, so the pair goes
                 * out as soon as the queue empties. */
                if (hle::sysutil_queue_depth() != 0) continue;
                last = now;
                posted = true;
                hle::sysutil_post([](ppu::Context& c) {
                    for (int slot = 0; slot < 4; slot++) {
                        const uint32_t fn = hle::callback_function(slot);
                        if (fn) hle::call_guest(c, fn, 0x0121ull /* DRAWING_BEGIN */, 0, hle::callback_arg(slot));
                    }
                });
                hle::sysutil_post([](ppu::Context& c) {
                    for (int slot = 0; slot < 4; slot++) {
                        const uint32_t fn = hle::callback_function(slot);
                        if (fn) hle::call_guest(c, fn, 0x0122ull /* DRAWING_END */, 0, hle::callback_arg(slot));
                    }
                });
            }
        }).detach();
    }
    if (const char* sp = std::getenv("PS3BASE_SPURS_WATCH")) {
        const uint32_t base = static_cast<uint32_t>(std::strtoul(sp, nullptr, 0));
        std::thread([base] {
            host::set_thread_name("spurs watch");
            for (int i = 0; i < 400; i++) {
                std::this_thread::sleep_for(std::chrono::milliseconds(500));
                if (!vm::range_mapped(base, 0x100)) continue;
                const uint32_t s1 = vm::read32(base + 0x70);
                const uint32_t s2 = vm::read32(base + 0x78);
                const uint32_t idle = vm::ptr(base)[0x73];
                LOG_INFO("spurswatch", "t~%dms wklSignal1=0x%08x wklSignal2=0x%08x spuIdling=0x%02x",
                         i * 500, s1, s2, idle);
            }
        }).detach();
    }
    host::set_thread_name("Host main");
    placement::apply("host");
    static const int census = std::getenv("GOWA_THREAD_CPU") ? std::atoi(std::getenv("GOWA_THREAD_CPU")) : 0;
    std::vector<uint32_t> peeks;
    if (const char* e = std::getenv("GOWA_PEEK")) {
        for (const char* q = e; *q;) {
            char* end = nullptr;
            peeks.push_back(static_cast<uint32_t>(std::strtoul(q, &end, 16)));
            q = *end ? end + 1 : end;
        }
    }
    /* Stack margins on their own schedule, independent of the census: this is
     * the number that says how close a thread came to its guard, and it has to
     * be readable while the run is still alive. */
    if (const char* iv = std::getenv("PS3BASE_STACK_DUMP")) {
        const double every = std::atof(iv);
        if (every > 0) {
            std::thread([every] {
                host::set_thread_name("stack dump");
                for (;;) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>(every * 1000)));
                    stacks::dump();
                }
            }).detach();
        }
    }
    int cb_dump_at = std::getenv("PS3BASE_CENSUS_AT") ? std::atoi(std::getenv("PS3BASE_CENSUS_AT")) : 30;
    if (std::getenv("PS3BASE_CENSUS") && cb_dump_at > 0) {
        /* Periodic, not at exit: a run stopped by "timeout" gets SIGTERM and
         * never reaches a shutdown path, so the inventory has to be written
         * while the run is still alive. */
        std::thread([cb_dump_at] {
            host::set_thread_name("census dump");
            for (;;) {
                std::this_thread::sleep_for(std::chrono::seconds(cb_dump_at));
                cbwatch::dump("periodic");
            }
        }).detach();
    }
    for (int tick = 0;; tick++) {
        if (census > 0 && tick % census == 0) thread_census(census);
        hooks::tick_patches();
        {
            /* Snapshot the listed guest ranges at 2, 5 and 10 s, so the same
             * buffer can be compared across time. Identical striped content at
             * every point rules out a race. */
            static const auto t0 = std::chrono::steady_clock::now();
            static int done = 0;
            const int sec = int(std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
            for (int mark : {2, 10, 17, 19, 21}) {
                if (sec >= mark && !(done & (1 << mark))) {
                    done |= 1 << mark;
                    vm::tex_snapshot_tick(mark);
                }
            }
        }
        spu::lowfps_tick(lv2::rsx_flip_count());
        if (!peeks.empty()) {
            std::string line;
            for (uint32_t addr : peeks) {
                char buf[32];
                /* addr comes from GOWA_PEEK, which is typed by hand. An unmapped one would
                 * fault inside the diagnostic that was supposed to report it. */
                const uint32_t v = vm::range_mapped(addr, 4) ? vm::read32(addr) : 0u;
                std::snprintf(buf, sizeof buf, " %x=%08x", addr, v);
                line += buf;
            }
            LOG_INFO("peek", "%s", line.c_str());
        }
        if (watch_delay && tick == watch_delay) crash::arm_watch();
        else if (tick > watch_delay) crash::rearm_watch();
        if (tick == memdump_at) trace::dump_memory("memdump.bin");
        if (std::error_code ec; std::filesystem::exists("blackbox.req", ec)) {
            std::filesystem::remove("blackbox.req", ec);
            hooks::capture("external request");
            if (FILE* f = std::fopen("blackbox.done", "w")) std::fclose(f);
        }
        /* The funnel counters, every 30 s and before anything that can end the
         * run: a title that aborts never reaches the end of main(), and the whole
         * point of the counter is to be readable in a run that dies. */
        if (tick % 30 == 0 && tick) LOG_INFO("main", "%s", pgw::stats().c_str());
        /* Self-guarded by PS3BASE_DMA_PUT_LOG: it must print even when the
         * status dump is off, which is the normal run. */
        spu::dma_put_dump();
        if (status && tick % 3 == 2) {
            spu::status_dump();
            guest::status_dump();
            lv2::rsx_status();
            if (std::getenv("PS3BASE_TLS_CENSUS")) guest::tls_census("status");
        }
        std::unique_lock lk(main_thread->lock);
        if (main_thread->cv.wait_for(lk, std::chrono::seconds(1), [&] { return main_thread->exited; })) break;
    }
    LOG_INFO("main", "main thread finished");
    /* Same close as the process-exit path, for the title whose main thread
     * simply returned: the sysutil producer is a detached host thread and must
     * not post into a runtime that is past the guest. */
    hle::sysutil_stop();
    /* The verdict must carry the one number that decides whether "100% compiled"
     * is true. A run that never says this out loud invites the reader to assume
     * it, which is exactly the mistake this campaign kept making. */
    {
        const uint64_t nb = spu::aot::interpreted_blocks();
        const uint64_t ni = spu::aot::interpreted_insns_total();
        LOG_INFO("main", "SPU VERDICT: %llu distinct interpreted blocks, %llu interpreted instructions -- %s",
                 static_cast<unsigned long long>(nb), static_cast<unsigned long long>(ni),
                 nb == 0 ? "100% compiled" : "NOT fully compiled");
        /* Always print the stack inventory at the end of a run: the margin
         * between the lowest r1 and the guard is the number that says whether
         * any thread came close to overrunning, and a measurement nobody prints
         * is a measurement nobody can act on. */
        stacks::dump();
        /* The funnel counters are the proof that the host-write path is the one
         * actually taken: a site left unconverted would make the count lower
         * than the writes the guest must have received. */
        LOG_INFO("main", "%s", pgw::stats().c_str());
        if (vm::guard_hits()) LOG_INFO("main", "%s", vm::guard_report().c_str());
        if (const uint64_t sc = spu::aot::shadow_checks(); sc || spu::aot::shadow_diffs())
            LOG_INFO("main", "SPU SHADOW: %llu block executions mirrored, %llu divergences -- %s",
                     static_cast<unsigned long long>(sc), static_cast<unsigned long long>(spu::aot::shadow_diffs()),
                     spu::aot::shadow_diffs() == 0 ? "zero divergence" : "DIVERGENCE FOUND");
    }
    bench_events::stage("exit");
    bench_events::shutdown();
    trace::shutdown();
    return 0;
}
