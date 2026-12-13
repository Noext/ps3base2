/* The UWP entry of the runtime, exported as a plain C symbol.
 *
 * WHY A DLL AND A C SYMBOL: the UWP shell is built with clang-cl (MSVC ABI) and
 * the runtime with mingw, so the two cannot share C++ objects. A C entry called
 * through LoadLibrary/GetProcAddress crosses that boundary without touching the
 * runtime's own types, and the shell passes its logger and its writable folder
 * rather than letting the DLL guess.
 *
 * MEASURED BEFORE CHOOSING THIS (2026-12-08): a MinGW DLL loads inside the app
 * container (LoadLibrary -> 0, imports KERNEL32 + msvcrt), which is what makes
 * this viable; what failed earlier was wgpu-native's MinGW build, whose imports
 * included api-ms-win-crt-private-l1-1-0.dll and desktop-only DLLs.
 */
#if defined(PS3BASE_UWP)

#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include "../gpu/overlay.h"

/* The profile and the title id come from the build, never from a default that
 * would silently boot the wrong image: a UWP DLL is one game. CMake sets both
 * (PS3BASE_UWP_PROFILE / PS3BASE_UWP_TITLE_ID); the fallbacks keep a manual
 * build working and are the values of the first package. */
/* No game-name fallback: CMake always defines both for the UWP target, and a
 * default here would silently boot some other title's image. Empty means "boot
 * the first image of the manifest and read the id from its SFO", which is the
 * generic answer. */
#ifndef PS3BASE_UWP_PROFILE
#define PS3BASE_UWP_PROFILE ""
#endif
#ifndef PS3BASE_UWP_TITLE_ID
#define PS3BASE_UWP_TITLE_ID ""
#endif

// The runtime's own entry, renamed by -Dmain=ps3base_main. C++ linkage, so it is
// declared without extern "C" -- that mismatch cost one build.
int ps3base_main(int argc, char** argv);

namespace ps3base::uwp { void set_swapchain_panel(void* panel_native); }
namespace gpu::wgpu { void set_panel(void* panel_native); bool init(unsigned, unsigned); bool device_ready(); void run_self_test(); }
namespace gpu::wgpu { bool latest_frame(std::vector<unsigned char>& rgba, unsigned& w, unsigned& h); void capture_frame_for_host(); void request_frame(); }

namespace {
void (*g_log)(const char*) = nullptr;

void say(const char* text) {
    if (g_log) g_log(text);
}

// <windows.h> is avoided on purpose: its macros clash with the C++/WinRT headers
// in the rest of the shell, and all that is needed here are three calls.
extern "C" int __stdcall SetEnvironmentVariableW(const wchar_t* name, const wchar_t* value);
extern "C" unsigned long __stdcall GetEnvironmentVariableW(const wchar_t* name, wchar_t* buf, unsigned long n);

constexpr int MAX_PATH_LIKE = 1024;
extern "C" int _putenv_s(const char*, const char*);
extern "C" void* __stdcall CreateFileW(const wchar_t*, unsigned long, unsigned long, void*, unsigned long, unsigned long, void*);
extern "C" int __stdcall SetStdHandle(unsigned long, void*);
extern "C" int __stdcall CloseHandle(void*);
/* Reading the overlay file needs the real call: <windows.h> is avoided here on
 * purpose (its macros clash with C++/WinRT), so the prototype and the two types
 * it uses are declared locally, like the three calls above. */
extern "C" int __stdcall ReadFile(void* file, void* buf, unsigned long bytes,
                                  unsigned long* read, void* overlapped);
extern "C" int __stdcall CreateDirectoryW(const wchar_t*, void*);
extern "C" int __stdcall SetCurrentDirectoryW(const wchar_t*);



/* Wide copies of the two build strings. The macros are narrow literals so
 * CMake can pass them with a plain -D; wide printf's %hs converts them. */
static const wchar_t* wide_profile() {
    static wchar_t w[64];
    static bool ready = false;
    if (!ready) { swprintf(w, 64, L"%hs", PS3BASE_UWP_PROFILE); ready = true; }
    return w;
}
static const wchar_t* wide_title_id() {
    static wchar_t w[64];
    static bool ready = false;
    if (!ready) { swprintf(w, 64, L"%hs", PS3BASE_UWP_TITLE_ID); ready = true; }
    return w;
}

// A packaged app starts with an empty writable folder: the runtime expects
// <root>/bin/<profile>/EBOOT.elf and <disc dir>, so the tree is created here
// rather than by hand over the Device Portal (whose folder API refused).
// The Game/ and vfs/dev_hdd0/game/<id>/ leaves are the paths the lift names and
// the installed-title VFS reads; the file API cannot create directories, so
// without them nothing could be uploaded.
void make_tree(const wchar_t* dir) {
    wchar_t path[MAX_PATH_LIKE];
    int base = 0;
    for (int i = 0; dir[i] && i < MAX_PATH_LIKE - 1; ++i) { path[i] = dir[i]; base = i + 1; }
    path[base] = 0;
    wchar_t bin[64], out[80], out_gen[96], out_reloc[112];
    wchar_t game_dir[160], game_usrdir[192];
    swprintf(bin, 64, L"bin\\%ls", wide_profile());
    swprintf(out, 80, L"out-%ls", wide_profile());
    swprintf(out_gen, 96, L"out-%ls\\gen", wide_profile());
    swprintf(out_reloc, 112, L"out-%ls\\gen\\reloc", wide_profile());
    swprintf(game_dir, 160, L"vfs\\dev_hdd0\\game\\%ls", wide_title_id());
    swprintf(game_usrdir, 192, L"vfs\\dev_hdd0\\game\\%ls\\USRDIR", wide_title_id());
    const wchar_t* leaves[] = {L"bin", bin, L"disc", out, out_gen, out_reloc, L"disc\\PS3_GAME", L"disc\\PS3_GAME\\USRDIR",
                               L"Game", L"Game\\fw",
                               L"vfs", L"vfs\\dev_hdd0", L"vfs\\dev_hdd0\\game", game_dir, game_usrdir,
                               L"vfs\\dev_hdd0\\home", L"vfs\\dev_hdd0\\home\\00000001",
                               L"vfs\\dev_hdd0\\home\\00000001\\savedata",
                               L"vfs\\dev_hdd1", L"vfs\\dev_usb000"};
    for (const wchar_t* leaf : leaves) {
        int i = base;
        for (const wchar_t* s = leaf; *s && i < MAX_PATH_LIKE - 1; ++s) path[i++] = *s;
        path[i] = 0;
        CreateDirectoryW(path, nullptr);
    }
}

/* A packaged app has no console, so anything a library writes to stderr --
 * a Rust panic from wgpu-native, for instance -- disappears. Point the standard
 * error handle at a file in the writable folder and it becomes visible.
 * Measured need: the app vanished after its first mirrored draw with an empty
 * log, while the same code under Wine printed a Rust panic on stderr. */
void redirect_stderr(const wchar_t* dir) {
    wchar_t path[MAX_PATH_LIKE];
    int i = 0;
    for (const wchar_t* s2 = dir; *s2 && i < MAX_PATH_LIKE - 32; ++s2) path[i++] = *s2;
    const wchar_t* leaf = L"stderr.log";
    for (const wchar_t* s2 = leaf; *s2 && i < MAX_PATH_LIKE - 1; ++s2) path[i++] = *s2;
    path[i] = 0;
    void* h = CreateFileW(path, 0x40000000 /* GENERIC_WRITE */, 1 /* share read */, nullptr,
                          2 /* CREATE_ALWAYS */, 0x80 /* NORMAL */, nullptr);
    if (h && h != (void*)-1) SetStdHandle((unsigned long)-12 /* STD_ERROR_HANDLE */, h);
}
void set_env_crt(const char* name, const wchar_t* dir, const wchar_t* leaf) {
    char value[2048];
    int i = 0;
    for (const wchar_t* s = dir; *s && i < 1800; ++s) value[i++] = static_cast<char>(*s);
    for (const wchar_t* s = leaf; *s && i < 2046; ++s) value[i++] = static_cast<char>(*s);
    value[i] = 0;
    // getenv() reads the CRT's own copy: SetEnvironmentVariableW alone was
    // invisible to the runtime, which is why the first attempt produced no log.
    _putenv_s(name, value);
}
void set_env(const wchar_t* name, const wchar_t* dir, const wchar_t* leaf) {
    wchar_t value[MAX_PATH_LIKE];
    int i = 0;
    for (const wchar_t* s = dir; *s && i < MAX_PATH_LIKE - 64; ++s) value[i++] = *s;
    for (const wchar_t* s = leaf; *s && i < MAX_PATH_LIKE - 1; ++s) value[i++] = *s;
    value[i] = 0;
    SetEnvironmentVariableW(name, value);
}
}  // namespace

// Called by the shell on a worker thread once the SwapChainPanel exists.
// panel_native  : the ISwapChainPanelNative (kept as void*, no Windows headers).
// log_fn        : the shell's logger, which knows where a packaged app may write.
// writable_dir  : that folder, e.g. ...\LocalState\ (with a trailing backslash).
/* Bring the wgpu device up ON THE CALLING THREAD. A XAML SwapChainPanel wants to be
 * configured from the UI thread, and doing it on the render thread crashed inside
 * wgpuSurfaceConfigure (measured). The shell calls this from its Loaded handler,
 * then starts the game thread, which finds the device already up. */
extern "C" __declspec(dllexport) int ps3base_uwp_gpu_preinit(void* panel_native, void (*log_fn)(const char*)) {
    if (log_fn) g_log = log_fn;
    /* preinit: the wgpu switches must be set here, not only in main(), because
     * this runs FIRST. Measured: without them init() looked at PS3BASE_WGPU,
     * saw nothing, and "refused" on the UI thread while the game then ran with
     * no renderer at all. */
    SetEnvironmentVariableW(L"PS3BASE_WGPU", L"1");
    _putenv_s("PS3BASE_WGPU", "1");
    SetEnvironmentVariableW(L"PS3BASE_WGPU_BACKEND", L"d3d12");
    _putenv_s("PS3BASE_WGPU_BACKEND", "d3d12");
    /* The console runs out of GPU memory where a desktop does not: measured,
     * wgpuDeviceCreateTexture failed with "Not enough memory left" after 841
     * textures and 531 MiB uploaded, and every draw after that was skipped, so
     * the panel showed black while the Vulkan renderer kept working. The cache
     * budget is the knob that bounds it. */
    /* Measured on the console: the dedicated GPU memory reported to a Dev Mode app
     * is 512 MiB, and the device was LOST at the moment the game entered its world
     * (new 128x128 targets, textures streaming) with 478 MiB of textures already
     * cached. Keep far more room for the world's own targets. */
    /* (le chemin du script pilote par le portail est pose dans ps3base_uwp_main,
     * qui recoit le dossier inscriptible) */
    /* 512 MiB, not 192: the old value was chosen while the package ran as an APP
     * (1 GB limit) and the game asks for about 478 MiB of textures in game. Now that
     * the package runs as a GAME (CommitLimit 8.09 GB measured while running), the
     * budget must stop being the thing that decides. Keep the LOWEST value that shows
     * the world without refusals -- measure, do not guess. */
    /* MEASURE ONLY: every presentation slower than 50 ms publishes its real gap and
     * where the time went (draw / textures / hash / present / fence). The game clock
     * is the authority on speed -- one game minute is one real second. */
    SetEnvironmentVariableW(L"GOWA_SLOW_FRAME_MS", L"50");
    _putenv_s("GOWA_SLOW_FRAME_MS", "50");
    SetEnvironmentVariableW(L"PS3BASE_WGPU_TEX_BUDGET_MB", L"512");
    /* ESSAI 0.8.21.0 : borner la liste de commandes (mesure de la croissance par
     * nombre de tirages enregistres). A retirer ou a regler apres mesure. */
    /* 0.8.265.0 ESSAI: 800 au lieu de 400. La mesure 0.8.264 (ledger) donne
     * chunkpost 7,8 ms/1000 draws = 2,5 flush par fenetre: chaque Finish+Submit
     * d une liste de 400 draws coute ~3 ms. Une liste deux fois plus longue
     * divise le nombre de flush; le cout d enregistrement par draw dans une
     * liste plus longue est le risque mesure a surveiller (tail). */
    SetEnvironmentVariableW(L"PS3BASE_WGPU_CHUNK_DRAWS", L"800");
    _putenv_s("PS3BASE_WGPU_TEX_BUDGET_MB", "512");
    _putenv_s("PS3BASE_WGPU_CHUNK_DRAWS", "800");
    SetEnvironmentVariableW(L"PS3BASE_WGPU_RING_MB", L"64");
    _putenv_s("PS3BASE_WGPU_RING_MB", "64");
    /* 0.8.115.0: cache bind group (hit sans poll, prouve PC run29/run30:
     * 7.1 -> 10.3 presentees/s, image correcte). Pose ici, avant init/main. */
    SetEnvironmentVariableW(L"PS3BASE_WGPU_BG_CACHE", L"1");
    _putenv_s("PS3BASE_WGPU_BG_CACHE", "1");
    /* 0.8.119.0 had the FPS counter forced on here. Removed: this function is
     * currently called with `if (false && preinit)` in the shell, so the line
     * was dead -- but dead is not safe. The moment preinit is re-enabled it
     * would set the variable before ps3base_uwp_main, main has no else-branch
     * to clear it, and the counter would come back ON whatever the LocalState
     * file says. The switch now lives in main() alone (see the fps_overlay
     * block), so there is exactly one place that can turn it on. */
    /* 0.8.117.0: GOWA_PROFILE_FIFO retire (mesure 0.8.116 lue). */
    SetEnvironmentVariableW(L"PS3BASE_LOG", L"info");
    _putenv_s("PS3BASE_LOG", "info");
    ps3base::uwp::set_swapchain_panel(panel_native);
    /* no surface this run: configuring the panel swapchain crashes inside
     * wgpuSurfaceConfigure whatever the thread (measured on the console). The
     * runtime stays offscreen until the shell hands it finished pixels. */
    gpu::wgpu::set_panel(panel_native);
    const bool ok = gpu::wgpu::init(1280, 720);
    say(ok ? "runtime: wgpu device up on the UI thread" : "runtime: wgpu device refused on the UI thread");
    return ok ? 0 : 1;
}


/* Hand a finished frame to the host as BGRA8 (0.8.121.0: readback natif de la
 * cible BGRA8Unorm, aucune conversion de canal; la coquille uploade tel quel
 * dans une texture BGRA et fait CopyResource direct). The host owns the swapchain (a
 * SwapChainPanel cannot be configured from the runtime: it aborts inside our
 * wgpu build), so the picture travels as pixels. Returns 1 on success. */
extern "C" __declspec(dllexport) int ps3base_uwp_read_frame(unsigned char* dst, int dst_bytes, int* out_w, int* out_h) {
    if (!dst || dst_bytes <= 0) return 0;
    /* Ask for a capture before reading: the host polls faster than the game
     * flips, and a published frame is never overwritten until a newer one is
     * asked for and captured. */
    gpu::wgpu::request_frame();
    std::vector<unsigned char> px;
    unsigned w = 0, h = 0;
    if (!gpu::wgpu::latest_frame(px, w, h) || w == 0 || h == 0) return 0;
    const int need = int(w * h * 4);
    if (need > dst_bytes) return 0;
    memcpy(dst, px.data(), size_t(need));
    /* Mark the buffer as a NEW frame before anything else touches it. The
     * shell presents only when the hash it samples differs, so a still picture
     * (a menu, a loading screen, a correct scene) would never reach the
     * television. See stamp_frame() -- one bit, invisible, and it is what makes
     * "the runtime published a frame" mean "the panel shows it". */
    gpu::overlay::stamp_frame(dst, size_t(need));
    /* The counter goes into this buffer: the shell uploads it verbatim, so it is
     * the only surface a console actually shows. */
    /* The panel is painted HERE, on the copy this entry returns, for every
     * level. Painting it in the publish path instead put it on the game thread,
     * where it took registry locks and eventually stopped the very frames it
     * was drawn into: the shell read 420 frames, then 'no frame from the
     * runtime' forever, with sound. This thread is the one that shows it. */
    if (gpu::overlay::level() >= 1) gpu::overlay::draw_frame(dst, w, h);
    if (out_w) *out_w = int(w);
    if (out_h) *out_h = int(h);
    return 1;
}

extern "C" __declspec(dllexport) int ps3base_uwp_main(void* panel_native,
                                                     void (*log_fn)(const char*),
                                                     const wchar_t* writable_dir) {
    g_log = log_fn;
    // Hand the host panel to the renderer before anything looks for a surface.
    ps3base::uwp::set_swapchain_panel(panel_native);
    (void)panel_native;   /* no surface: see the note below */
    char line[160];
    snprintf(line, sizeof line, "runtime: ps3base_uwp_main entered, panel %p", panel_native);
    say(line);

    // The packaged working directory is read-only, so both the log and the game
    // data have to be pointed at the one folder the app may write.
    if (writable_dir) {
        make_tree(writable_dir);
        redirect_stderr(writable_dir);
        SetCurrentDirectoryW(writable_dir);
        set_env(L"GOWA_ROOT", writable_dir, L"");
        set_env_crt("GOWA_ROOT", writable_dir, L"");
        set_env(L"PS3BASE_PROFILE", L"", wide_profile());
        set_env_crt("PS3BASE_PROFILE", L"", wide_profile());
        set_env(L"PS3BASE_LOG_FILE", writable_dir, L"ps3base.log");
        set_env(L"PS3BASE_DISC_DIR", writable_dir, L"disc");
        /* GOWA_AUDIO: NOT forced any more. 0.8.282 runs with audio ON (its
         * settings.ini default) and plays; unifie forced it to 0 as an
         * experiment ("ESSAI 0.1.0.1 : isoler un MULTISTREAM ASSERT") whose own
         * comment said to remove it once the menu was reached -- it now is.
         *
         * Why this matters more than a menu detail: with audio off, the
         * frontend states the reference holds for 816 and 1714 frames lasted 56
         * and 81 frames here, i.e. the title races through them ~15x faster and
         * reaches its second load phase 2280 flips early. Those states are the
         * logo/menu sequences, and their pacing is the one thing the audio clock
         * drives. Leaving the override in is the only remaining environment
         * difference from the build that works. */
        /* DIAGNOSTIC 0.1.0.2 : le guest s'auto-bloque dans
         * cellMSCoreRoutingInit (0x1673f64) parce que l'octet « MultiStream
         * initialise » a 0x2235998 vaut 0. On surveille les ecritures de cette
         * ligne et l'etat des threads. A retirer une fois la cause nommee. */
        set_env(L"PS3BASE_SYSCALL_LOG", L"", L"300");
        set_env_crt("PS3BASE_SYSCALL_LOG", L"", L"300");
        set_env(L"PS3BASE_SYSCALL_AFTER", L"", L"0.4");
        set_env_crt("PS3BASE_SYSCALL_AFTER", L"", L"0.4");
        set_env(L"PS3BASE_SYSCALL_THREAD", L"", L"0x1000000");
        set_env_crt("PS3BASE_SYSCALL_THREAD", L"", L"0x1000000");
        set_env(L"GOWA_STATUS", L"", L"1");
        set_env_crt("GOWA_STATUS", L"", L"1");
        set_env_crt("PS3BASE_LOG_FILE", writable_dir, L"ps3base.log");
        set_env_crt("PS3BASE_DISC_DIR", writable_dir, L"disc");
        /* An installed (PSN) title has no disc: its data is the VFS folder
         * below. The runtime reads the starting PARAM.SFO OUTSIDE the VFS (the
         * "update folder" setting), so both have to point at the installation
         * or every question about the title answers ''. Measured on LEGO under
         * Linux: without PATCH_DIR, CATEGORY '' and ContentPermit
         * '/dev_bdvd/PS3_GAME' for a title that has no disc. */
        wchar_t patch_leaf[160];
        swprintf(patch_leaf, 160, L"vfs\\dev_hdd0\\game\\%ls", wide_title_id());
        set_env(L"PS3BASE_TITLE_ID", L"", wide_title_id());
        set_env_crt("PS3BASE_TITLE_ID", L"", wide_title_id());
        set_env(L"PS3BASE_VFS_DIR", writable_dir, L"vfs");
        set_env_crt("PS3BASE_VFS_DIR", writable_dir, L"vfs");
        set_env(L"PS3BASE_PATCH_DIR", writable_dir, patch_leaf);
        set_env_crt("PS3BASE_PATCH_DIR", writable_dir, patch_leaf);
        /* 0.8.281.0 SONDE OMBRES: dump de tous les shaders GLSL (VP/FP) dans
         * <LocalState>\dumps pour analyser l'echantillonnage des ombres.
         * Journal seul, aucun effet de rendu. */
        {
            /* Ecrit directement dans LocalState (existe deja) : pas de
             * sous-dossier a creer sur la console. */
            wchar_t dumps[260]{};
            int p2 = 0;
            for (; writable_dir[p2] && p2 < 259; ++p2) dumps[p2] = writable_dir[p2];
            dumps[p2] = 0;
            SetEnvironmentVariableW(L"PS3BASE_SHADER_DUMP", dumps);
            char nd[260]; snprintf(nd, sizeof nd, "%ls", dumps);
            _putenv_s("PS3BASE_SHADER_DUMP", nd);
        }
        say("runtime: PS3BASE_LOG_FILE and PS3BASE_DISC_DIR pointed at the writable folder");
    }
    /* 0.8.246.0: identite du binaire en PREMIERE ligne de gowa.log. Le script
     * d empaquetage relit cette ligne et refuse le paquet si elle ne
     * correspond pas a son MANIFEST.txt (paquet 226/DLL 206 mesure). */
    { extern void ps3base_log_build_id(void); ps3base_log_build_id(); }
    /* The console runs out of GPU memory where a desktop does not: measured,
     * wgpuDeviceCreateTexture failed with "Not enough memory left" after 841
     * textures and 531 MiB uploaded, and every draw after that was skipped, so
     * the panel showed black while the Vulkan renderer kept working. The cache
     * budget is the knob that bounds it. */
    /* Measured on the console: the dedicated GPU memory reported to a Dev Mode app
     * is 512 MiB, and the device was LOST at the moment the game entered its world
     * (new 128x128 targets, textures streaming) with 478 MiB of textures already
     * cached. Keep far more room for the world's own targets. */
    /* Drivable from the portal: a vpad.txt in LocalState is re-read whenever it
     * changes and replayed from that moment, so the menu can be walked into the
     * world without a person at the pad, and the real pad keeps working. */
    if (writable_dir) {
        /* No <windows.h> in this translation unit on purpose (it is the portable
         * part of the entry), so the path is built with the C library. The console
         * path is ASCII (Q:\Users\UserMgr0\AppData\Local\Packages\...), and the
         * byte-wise copy below says so instead of pretending to handle UTF-8. */
        wchar_t vpad[1024];
        /* %ls, NOT %s: in the Microsoft C library a wide printf's %s takes a NARROW
         * string, so passing the wide directory produced "Q\vpad.txt" -- the drive
         * and the whole folder were cut at the first zero byte, and the runtime
         * reported GetLastError 3 (path not found) for a file that was there. */
        swprintf(vpad, 1024, L"%ls\\vpad.txt", writable_dir);
        char narrow[2048];
        size_t k = 0;
        for (; vpad[k] && k + 1 < sizeof narrow; ++k) narrow[k] = char(vpad[k]);
        narrow[k] = 0;
        SetEnvironmentVariableW(L"PS3BASE_VPAD_FILE", vpad);
        _putenv_s("PS3BASE_VPAD_FILE", narrow);
    }
    /* 512 MiB, not 192: the old value was chosen while the package ran as an APP
     * (1 GB limit) and the game asks for about 478 MiB of textures in game. Now that
     * the package runs as a GAME (CommitLimit 8.09 GB measured while running), the
     * budget must stop being the thing that decides. Keep the LOWEST value that shows
     * the world without refusals -- measure, do not guess. */
    /* MEASURE ONLY: every presentation slower than 50 ms publishes its real gap and
     * where the time went (draw / textures / hash / present / fence). The game clock
     * is the authority on speed -- one game minute is one real second. */
    SetEnvironmentVariableW(L"GOWA_SLOW_FRAME_MS", L"50");
    _putenv_s("GOWA_SLOW_FRAME_MS", "50");
    SetEnvironmentVariableW(L"PS3BASE_WGPU_TEX_BUDGET_MB", L"512");
    /* ESSAI 0.8.21.0 : borner la liste de commandes (mesure de la croissance par
     * nombre de tirages enregistres). A retirer ou a regler apres mesure. */
    SetEnvironmentVariableW(L"PS3BASE_WGPU_CHUNK_DRAWS", L"400")  /* 0.8.183.0: chunk 400 apres async (etait 200) */  /* 0.8.178.0: chunk 200 apres read async (etait 100) */;
    _putenv_s("PS3BASE_WGPU_TEX_BUDGET_MB", "512");
    _putenv_s("PS3BASE_WGPU_CHUNK_DRAWS", "400");
    SetEnvironmentVariableW(L"PS3BASE_WGPU_RING_MB", L"64");
    _putenv_s("PS3BASE_WGPU_RING_MB", "64");
    /* 0.8.276.0 SONDE OMBRES: liste des passes (cible, image depth, loadOp) et
     * position des draws d'ombre. Journal seul, aucun effet de rendu. */
    SetEnvironmentVariableW(L"GOWA_PASS_TRACE", L"1");
    _putenv_s("GOWA_PASS_TRACE", "1");
    /* 0.8.115.0: cache bind group (hit sans poll, prouve PC run29/run30:
     * 7.1 -> 10.3 presentees/s, image correcte). Pose ici, avant init/main. */
    SetEnvironmentVariableW(L"PS3BASE_WGPU_BG_CACHE", L"1");
    _putenv_s("PS3BASE_WGPU_BG_CACHE", "1");
    /* Diagnostic overlay: OFF by default, exactly as in 0.8.282, which set this
     * variable only inside ps3base_uwp_gpu_preinit -- a function the shell never
     * calls (`if (false && preinit)` in our_app.cpp). Setting it here turned the
     * counter back on, which is what Maxime saw return.
     *
     * The file now carries the LEVEL, which is the whole interface:
     *   absent           -> 0 (nothing)
     *   present, no digit -> 1 (compatibility with the old on/off switch)
     *   "1"              -> FPS and milliseconds
     *   "2"              -> + frame min/avg/max, graph, CPU, memory
     *   "3"              -> + what the runtime did on this frame, spike cause
     * A file present with no content keeps meaning 1, the behaviour that was
     * already documented. The content is copied into PS3BASE_FPS_OVERLAY so the
     * overlay has one source on every platform: the gamepad combination then
     * steps the level and rewrites this same file. */
    if (writable_dir) {
        wchar_t ov[1024];
        swprintf(ov, 1024, L"%ls\\fps_overlay", writable_dir);
        void* h = CreateFileW(ov, 0x80000000 /* GENERIC_READ */, 3 /* share read|write */, nullptr,
                              3 /* OPEN_EXISTING */, 0x80 /* NORMAL */, nullptr);
        if (h && h != (void*)-1) {
            char level[8] = {};
            unsigned long got = 0;
            /* A file that exists but cannot be read is NOT "level 1": that would
             * report a state that was never read. It is left at 0 and named. */
            const bool read_ok = ReadFile(h, level, sizeof level - 1, &got, nullptr) != 0;
            CloseHandle(h);
            /* The FIRST digit found in the first bytes, then clamped to 3:
             * "3", "3\r\n" and "3 " all give 3, so a stray byte or a CRLF does
             * not turn a level 2 into "unreadable, therefore 1". */
            int lvl = read_ok ? 1 : 0;
            for (unsigned long i = 0; read_ok && i < got; ++i) {
                if (level[i] < '0' || level[i] > '9') continue;
                lvl = level[i] - '0';
                break;
            }
            if (lvl < 0) lvl = 0;
            if (lvl > 3) lvl = 3;
            wchar_t wl[8];
            swprintf(wl, 8, L"%d", lvl);
            SetEnvironmentVariableW(L"PS3BASE_FPS_OVERLAY", wl);
            char al[8];
            snprintf(al, sizeof al, "%d", lvl);
            _putenv_s("PS3BASE_FPS_OVERLAY", al);
            if (lvl) {
                char msg[96];
                snprintf(msg, sizeof msg, "runtime: LocalState fps_overlay -> overlay level %d", lvl);
                say(msg);
            } else if (read_ok) {
                say("runtime: LocalState\\fps_overlay says 0, overlay off");
            } else {
                /* Present but unreadable: do not borrow the sentence of a file
                 * that said 0, which was never read. */
                say("runtime: LocalState\\fps_overlay exists but could not be read; overlay off");
            }
        }
    }
    /* Seed the overlay now, so the level is known before the renderer creates
     * its first pipeline or shader: otherwise the level-3 totals would start
     * after every object the boot needed. */
    (void)gpu::overlay::level();
    /* Same mechanism for the GPU probe: a packaged app cannot be given an
     * environment variable, so PS3BASE_PROBE_GPU is armed by a sentinel file.
     * The probes in wgpu_backend.cpp read getenv per call and cap at 24, and
     * they bracket CreateShaderModule and CreateRenderPipeline on stderr --
     * the two calls inside the console's 64 s of silence. Drop the file only
     * when you want a probe run: it perturbs the timing it measures. */
    if (writable_dir) {
        wchar_t pg[1024];
        swprintf(pg, 1024, L"%ls\\probe_gpu", writable_dir);
        void* h = CreateFileW(pg, 0x80000000, 3, nullptr, 3, 0x80, nullptr);
        if (h && h != (void*)-1) {
            CloseHandle(h);
            SetEnvironmentVariableW(L"PS3BASE_PROBE_GPU", L"1");
            _putenv_s("PS3BASE_PROBE_GPU", "1");
            say("runtime: LocalState\\probe_gpu found, GPU probe ARMED (stderr)");
        }
    }
    /* Per-image session probe, same sentinel mechanism: LocalState\sessionframes
     * arms session::begin() (frames.bin GFRM1 + frametimeline.csv, one
     * steady_clock), sets the slow-frame threshold to 0 (measured on the
     * 17:56 console session: 1183 slowframe lines in 56 s perturbing the very
     * gaps being measured; frames.bin remains the per-image source), and
     * forces critpath OFF (its cost would perturb the gaps it measures).
     * Measurement only: nothing here touches the render, the chunk size or
     * any binding. */
    if (writable_dir) {
        wchar_t sf[1024];
        swprintf(sf, 1024, L"%ls\\sessionframes", writable_dir);
        void* h = CreateFileW(sf, 0x80000000, 3, nullptr, 3, 0x80, nullptr);
        if (h && h != (void*)-1) {
            CloseHandle(h);
            wchar_t sdir[1024];
            swprintf(sdir, 1024, L"%ls\\session", writable_dir);
            {
                char narrow[2048];
                size_t k = 0;
                for (; sdir[k] && k + 1 < sizeof narrow; ++k) narrow[k] = char(sdir[k]);
                narrow[k] = 0;
                SetEnvironmentVariableW(L"GOWA_SESSION", L"1");
                _putenv_s("GOWA_SESSION", "1");
                SetEnvironmentVariableW(L"GOWA_SESSION_DIR", sdir);
                _putenv_s("GOWA_SESSION_DIR", narrow);
            }
            /* Canonical GOWA_FRAMES_HIST + historical GOWA_FRAMETIMELINE,
             * both from frametimeline.h constants (wide forms kept literal:
             * the binary must carry the canonical name in UTF-16LE too, for
             * the session scripts' pre-check). Sentinel alone arms: this
             * runtime never reads env.txt, so no external setter is needed. */
            SetEnvironmentVariableW(L"GOWA_FRAMES_HIST", L"1");
            _putenv_s("GOWA_FRAMES_HIST", "1");
            SetEnvironmentVariableW(L"GOWA_FRAMETIMELINE", L"1");
            _putenv_s("GOWA_FRAMETIMELINE", "1");
            SetEnvironmentVariableW(L"GOWA_SLOW_FRAME_MS", L"0");
            _putenv_s("GOWA_SLOW_FRAME_MS", "0");
            SetEnvironmentVariableW(L"GOWA_CRITPATH", L"0");
            _putenv_s("GOWA_CRITPATH", "0");
            /* say() goes to the shell logger (gowa.log), not to the session
             * mirror (session/ps3base.log, which only receives LOG_* after
             * session::begin() calls logging::mirror_to). The session log
             * therefore carries its own armed line from session::begin(). */
            say("runtime: LocalState\\sessionframes found, sessionframes armed: frames.bin + frametimeline.csv, slowframe off");
        }
    }
    /* smallcull16 (perf/smallcull16) : levier VISUEL strictement arme, OFF
     * par defaut. Meme patron que frustumcull_on (presence = ON) :
     * sentinelle LocalState\smallcull_on (fichier vide ou tout contenu ;
     * presence seule compte) lue au boot, POSE PS3BASE_SMALLCULL=16 avant
     * ps3base_main (le renderer garde sa cache static au premier draw, env
     * seul). Kill-switch : retirer la sentinelle ET ne pas poser
     * PS3BASE_SMALLCULL=16 (toute autre valeur, 0 inclus, = OFF strict).
     * La sentinelle presence POSE elle-meme PS3BASE_SMALLCULL=16 (jamais une
     * autre valeur) avant ps3base_main.
     * L'ancienne sentinelle VALEUR LocalState\smallcull (perf/smallcull,
     * seuil 0/16/32 via PS3BASE_SMALLCULL_MAX_VERTS) n'arme PLUS rien dans
     * ce build : elle est lue a titre diagnostique seulement (journal
     * legacy=...), pour qu'un operateur qui l'a laissee ne croie pas le
     * levier arme. Seule PS3BASE_SMALLCULL numeriquement egale a 16 arme
     * (meme regle dans le renderer : 0/32/absent/non-numerique = OFF strict,
     * jamais 32/64).
     * Journal a chaque boot (say() -> gowa.log, shell logger) :
     *   smallcull: sentinel=found|absent env=<valeur lue|absent> mode=ON|OFF legacy=<ancienne valeur smallcull|absent>
     * La chaine ASCII "smallcull_on" est posee a cote du litteral large
     * (cf. le jeton ci-dessous) pour la preuve binaire des pre-controles :
     * xbox-hist-verify.py et dll-preflight.py cherchent les deux encodages,
     * et le litteral large seul ne laisse qu'un comptage UTF-16LE.
     * Les compteurs renderer restent LOG_INFO("smallcull", ...) dans
     * ps3base.log (`smallcull: tested=… skipped=… skipped_us=… threshold=…
     * draws=…`), emeises seulement quand arme (OFF strict = zero ligne). */
    {
        /* Jeton ASCII pour la preuve binaire (voir commentaire ci-dessus) :
         * passe a say() pour survivre a l'optimisation (un litteral mort
         * serait elimine par le compilateur et ne laisserait que l'UTF-16). */
        say("runtime: smallcull_on presence sentinel (PS3BASE_SMALLCULL=16 when present)");
        bool sc_sentinel = false;
        if (writable_dir) {
            wchar_t sc[1024];
            swprintf(sc, 1024, L"%ls\\smallcull_on", writable_dir);
            void* h = CreateFileW(sc, 0x80000000, 3, nullptr, 3, 0x80, nullptr);
            if (h && h != (void*)-1) { CloseHandle(h); sc_sentinel = true; }
        }
        const char* sc_env = std::getenv("PS3BASE_SMALLCULL");
        /* Meme regle que le renderer : seule la valeur exactement 16 arme. */
        const bool sc_env_on = sc_env && *sc_env &&
            std::strcmp(sc_env, "16") == 0;
        if (sc_sentinel && !sc_env_on) {
            SetEnvironmentVariableW(L"PS3BASE_SMALLCULL", L"16");
            _putenv_s("PS3BASE_SMALLCULL", "16");
            const char* now = std::getenv("PS3BASE_SMALLCULL");
            sc_env = now ? now : "16";
        } else if (!sc_env) {
            sc_env = "absent";
        }
        /* Diagnostic legacy : ancienne sentinelle valeur `smallcull`. */
        char legacy_buf[32] = "absent";
        if (writable_dir) {
            wchar_t sf2[1024];
            swprintf(sf2, 1024, L"%ls\\smallcull", writable_dir);
            void* h = CreateFileW(sf2, 0x80000000 /* GENERIC_READ */, 3 /* share read|write */, nullptr,
                                  3 /* OPEN_EXISTING */, 0x80 /* NORMAL */, nullptr);
            if (h && h != (void*)-1) {
                char txt[32] = {};
                unsigned long got = 0;
                const bool read_ok = ReadFile(h, txt, sizeof txt - 1, &got, nullptr) != 0;
                CloseHandle(h);
                unsigned long v = 0;
                bool any_digit = false;
                for (unsigned long i = 0; read_ok && i < got; ++i) {
                    if (txt[i] < '0' || txt[i] > '9') {
                        if (any_digit) break;
                        continue;
                    }
                    any_digit = true;
                    v = v * 10 + static_cast<unsigned long>(txt[i] - '0');
                    if (v > 1000000ul) v = 1000000ul;
                }
                if (any_digit) std::snprintf(legacy_buf, sizeof legacy_buf, "%lu", v);
                else std::snprintf(legacy_buf, sizeof legacy_buf, "unreadable");
            }
        }
        char scmsg[256];
        std::snprintf(scmsg, sizeof scmsg, "smallcull: sentinel=%s env=%s mode=%s legacy=%s",
                      sc_sentinel ? "found" : "absent", sc_env,
                      (sc_sentinel || sc_env_on) ? "ON" : "OFF", legacy_buf);
        say(scmsg);
    }
    /* 0.8.117.0: GOWA_PROFILE_FIFO retire (mesure 0.8.116 lue). */
    SetEnvironmentVariableW(L"PS3BASE_LOG", L"info");
    _putenv_s("PS3BASE_LOG", "info");
    /* the magenta self-test is over: the game draws now */
    /* per-draw logging is OFF: measured on the console, a run with it on
     * produced 119 000 log lines in 35 s and only ONE frame flip and THREE
     * mirror draws -- the logging itself was throttling the guest. */
    SetEnvironmentVariableW(L"PS3BASE_SKIP_LOG", L"1");
    _putenv_s("PS3BASE_SKIP_LOG", "1");
    if (!GetEnvironmentVariableW(L"PS3BASE_SKIP_LOG", nullptr, 0)) {
        SetEnvironmentVariableW(L"PS3BASE_SKIP_LOG", L"1");
        _putenv_s("PS3BASE_SKIP_LOG", "1");
    }
    if (!GetEnvironmentVariableW(L"GOWA_TRACE_AT", nullptr, 0)) {
        SetEnvironmentVariableW(L"GOWA_TRACE_AT", L"20");
        _putenv_s("GOWA_TRACE_AT", "20");
    }
    // The runtime only brings its wgpu backend up when asked; on this host it is
    // the ONLY renderer (there is no Vulkan in an app container), and the panel
    // was handed over above.
    if (!GetEnvironmentVariableW(L"PS3BASE_WGPU", nullptr, 0)) {
        SetEnvironmentVariableW(L"PS3BASE_WGPU", L"1");
        _putenv_s("PS3BASE_WGPU", "1");
    }
    if (!GetEnvironmentVariableW(L"PS3BASE_WGPU_BACKEND", nullptr, 0)) {
        SetEnvironmentVariableW(L"PS3BASE_WGPU_BACKEND", L"d3d12");
        _putenv_s("PS3BASE_WGPU_BACKEND", "d3d12");
    }
    // Frame dump: reads guest memory directly, so it works headless. One frame
    // every 400 flips is about one every 10 s at 40 fps.
    if (!GetEnvironmentVariableW(L"PS3BASE_DUMP_FRAMES", nullptr, 0)) {
        if (writable_dir) {
            set_env(L"PS3BASE_FRAME_DIR", writable_dir, L"frames");
            set_env_crt("PS3BASE_FRAME_DIR", writable_dir, L"frames");
        }
        SetEnvironmentVariableW(L"PS3BASE_DUMP_FRAMES", L"400");
        _putenv_s("PS3BASE_DUMP_FRAMES", "400");
    }
    // Thread placement pins guest threads to core ids read from the host; inside
    // an app container the usable cores are a subset, and pinning to a core the
    // container does not own starves the thread. Measure with it off first.
    /* GOWA_PLACE forced off: pinning guest threads to cores the UWP container does
     * not own starved the guest -- measured 2026-12-08 as "draw 0k/s", and again
     * tonight. Not conditional any more: an inherited value must not win. */
    {
        SetEnvironmentVariableW(L"GOWA_PLACE", L"off");
        _putenv_s("GOWA_PLACE", "off");   /* _putenv_s: getenv must see it too */
        const char* eff = std::getenv("GOWA_PLACE");
        char pl[96];
        std::snprintf(pl, sizeof pl, "runtime: GOWA_PLACE forced off (effective %s)", eff ? eff : "(null)");
        say(pl);
    }

    const char* argv[] = {"ps3base", "--no-launcher", nullptr};
    int rc = ps3base_main(2, const_cast<char**>(argv));

    snprintf(line, sizeof line, "runtime: ps3base_main returned %d", rc);
    say(line);
    return rc;
}

#endif  // PS3BASE_UWP

/* the self-test export was dropped: run_self_test() is not in the UWP link set. */
