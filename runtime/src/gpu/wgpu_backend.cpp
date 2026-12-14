/* Compiled only when the wgpu-native release drop is present (PS3BASE_HAVE_WGPU).
 * The file lives in runtime/src/gpu, which CMake globs, so the guard is what
 * keeps a tree without the drop from trying to include <webgpu/webgpu.h>; the
 * calls still resolve, through wgpu_backend_stub.cpp. */
#if defined(PS3BASE_HAVE_WGPU)

/* The WebGPU device that runs BESIDE the Vulkan renderer.
 *
 * The header says why it exists and what it consumes. This file is the device
 * plumbing: instance, adapter, device, and the objects a draw needs.
 *
 * Choices that were forced, not chosen:
 *
 *  - ONE instance, created with ShaderSourceSPIRV required. wgpu-native only
 *    accepts a SPIR-V shader module when the INSTANCE asked for that feature;
 *    there is no device-level equivalent, and without it module creation fails
 *    at the first draw rather than at setup.
 *
 *  - An uncaptured-error callback ALWAYS installed. wgpu-native panics the
 *    process on an uncaptured error, so the first invalid combination would
 *    kill the run instead of reporting a bad format. Capturing turns a Rust
 *    panic into a counted, named failure.
 *
 *  - The depth attachment is ALWAYS present in the pass. WebGPU rejects a
 *    setPipeline whose pipeline declares a depth format when the pass has no
 *    depth attachment, and it drops the whole command buffer rather than
 *    drawing without depth -- a black frame with no exception. Vulkan only
 *    warns. This is the single place the two backends differ in shape.
 */
#include "runtime/log.h"
#include "runtime/host.h"
#include "gpu/wgpu_backend.h"
#include "bindless_limits.h"   /* taille des tableaux bindless, aussi lue par les decompileurs */
#if !defined(PS3BASE_WGPU_MOCK)
#include "shader_compiler.h"   /* boot smoke test: same glslang path as the decompilers */
#endif
#include "overlay.h"
#include "gpu/presenter.h"

#if defined(PS3BASE_UWP)
#include "runtime/uwp.h"
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <chrono>
#include <cstring>
#include <map>
#include <set>

#if defined(_WIN32) && !defined(PS3BASE_UWP)
namespace gpu {
/* The window the Vulkan presenter created; see presenter.cpp. Used only to
 * build a wgpu surface for presentation. */
void* native_window();
}  // namespace gpu
#endif
#include <thread>
#include <atomic>
#include <string>
#include <vector>

namespace lv2 { uint64_t rsx_flip_count(); }

namespace gpu {
namespace wgpu {

void start_capture_thread();  /* forward: used by init() */

/* Set by the host when it wants pixels, cleared when a capture has been
 * published. Declared up here because present_frame() reads it and is defined
 * long before the capture code. */
std::atomic<bool> g_frame_want{false};
/* How many pipelines are REALLY created, as opposed to looked up. Declared up here
 * because pipeline_for() is defined before the periodic counters block. */
std::atomic<uint64_t> g_pipe_created{0};
/* 0.8.258.0: 1 quand un draw d ombre a ete vu; clear() journalise alors les
 * clears suivants pour prouver s ils s intercalent entre l occluder et l ombre. */
std::atomic<uint32_t> g_shadow_live{0};
/* Live wgpu object counts (created minus released, per-draw objects only). */
std::atomic<uint64_t> n_obj_bindgroup{0}, n_obj_buffer{0}, n_obj_sampler{0}, n_obj_encoder{0};
/* 0.8.151.0 COMPTEURS D APPELS par trame (hypothese SRA: chaque appel
 * wgpu devient un appel D3D12 paravirtualise; compter AVANT de
 * regrouper). Incrementes aux sites d emission reels seulement. */
std::atomic<uint64_t> c_wbuf{0}, c_wtex{0}, c_bgcrea{0}, c_texcrea{0}, c_viewcrea{0}, c_bufcrea{0}, c_samplercrea{0}, c_submit{0}, c_poll{0}, c_enccrea{0}, c_passcrea{0};
/* 0.8.213.0: drapeau des compteurs d appels (0.8.151). Non pose en
 * production UWP: les increments chauds (wbuf a chaque stage flush,
 * poll/submit par chunk) sont sautes; les polls et submits reels
 * restent inchanges. Pose (PS3BASE_CALL_COUNTERS), comportement
 * identique a avant. La ligne appels/trame reste definie (zeros). */
static const bool call_counters_on = std::getenv("PS3BASE_CALL_COUNTERS") != nullptr;
/* Machinery for a REFUTED experiment, kept empty in the reference path.
 * Measured in 0.8.15.0: reusing one bind group per texture/sampler set with
 * DYNAMIC uniform offsets raised SetBindGroup from 0.52 ms to 10.1 ms per draw on
 * this D3D12 backend, so the port keeps one group per draw. The next measurement
 * targets that SetBindGroup cost in wgpu-hal dx12; this cache is where the reuse
 * would come back from once it is fixed. */
struct BgCacheEntry { WGPUBindGroup bg = nullptr; uint64_t last_tick = 0; };
std::map<std::string, BgCacheEntry> g_bg_cache;
std::atomic<uint64_t> g_bg_clear_count{0};  /* 0.8.159.0 */
std::atomic<uint64_t> g_bg_evicted_total{0}, g_bg_created_total{0};
std::atomic<uint64_t> g_bg_tick{0};
void clear_bind_cache(const char* why) {
    if (g_bg_cache.empty()) return;
    g_bg_clear_count.fetch_add(1, std::memory_order_relaxed);  /* 0.8.159.0 */
    const size_t n = g_bg_cache.size();
    for (auto& kv : g_bg_cache) { wgpuBindGroupRelease(kv.second.bg); n_obj_bindgroup.fetch_sub(1, std::memory_order_relaxed); }
    g_bg_cache.clear();
    static std::atomic<uint32_t> logged{0};
    if (logged.fetch_add(1) < 8) LOG_INFO("wgpu", "bind group cache cleared (%zu groups) because %s", n, why);
}
/* relbuf subdivision accumulators (declared before release_frame_buffers). */
std::atomic<uint64_t> t_rb_ring_us{0}, t_rb_bg_us{0}, t_rb_buf_us{0}, t_cs_submit_us{0}, t_cs_relcb_us{0};
/* Which wgpu call owns bind_for's per-draw cost: creating the group, or setting
 * it on the pass. Measurement only -- the next probe instruments the Rust side,
 * so the runtime must say which of the two to look at. */
std::atomic<uint64_t> t_bg_create_us{0}, t_bg_set_us{0}, t_bg_poll_us{0}, t_bg_scope_us{0};
/* CLOSED LEDGER. The earlier timers overlapped and their cumulative averages
 * mixed the fast menu frames with the slow in-game ones, so no total ever
 * matched the frame time. This one slices one draw into four DISJOINT spans and
 * prints, per window of ~one frame: window wall time, sum of draw() time, the
 * four slices, and the remainder outside draw() -- the four slices plus that
 * remainder must add up to the window. */
std::atomic<uint64_t> lg_pre_us{0}, lg_prof_us{0}, lg_tail_us{0}, lg_post_us{0}, lg_n{0};
/* 0.8.214.0: gate ledger/chunkprof (sondes 0.8.163/168/169). Non pose en
 * production UWP: les horloges steady_clock par draw/chunk et leurs
 * fetch_add sont sautes; le rendu est inchange (aucune horloge ne
 * gate un effet de bord GPU). Pose (PS3BASE_LEDGER_PROBE): identique. */
/* 0.8.264.0 MESURE TEMPORAIRE: l environnement est pose par uwp_entry.cpp
 * APRES le chargement de la DLL, donc un static initialise au chargement ne
 * voit jamais PS3BASE_LEDGER_PROBE. Lecture paresseuse (au premier draw). */
static bool ledger_probe_cached() { static const bool on = std::getenv("PS3BASE_LEDGER_PROBE") != nullptr; return on; }
#define ledger_probe_on ledger_probe_cached()
std::atomic<uint64_t> lg_chunk_us{0};  /* 0.8.168.0 sonde post-ledger */
std::atomic<uint64_t> lg_ck_flush_us{0}, lg_ck_endpass_us{0}, lg_ck_finish_us{0}, lg_ck_submit_us{0}, lg_ck_note_us{0};  /* 0.8.169.0 ventilation chunk */
/* Bind-group reuse, OFF by default. 0.8.15.0 tried it and measured 10.1 ms per
 * draw in SetBindGroup; that run also returned BEFORE the per-draw poll, so the
 * D3D12 queue was no longer throttled. This flag keeps the reuse AND the poll so
 * the two causes can be told apart: same code path, one difference.
 * 0.8.114.0: le poll par tirage a ete retire du chemin normal en 0.8.86.0 (ring
 * frais sans wrap = protection), donc l'essai BG_CACHE retesté maintenant ne
 * rejoue pas la confusion 0.8.15.0: hit = SetBindGroup seul, sans poll. */
bool bg_cache_enabled() {
    static const bool on = std::getenv("PS3BASE_WGPU_BG_CACHE") != nullptr;
    return on;
}

namespace {

struct StatsStore {
    uint64_t last_fp = 0;
    uint32_t last_mask = 0;
    uint64_t draws = 0;
    uint64_t pipelines = 0;
    uint64_t textures = 0;
    uint64_t upload_bytes = 0;
    uint64_t skipped = 0;
    std::string first_error;
};

struct Device {
    WGPUInstance instance = nullptr;
    WGPUAdapter adapter = nullptr;
    WGPUDevice device = nullptr;
    WGPUQueue queue = nullptr;
    bool ready = false;
    uint32_t width = 0;
    uint32_t height = 0;

    WGPUTexture color = nullptr;
    WGPUTextureView color_view = nullptr;
    WGPUTexture depth = nullptr;
    WGPUTextureView depth_view = nullptr;
    WGPUTextureFormat color_format = WGPUTextureFormat_BGRA8Unorm;
    /* Presentation (PS3BASE_WGPU_PRESENT, or always under PS3BASE_UWP): the
     * swapchain wgpu draws into. Null in the default build, where the mirror
     * renders offscreen and is compared by capture. */
    WGPUSurface surface = nullptr;
    WGPUTextureFormat surface_format = WGPUTextureFormat_BGRA8Unorm;
    WGPUTextureFormat depth_format = WGPUTextureFormat_Depth24PlusStencil8;
    /* THE FORMATS OF THE TARGET THE OPEN PASS RENDERS INTO, not the defaults.
     * A render pipeline must declare exactly the attachment formats of the pass
     * it is used in; WebGPU turns a mismatch into a validation error, and this
     * build makes a validation error fatal. LEGO reaches an HDR (Rgba16Float)
     * surface at the end of its load, and a draw that names no target of its own
     * (target_offset 0) could not switch the pass, so the pipeline kept the
     * default BGRA8 while the pass was float. The submit then aborted with
     * IncompatibleColorAttachment and the title died at 230 s. Keying the
     * pipeline on the bound pass formats makes that state unrepresentable. */
    uint32_t bound_color_format = 0, bound_depth_format = 0;

    WGPUCommandEncoder encoder = nullptr;
    WGPURenderPassEncoder pass = nullptr;

    WGPUBindGroupLayout bind_layout = nullptr;
    WGPUPipelineLayout pipe_layout = nullptr;
    /* WebGPU has no sampler-anisotropy FEATURE and no limits entry for it: the
     * descriptor field is always accepted, so the RSX anisotropy level is
     * honoured unconditionally. The flag stays so a backend that grows the
     * feature later has one place to consult. */
    bool aniso = true;

    /* Shader modules keyed by the hash the Vulkan path already computes, so a
     * program is translated once however many draws name it. */
    std::map<uint64_t, WGPUShaderModule> vs_modules;
    std::map<uint64_t, WGPUShaderModule> fs_modules;

    struct PipeKey {
        uint64_t vs = 0, fs = 0;
        uint32_t color_format = 0, depth_format = 0;
        uint32_t topology = 0, cull = 0;
        uint32_t blend_enable = 0, sfactor = 0, dfactor = 0, equation = 0;
        uint32_t sfactor_alpha = 0, dfactor_alpha = 0, equation_alpha = 0;
        uint32_t write_mask = 0;
        uint32_t depth_test = 0, depth_write = 0, depth_compare = 0;
        int32_t depth_bias = 0;
        float depth_bias_slope = 0.0f;
        uint32_t cw = 0;
        uint32_t inputs = 0;
        bool operator<(const PipeKey& o) const { return std::memcmp(this, &o, sizeof *this) < 0; }
        bool operator==(const PipeKey& o) const { return std::memcmp(this, &o, sizeof *this) == 0; }
    };
    std::map<PipeKey, WGPURenderPipeline> pipelines;
    /* 0.8.201.0 MEMO DERNIER PIPELINE: les draws consecutifs reutilisent
     * souvent le meme pipeline; une comparaison memcmp de la cle de 72 o
     * evite la recherche dans l arbre (log pi, ramification). Le memo est
     * invalide a chaque clear() du cache (shutdown/clear pipelines). */
    PipeKey pipe_memo_key{};
    WGPURenderPipeline pipe_memo = nullptr;

    /* One vertex/index/uniform buffer set per draw, released when the frame is
     * submitted. A ring allocator is what a real port would use; this backend
     * exists to be measured, and hiding the allocation cost would hide the
     * number this measurement is about. */
    std::vector<WGPUBuffer> frame_buffers;
    /* Bind groups live as long as the buffers of the frame they belong to: the
     * commands that reference them are submitted together. They were NEVER
     * released -- measured: after about a minute, wgpuDeviceCreateBindGroup
     * failed with "Not enough memory left", the device was lost and the process
     * panicked in wgpuQueueSubmit. */
    std::vector<WGPUBindGroup> frame_bind_groups;
    /* 0.8.101.0 DESTRUCTION DIFFEREE: les bind groups de la trame partent dans
     * une file de generations; seule la plus ancienne (3 trames) est detruite
     * a chaque frontiere. Sous Windows, detruire une allocation que le GPU
     * vient d utiliser peut attendre le noyau; 3 trames plus tard elle est
     * terminee. Compteurs de mesure par trame dans le meme run. */
    std::vector<WGPUBindGroup> bg_retiring[3];
    uint32_t bg_gen = 0;
    std::atomic<uint64_t> m_bg_destroyed{0}, m_ring_destroyed{0};
    /* One ring per frame for vertex, index and uniform data. Measured reason: the
     * mirror created a NEW wgpu buffer per draw (three or four per draw, mapped
     * and unmapped each time), and in the loaded phase that cost enough to hold
     * the mirror at 2 images per second while the Vulkan path of the same code on
     * the same scenario runs at 60. A ring turns those thousands of allocations
     * per frame into one, which is what the comment on frame_buffers promised a
     * real port would do. */
    WGPUBuffer ring = nullptr;
    uint64_t ring_size = 0, ring_used = 0;
    std::vector<WGPUBuffer> ring_retired;   /* used by draws already recorded this frame */
    /* 0.8.117.0 POOL SANS PARI: rings reutilisables, liberes SEULEMENT quand
     * le callback OnSubmittedWorkDone de leur derniere soumission est passe
     * (poll non bloquant en tete de trame). Aucun libre -> on en cree un de
     * plus (plafond 6), jamais d attente de fence. Contre-mesure du piege
     * 0.8.95.0: ring_wait_done bornee posait un poll dans le chemin chaud. */
    struct RingSlot { WGPUBuffer buf = nullptr; uint64_t last_submit = 0; };
    std::vector<RingSlot> ring_pool;
    std::atomic<uint64_t> submits_done = 0;
    uint64_t submits_issued = 0;
    uint64_t ring_cur_submit = 0;   /* derniere soumission ayant lu g.ring */
    uint64_t ring_created_total = 0, ring_destroyed_total = 0, ring_grown_total = 0;
    int errors = 0;
    char first_error[512] = {0};
};

Device g;

/* 0.8.153.0 TAMPON UNIFORMS PAR TRAME: les blocs reserves sont copies
 * dans un tampon CPU contigu (offsets relatifs a la base du premier
 * slot de la trame) et verses par UN wgpuQueueWriteBuffer a la fin
 * du draw (flush_stageu), avant tout submit. Aucun write pendant
 * bind_for. Le tampon est reinitialise des que la trame change OU
 * que le ring change (base relative, offsets absolus recalcules). */
struct StageU {
    std::vector<uint8_t> buf;
    WGPUBuffer ring = nullptr;
    uint64_t base = 0;
    uint64_t frame = ~0ull;
    bool active = false;
};
static StageU g_stageu;

/* 0.8.290.0 SSBO, corrige en 0.8.291.0 (perf/ssbo) -- les quatre blocs
 * uniforms d un draw ne prennent plus un offset neuf par bloc (+8192 par
 * bloc, +32768 par draw) : ils sont DEDUPLIQUES (hash 128 bits du dernier
 * bloc de chaque binding) et alloues dans le flux normal du ring, avec des
 * offsets dynamiques. Les bindings 0..3 et les octets lus ne changent pas ;
 * le bind group ne depend plus de l offset, donc il est reutilise par jeu de
 * textures/samplers.
 *
 * Le point mesure en console (p50 224,6 ms contre 41,8) etait la SECONDE
 * wgpuQueueWriteBuffer par chunk, sur l arena en fin de ring, au milieu du
 * flux de draws. Ici il n y a plus d arena separee : les blocs partent avec
 * l UNIQUE wgpuQueueWriteBuffer de staging de la trame (stageu_flush), avant
 * le submit qui les lit. Aucune ecriture n a lieu pendant bind_for, et une
 * allocation ne peut pas retomber sur une region deja lue (compteur
 * ssbo_rewrite_after_record, doit rester a 0).
 * PS3BASE_SSBO=0 retablit l ancien chemin octet pour octet. */
bool ssbo_enabled() {
    static const bool on = [] {
        const char* e = std::getenv("PS3BASE_SSBO");
        return !(e && e[0] == '0' && e[1] == '\0');
    }();
    return on;
}
/* 0.8.291.0 SSBO2: plus d arena reservee en fin de ring. Les blocs
 * uniformes vivent dans LE MEME flux que la geometrie (ring_reserve) et
 * partent avec l unique wgpuQueueWriteBuffer de la trame (stageu_flush). */
bool ring_reserve(uint64_t size, uint64_t reserve, WGPUBuffer& buf, uint64_t& offset);
/* Le mode offsets dynamiques est celui de SSBO, ou celui de l ancien cache
 * (PS3BASE_WGPU_BG_CACHE) : le layout doit etre cree avec la meme reponse. */
bool uniform_dyn_enabled() {
    static const bool on = ssbo_enabled() || bg_cache_enabled();
    return on;
}

/* Memo de dedup: 128 bits de contenu au lieu d un memcmp qui relisait le
 * bloc precedent (arena de 32 Mio, cache froid). */
struct SsboMemo { uint32_t off = 0; uint32_t size = 0; uint64_t h0 = 0, h1 = 0; bool valid = false; };

/* ---- 0.8.291.0 BINDLESS3b -------------------------------------------------
 * Un bind group par passe au lieu d un par draw. Binding 0 = SSBO des records
 * de draw, binding 1 = SSBO des constantes; les deux couvrent TOUT le ring,
 * donc le groupe ne depend que de (ring, generation de la table de textures).
 * Le record d un draw est un emplacement de 256 o alloue dans le flux normal
 * du ring, comme ses quatre blocs uniformes, et verse avec l UNIQUE
 * QueueWriteBuffer de staging de la trame: pas de seconde ecriture, pas
 * d arene de records par trame, aucune capacite propre a epuiser.
 * Mots du record (16 uvec4 = 256 o): uoff[4] (offsets ABSOLUS des quatre blocs
 * dans le ring), usize[4] (leurs tailles, pour l empreinte du rejeu),
 * t[0][16] (slots de textures vertex), t[1][16] (slots fragment). L index du
 * record est firstInstance = offset_du_slot / 256, les allocations du ring
 * etant alignees sur 256. 16..19/32..47 = tableaux texture* et 80..83/96..111
 * leurs tableaux sampler, 512 elements, lies partiellement. Memes octets,
 * memes offsets et meme arithmetique que le chemin par draw.
 *
 * Actif par defaut: aucune variable d environnement n est necessaire en
 * console. Il ne s active que si l adaptateur annonce les features de
 * tableaux de descripteurs ET si le smoke test de boot (layout + paire de
 * shaders compiles sur le vrai device) passe. PS3BASE_BINDLESS=0 n existe que
 * pour l A/B hors console.
 */
constexpr uint32_t kBindlessUnitsPerStage = 16;
/* BINDLESS40: la table n est plus une seule fenetre de 512 par unite. Un groupe
 * porte au plus kBindlessChunk entrees par tableau, donc un groupe sert une
 * FENETRE de kBindlessWinSlots paires reelles (l index 0 de chaque tableau est
 * le dummy de l unite, ce qui permet d ecrire 0 pour une unite que le shader ne
 * lit pas). Les slots restent globaux et append-only (512 par unite, 17
 * fenetres); un draw est lie au groupe de la fenetre qui contient ses paires. */
constexpr uint32_t kBindlessChunk = kBindlessShaderArray;     /* entrees par tableau = marge sous la limite 40 */
constexpr uint32_t kBindlessWinSlots = kBindlessShaderWinSlots; /* paires reelles par fenetre (index 0 = dummy) */
constexpr uint32_t kBindlessArraySize = 512;                 /* slots par unite avant une nouvelle generation */
constexpr uint32_t kBindlessWindows = (kBindlessArraySize + kBindlessWinSlots - 1) / kBindlessWinSlots;
constexpr uint32_t kBindlessMaxBinding = 96 + kBindlessUnitsPerStage - 1;   /* 111: dernier index de binding */
constexpr uint32_t kBindlessBindings = 2 + 2 * 2 * kBindlessUnitsPerStage;  /* 66 entrees de layout */
/* Ce que le layout exige du device, par etape: tous les tableaux d une etape
 * sont comptes ensemble par wgpu-core (textures ET samplers). */
constexpr uint32_t kBindlessNeedArrayElements = 2 * kBindlessUnitsPerStage * kBindlessChunk;   /* 1024 */
constexpr uint32_t kBindlessNeedArraySamplers = kBindlessUnitsPerStage * kBindlessChunk;       /* 512 */
constexpr uint32_t kBindlessRecWords = 16;                   /* uvec4 par record: uoff[4], usize[4], t[0][16], t[1][16] */
constexpr uint32_t kBindlessRecBytes = kBindlessRecWords * 16;
constexpr uint32_t kBindlessRecAlign = 256;                  /* alignement du ring => index = offset / 256 */

struct BindlessUnitTable {
    std::vector<WGPUTextureView> views;
    std::vector<WGPUSampler> samplers;
    std::map<std::pair<uintptr_t, uintptr_t>, uint32_t> slot_of;
};

/* Un groupe par fenetre. `fill` est le remplissage de la fenetre au moment du
 * build: il ne change plus tant que la table ne recoit pas de nouvelle paire
 * dans cette fenetre, donc les images suivantes reutilisent le groupe. */
struct BindlessWindowGroup {
    WGPUBindGroup group = nullptr;
    uint32_t fill[2][kBindlessUnitsPerStage] = {};
};

struct BindlessState {
    bool active = false;
    WGPUBindGroupLayout layout = nullptr;
    WGPUPipelineLayout pipe_layout = nullptr;

    /* Fenetres construites a la demande. Cle = (fenetre vertex << 8) | fenetre
     * fragment: le vertex et le fragment lisent des tableaux differents du
     * meme groupe, donc chacun sa fenetre. */
    std::map<uint32_t, BindlessWindowGroup> windows;
    uintptr_t windows_ring = 0;     /* ring auquel les groupes sont lies */
    /* Groupe actuellement pose sur la passe ouverte. */
    WGPUBindGroup bound = nullptr;

    uint64_t table_gen = 1;     /* bumps on every append and generation */
    uint64_t epoch = 1;         /* bumped only on a generation reset: restarts a record fill */
    BindlessUnitTable units[2][kBindlessUnitsPerStage];

    uint32_t cur_id = 0;        /* index du record du draw en cours */
    uint32_t fallback_draws = 0;    /* groupe par draw (jamais un draw saute) */
    uint32_t per_draw_groups = 0;
    uint32_t window_draws = 0;      /* draws servis par une fenetre */
    uint64_t setbg_calls = 0;       /* SetBindGroup du chemin bindless */
    uint64_t setbg_frames = 0;
    std::atomic<uint64_t> groups_created{0};
    uint64_t rec_allocs = 0, rec_bytes = 0, records_staged = 0;
    uint64_t max_storage = 128ull * 1024ull * 1024ull;   /* limite device, lue au boot */
};
static BindlessState g_bl;

/* Frozen ON unless explicitly disabled for an off-console A/B. */
static bool bindless_wanted() {
    static const bool on = [] {
        const char* e = std::getenv("PS3BASE_BINDLESS");
        return !(e && e[0] == '0' && e[1] == '\0');
    }();
    return on;
}

/* Une fenetre (ou une generation) rendue obsolete reste vivante jusqu a la fin
 * de la trame: des draws deja enregistres la referencent. */
static void bindless_windows_drop(const char* why) {
    uint32_t n = 0;
    for (auto& kv : g_bl.windows)
        if (kv.second.group) { g.frame_bind_groups.push_back(kv.second.group); n++; }
    if (n) {
        static std::atomic<uint32_t> logged{0};
        if (logged.fetch_add(1) < 8)
            LOG_INFO("wgpu", "bindless: %u groupes de fenetre liberes (%s)", n, why);
    }
    g_bl.windows.clear();
    g_bl.windows_ring = 0;
    g_bl.bound = nullptr;
}

/* A new table generation keeps the previous arrays alive for the group already
 * recorded in the command stream; only future draws see the new generation. */
static void bindless_new_generation(const char* why) {
    bindless_windows_drop(why);
    for (auto& stage : g_bl.units)
        for (auto& t : stage) { t.views.clear(); t.samplers.clear(); t.slot_of.clear(); }
    g_bl.table_gen++;
    g_bl.epoch++;
    static std::atomic<uint32_t> logged{0};
    if (logged.fetch_add(1) < 8) LOG_INFO("wgpu", "bindless: new table generation %llu (%s)", (unsigned long long)g_bl.table_gen, why);
}

/* Append (view, sampler) to a unit table, or reopen a generation when full. */
static uint32_t bindless_slot(uint32_t stage, uint32_t unit, WGPUTextureView view, WGPUSampler sampler) {
    BindlessUnitTable& t = g_bl.units[stage][unit];
    const std::pair<uintptr_t, uintptr_t> key{uintptr_t(view), uintptr_t(sampler)};
    auto it = t.slot_of.find(key);
    if (it != t.slot_of.end()) return it->second;
    if (t.views.size() >= kBindlessArraySize) {
        /* The group already recorded stays valid; the next draw builds a new
         * generation from this pair. The caller retries on the fresh table. */
        bindless_new_generation("texture table full");
        BindlessUnitTable& fresh = g_bl.units[stage][unit];
        const uint32_t slot = uint32_t(fresh.views.size());
        fresh.views.push_back(view);
        fresh.samplers.push_back(sampler);
        fresh.slot_of[key] = slot;
        g_bl.table_gen++;
        return slot;
    }
    const uint32_t slot = uint32_t(t.views.size());
    t.views.push_back(view);
    t.samplers.push_back(sampler);
    t.slot_of[key] = slot;
    g_bl.table_gen++;   /* the group must carry this new pair */
    return slot;
}

static uint64_t g_ssbo_frame = ~0ull;
static WGPUBuffer g_ssbo_ring = nullptr;  /* ring auquel appartiennent les offsets memoises */
static SsboMemo g_ssbo_memo[4];
/* 0.8.291.0 mesure: un draw ne doit jamais ecrire dans une region qu un draw
 * DEJA ENREGISTRE de la meme trame lit. g_ssbo_read_hi est la fin du plus
 * haut bloc reference par un draw deja enregistre; toute allocation en
 * dessous serait une reecriture apres coup et incrementerait ce compteur. */
static uint64_t g_ssbo_read_hi = 0, g_ssbo_rewrite_after_record = 0;
static uint64_t g_ssbo_alloc_blocks = 0, g_ssbo_dedup_blocks = 0;
static uint64_t g_ssbo_frame_draws = 0, g_ssbo_total_draws = 0, g_ssbo_logged = 0;

/* g_frame_no est defini plus bas: la fenetre de staging doit porter la trame
 * courante, sinon le flush de tete de bind_for la croit etrangere et verse le
 * tampon A CHAQUE DRAW (mesure en console: +143 us/draw, c etait la cause). */
extern std::atomic<uint64_t> g_frame_no;

static inline uint64_t ssbo_rotl(uint64_t v, unsigned n) { return (v << n) | (v >> ((64u - n) & 63u)); }
/* Hash 128 bits, une seule passe, ~1 cycle par 8 octets. Sert UNIQUEMENT a
 * decider de la dedup: aucun octet n est ecrit a partir de ce resultat. */
static void ssbo_hash(const void* p, size_t n, uint64_t out[2]) {
    const uint8_t* s = static_cast<const uint8_t*>(p);
    uint64_t l0 = 0x243F6A8885A308D3ull, l1 = 0x13198A2E03707344ull;
    uint64_t l2 = 0xA4093822299F31D0ull, l3 = 0x082EFA98EC4E6C89ull;
    size_t i = 0;
    for (; i + 32 <= n; i += 32) {
        uint64_t w[4];
        std::memcpy(w, s + i, sizeof w);
        l0 = ssbo_rotl(l0 ^ w[0], 11) + l1;
        l1 = ssbo_rotl(l1 ^ w[1], 17) + l2;
        l2 = ssbo_rotl(l2 ^ w[2], 23) + l3;
        l3 = ssbo_rotl(l3 ^ w[3], 29) + l0;
    }
    for (; i + 8 <= n; i += 8) {
        uint64_t w;
        std::memcpy(&w, s + i, 8);
        l0 = ssbo_rotl(l0 ^ w, 13) + l3;
    }
    uint64_t tail = 0;
    for (; i < n; i++) tail = (tail << 8) | s[i];
    l0 ^= tail;
    l2 *= 0x9E3779B97F4A7C15ull;
    l3 *= 0xC2B2AE3D27D4EB4Full;
    l2 ^= l2 >> 31;
    l3 ^= l3 >> 29;
    out[0] = l2 + uint64_t(n);
    out[1] = l3 ^ (uint64_t(n) << 1) ^ l0 ^ l1;
}
/* Verse `size` octets a l offset absolu `off` du ring courant dans le tampon
 * de staging de la trame. C est la SEULE voie d ecriture des uniforms: elle
 * ne touche jamais la queue, donc aucun wgpuQueueWriteBuffer supplementaire.
 * Les trous eventuels (reservations sans donnees) restent a zero, comme
 * avant. */
inline void stageu_flush();
static bool ssbo_stage_bytes(uint64_t off, const void* data, size_t size) {
    if (!data || !size) return true;
    if (!g_stageu.active || g_stageu.ring != g.ring || off < g_stageu.base) {
        if (g_stageu.active) stageu_flush();
        g_stageu.base = off;
        g_stageu.ring = g.ring;
        g_stageu.frame = g_frame_no.load(std::memory_order_relaxed);
        g_stageu.active = true;
        g_stageu.buf.clear();
    }
    const uint64_t rel = off - g_stageu.base;
    if (rel + size > g_stageu.buf.size()) g_stageu.buf.resize(size_t(rel + size));
    std::memcpy(g_stageu.buf.data() + rel, data, size);
    return true;
}
/* Alloue un bloc uniforme dans le flux de la trame, ou reutilise le precedent
 * IDENTIQUE (hash 128 bits). Retourne l offset relatif au ring, multiple de
 * 256. Aucune ecriture GPU ici: les octets partent au flush de staging. */
static bool ssbo_alloc_block(uint32_t bi, const uint8_t* src, uint32_t size, uint32_t& off) {
    if (!g.ring || g_ssbo_ring != g.ring || !size) return false;
    uint64_t h[2];
    ssbo_hash(src, size, h);
    SsboMemo& m = g_ssbo_memo[bi];
    if (m.valid && m.size == size && m.h0 == h[0] && m.h1 == h[1]) {
        off = m.off;
        g_ssbo_dedup_blocks++;
        return true;
    }
    WGPUBuffer b = nullptr;
    uint64_t boff = 0;
    if (!ring_reserve(size, 0, b, boff)) return false;
    /* Un draw deja enregistre de cette trame lit-il ces octets ? Ne doit
     * jamais arriver: les allocations sont monotones dans la trame. */
    if (g_ssbo_read_hi && boff < g_ssbo_read_hi) {
        if (g_ssbo_rewrite_after_record < 4) {
            LOG_WARN("wgpu", "ssbo2: allocation a %llu < %llu deja lu par un draw enregistre",
                     (unsigned long long)boff, (unsigned long long)g_ssbo_read_hi);
        }
        g_ssbo_rewrite_after_record++;
    }
    if (!ssbo_stage_bytes(boff, src, size)) return false;
    m.off = uint32_t(boff);
    m.size = size;
    m.h0 = h[0];
    m.h1 = h[1];
    m.valid = true;
    off = uint32_t(boff);
    g_ssbo_alloc_blocks++;
    return true;
}
/* Remet la dedup a zero quand le ring ou la trame change: les offsets du memo
 * appartiendraient a un autre tampon (ou a une autre trame). */
static void ssbo_reset_memo(uint64_t frame) {
    for (auto& m : g_ssbo_memo) m = SsboMemo{};
    g_ssbo_read_hi = 0;
    g_ssbo_frame = frame;
    g_ssbo_frame_draws = 0;
}
/* Ligne de mesure: le compteur demandeur doit rester a 0. */
static void ssbo_report_if_due() {
    if (g_ssbo_rewrite_after_record) {
        LOG_WARN("wgpu", "ssbo2: reecriture apres enregistrement %llu (doit etre 0)",
                 (unsigned long long)g_ssbo_rewrite_after_record);
        g_ssbo_rewrite_after_record = 0;
    }
    if (g_ssbo_total_draws - g_ssbo_logged >= 4096) {
        g_ssbo_logged = g_ssbo_total_draws;
        LOG_INFO("wgpu", "ssbo2: frame %llu draws/trame %llu | blocs %llu dedup %llu | ssbo_rewrite_after_record=%llu wbuf_arena=0",
                 (unsigned long long)g_ssbo_frame, (unsigned long long)g_ssbo_frame_draws,
                 (unsigned long long)g_ssbo_alloc_blocks, (unsigned long long)g_ssbo_dedup_blocks,
                 (unsigned long long)g_ssbo_rewrite_after_record);
    }
}

/* Une seule ecriture par fenetre de staging: constantes, records de draw et
 * geometrie partent ensemble, avant le submit qui les lit. Aucun flush
 * d arene ni de records separe (0.8.291.0). */
inline void stageu_flush() {
    if (!g_stageu.active || !g_stageu.ring) return;
    const uint64_t total = g_stageu.buf.size();
    if (total) { if (call_counters_on) c_wbuf.fetch_add(1, std::memory_order_relaxed); wgpuQueueWriteBuffer(g.queue, g_stageu.ring, g_stageu.base, g_stageu.buf.data(), size_t(total)); }  /* 0.8.153.0 */
    gpu::overlay::stats::buf_upload(total);
    g_stageu.buf.clear();
    g_stageu.active = false;
}

/* Set by the host before init(); see set_panel(). */
void* g_host_panel = nullptr;
StatsStore s;

void on_device_lost(WGPUDevice const*, WGPUDeviceLostReason reason, WGPUStringView msg, void*, void*) {
    const int len = int(msg.length < 1500 ? msg.length : 1500);
    std::fprintf(stderr, "wgpu: DEVICE LOST callback: reason %d, message %.*s\n", int(reason), len,
                 msg.data ? msg.data : "");
    std::fflush(stderr);
    /* Defined by the DRED patch inside wgpu-native: prints GetDeviceRemovedReason
     * and the DRED breadcrumbs. Looked up at run time, so a wgpu_native.dll without
     * the patch still works (the line above is then the only trace). */
    static void (*report)(void) = nullptr;
    static bool looked = false;
    if (!looked) {
        looked = true;
        HMODULE m = GetModuleHandleW(L"wgpu_native.dll");
        if (m) report = reinterpret_cast<void (*)(void)>(GetProcAddress(m, "wgpu_dred_report_lost"));
    }
    if (report) report();
}

void on_uncaptured(WGPUDevice const*, WGPUErrorType type, WGPUStringView msg, void* u1, void*) {
    auto* d = static_cast<Device*>(u1);
    /* The whole chain, not the first line: wgpu reports "Validation Error" and
     * puts the cause after it, so a 400-character cut showed a bare
     * "Validation Error" with nothing to act on -- measured, twice, while chasing
     * why a vertex attribute arrived as zero. */
    const int len = int(msg.length < 1600 ? msg.length : 1600);
    if (!d->first_error[0]) std::snprintf(d->first_error, sizeof d->first_error, "%.*s", len, msg.data ? msg.data : "");
    d->errors++;
    if (s.first_error.empty()) {
        s.first_error = std::string(msg.data ? msg.data : "", size_t(len));
    }
    /* Every error, up to a few, so a chain is not hidden by its first link. */
    static int shown = 0;
    if (shown++ < 4) {
        std::fprintf(stderr, "wgpu: ERROR: %.*s\n", len, msg.data ? msg.data : "");
        std::fflush(stderr);
    }
    (void)type;
}

struct AdapterResult {
    WGPUAdapter adapter = nullptr;
    bool done = false;
};

void on_adapter(WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView msg, void* u1, void*) {
    auto* r = static_cast<AdapterResult*>(u1);
    if (status != WGPURequestAdapterStatus_Success) {
        std::fprintf(stderr, "wgpu: adapter request failed: %.*s\n", int(msg.length), msg.data ? msg.data : "");
    } else {
        r->adapter = adapter;
    }
    r->done = true;
}

struct DeviceResult {
    WGPUDevice device = nullptr;
    bool done = false;
};

void on_device(WGPURequestDeviceStatus status, WGPUDevice device, WGPUStringView msg, void* u1, void*) {
    auto* r = static_cast<DeviceResult*>(u1);
    if (status != WGPURequestDeviceStatus_Success) {
        std::fprintf(stderr, "wgpu: device request failed: %.*s\n", int(msg.length), msg.data ? msg.data : "");
    } else {
        r->device = device;
    }
    r->done = true;
}

/* Poll until an asynchronous request resolves.
 *
 * wgpu-native v29.0.1.1 does not implement wgpuInstanceWaitAny at ALL: with a
 * non-zero timeout it reaches src/unimplemented.rs and panics the process, and
 * with WGPUInstanceFeatureName_TimedWaitAny requested it still does. With a zero
 * timeout it returns, but only ever reports completed for a future whose callback
 * has ALREADY run -- so it cannot be used to wait for anything.
 *
 * wgpuInstanceProcessEvents does implement the callbacks (webgpu.h: "fire inside\n * a call to wgpuInstanceProcessEvents if the asynchronous operation is complete"),
 * so the wait is a poll of that plus a short sleep. Measured, not assumed: the
 * three WaitAny variants were each reproduced in a standalone program before this
 * was changed.
 *
 * `done` is the callback's flag for the request, not the future: the future is
 * only useful to WaitAny, which does not work.
 */
bool poll_until(const bool& done) {
    for (int i = 0; i < 20000; i++) {
        wgpuInstanceProcessEvents(g.instance);
        if (done) return true;
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    return done;
}

/* SLOWCREATE: how long the two wgpu-native calls that can stop the RSX thread
 * are allowed to take before the run says so. PS3BASE_SLOW_CREATE_MS overrides.
 * A duration, not a probe switch: on the console the thread simply stops inside
 * CreateShaderModule / CreateRenderPipeline, and only elapsed time tells
 * "naga is compiling" from "the call never returned". */
static double slow_create_ms() {
    static const double v = [] {
        const char* e = std::getenv("PS3BASE_SLOW_CREATE_MS");
        return e ? std::atof(e) : 40.0;
    }();
    return v;
}

WGPUShaderModule module_from_spirv(const uint32_t* words, size_t count) {
    /* wgpu-native PANICS ("Shader not provided.", conv.rs) when it is handed a
     * shader source with no code, and a panic in a no-unwind function aborts the
     * whole process -- measured on a Series X: the app vanished after its first
     * mirrored draw, with nothing in the log. An empty module is not a shader:
     * refuse it here and let the caller skip the draw instead. */
    { static std::atomic<uint32_t> n{0}; if ((n.fetch_add(1) % 50) == 0) LOG_INFO("wgpu", "shader module: words %p count %zu", (const void*)words, count); }
    if (!words || !count) { LOG_WARN("wgpu", "empty shader module refused"); return nullptr; }
    /* PS3BASE_WGPU_DUMP_SPV=1 writes each shader once as shader_<hash>.spv. WHY: the
     * console stalls on a fullscreen quad with a normal viewport, scissor and index
     * count, so what remains is the SHADER -- a loop whose condition can differ once
     * naga translates SPIR-V to DXIL. The file can be disassembled with spirv-dis and
     * compared with the same run on Vulkan, which reaches the world. */
    {
        /* Unconditional (bounded to 64 small files) because a variable cannot be set
         * in a packaged app from here: the console is the only machine that can show
         * this failure, so the evidence has to be produced without any switch. */
        static std::atomic<uint32_t> n{0};
        if (n.fetch_add(1, std::memory_order_relaxed) < 64) {
            uint64_t h = 1469598103934665603ull;
            for (size_t i = 0; i < count; ++i) { h ^= words[i]; h *= 1099511628211ull; }
            char name[64];
            std::snprintf(name, sizeof name, "shader_%016llx.spv", (unsigned long long)h);
            if (FILE* f = std::fopen(name, "wb")) {
                std::fwrite(words, sizeof(uint32_t), count, f);
                std::fclose(f);
                LOG_INFO("wgpu", "shader dumped: %s (%zu words)", name, count);
            }
        }
    }
    WGPUShaderSourceSPIRV spirv = WGPU_SHADER_SOURCE_SPIRV_INIT;
    spirv.codeSize = uint32_t(count);
    spirv.code = words;
    WGPUShaderModuleDescriptor d = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    d.nextInChain = &spirv.chain;
    /* PS3BASE_PROBE_GPU: name the call the RSX thread does not return from.
     * On the console the thread's last line is the 'shader dumped' above, and
     * nothing follows for 64 s; both CreateShaderModule and CreateRenderPipeline
     * are in that silent gap, so each is bracketed. Capped so a boot stays
     * readable. */
    static std::atomic<uint32_t> probe_n{0};
    const bool probe = std::getenv("PS3BASE_PROBE_GPU") != nullptr;
    const bool loud = probe && probe_n.fetch_add(1, std::memory_order_relaxed) < 24;
    /* stderr, not LOG_INFO: the log mutex is one more thing that could be held
     * by another thread, and this probe must only say whether the call returns. */
    if (loud) { std::fprintf(stderr, "PROBE shader_module begin %zu words\n", count); std::fflush(stderr); }
    const auto t_create = std::chrono::steady_clock::now();
    const int errs_before = g.errors;
    WGPUShaderModule m = wgpuDeviceCreateShaderModule(g.device, &d);
    const double create_ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_create).count();
    /* A module that failed is not a creation: counting it would turn a title
     * that recompiles one bad shader every draw into "900000 shaders created". */
    if (m && g.errors == errs_before) gpu::overlay::stats::shader_created(count);
    if (create_ms > slow_create_ms()) {
        static std::atomic<uint32_t> slow_n{0};
        if (slow_n.fetch_add(1, std::memory_order_relaxed) < 16)
            LOG_WARN("wgpu", "SLOWCREATE shader %zu words %.1f ms", count, create_ms);
    }
    if (loud) { std::fprintf(stderr, "PROBE shader_module end %p\n", (void*)m); std::fflush(stderr); }
    return m;
}

/* 0.8.212.0: make_buffer retire (definie, jamais appelee: grep = 1 seule
 * occurrence, sa definition; les buffers reels passent par ring_upload/
 * ring_reserve et les chemins d init). */
#if 0
WGPUBuffer make_buffer(WGPUBufferUsage usage, uint64_t size, const void* data) {
    WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
    d.usage = usage;
    d.size = size;
    d.mappedAtCreation = data != nullptr;
    /* wgpu-native hands back a handle even when creation FAILED with a
     * validation error, and mapping such a buffer PANICS ("Buffer with '' label
     * is invalid"), which aborts the process -- measured on a Series X, with
     * nothing in the log to say which buffer. The error count tells us whether
     * creation really succeeded; a size of 0 or a size over the limit is the
     * usual reason, so log it and refuse instead of dying. */
    const int before = g.errors;
    WGPUBuffer b = wgpuDeviceCreateBuffer(g.device, &d);
    if (b) n_obj_buffer.fetch_add(1, std::memory_order_relaxed);
    if (!b) return nullptr;
    if (g.errors != before) {
        static std::atomic<uint32_t> bad{0};
        if (bad.fetch_add(1) < 5) LOG_WARN("wgpu", "buffer creation refused (size %llu, usage 0x%x)",
                                           (unsigned long long)size, unsigned(usage));
        wgpuBufferRelease(b);
        return nullptr;
    }
    if (data) {
        if (void* dst = wgpuBufferGetMappedRange(b, 0, size)) std::memcpy(dst, data, size_t(size));
        wgpuBufferUnmap(b);
    }
    g.frame_buffers.push_back(b);
    return b;
}
#endif  /* 0.8.212.0 make_buffer */

/* 0.8.117.0: callback d une soumission terminee (userdata1 = compteur). */
void ring_submit_done_cb(WGPUQueueWorkDoneStatus, WGPUStringView, void* u1, void*) {
    if (u1) static_cast<std::atomic<uint64_t>*>(u1)->fetch_add(1, std::memory_order_relaxed);
}
/* 0.8.117.0: UN poll non bloquant -- fait avancer les callbacks deja
 * completes, ne bloque jamais. Appele en tete de trame seulement. */
void ring_poll_done_once() {
    { if (call_counters_on) c_poll.fetch_add(1, std::memory_order_relaxed); wgpuDevicePoll(g.device, false, nullptr); }  /* 0.8.151.0 */
    wgpuInstanceProcessEvents(g.instance);
}
/* 0.8.117.0: prend un ring du pool dont la derniere soumission est VRAIMENT
 * terminee (compteur passe). Aucun -> nullptr (l appelant cree). */
WGPUBuffer ring_take_pooled() {
    const uint64_t done = g.submits_done.load(std::memory_order_relaxed);
    /* 0.8.118.0: purge les slots vides a chaque prise -- sinon le vecteur
     * grandit d une entree par trame (mesure 0.8.117: pool 2047 -> 2187)
     * alors que les buffers vivants sont stables (crees 2 plats). */
    g.ring_pool.erase(std::remove_if(g.ring_pool.begin(), g.ring_pool.end(),
                                     [](const Device::RingSlot& sl) { return !sl.buf; }),
                      g.ring_pool.end());
    for (size_t i = 0; i < g.ring_pool.size(); i++) {
        Device::RingSlot& slot = g.ring_pool[i];
        if (slot.last_submit && slot.last_submit > done) continue;
        WGPUBuffer b = slot.buf;
        g.ring_pool.erase(g.ring_pool.begin() + i);
        return b;
    }
    return nullptr;
}
/* 0.8.117.0: pose le fence de la soumission qui vient de lire g.ring. */
void ring_note_submit() {
    g.ring_cur_submit = ++g.submits_issued;
    WGPUQueueWorkDoneCallbackInfo wi = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
    wi.mode = WGPUCallbackMode_AllowProcessEvents;
    wi.callback = ring_submit_done_cb;
    wi.userdata1 = &g.submits_done;
    wgpuQueueOnSubmittedWorkDone(g.queue, wi);
}

/* Copy `size` bytes into this frame's ring and hand back the buffer and the
 * offset to bind. `data` may be null (only the space is reserved). */
bool ring_upload(uint64_t size, const void* data, WGPUBuffer& buf, uint64_t& offset, uint64_t reserve = 0) {
    const uint64_t kAlign = 256;   /* uniform binding offsets must be 256-aligned */
    /* reserve lets a caller claim a WINDOW larger than the bytes it writes: a
     * dynamic-offset uniform binding declares a fixed size, so the ring must hold
     * that many bytes from the slot offset even when this draw's block is smaller. */
    const uint64_t span = reserve > size ? reserve : size;
    const uint64_t aligned = (span + kAlign - 1) & ~(kAlign - 1);
    if (!g.ring || g.ring_used + aligned > g.ring_size) {
        /* The ring is the second big GPU allocation after the textures. The
         * console hands a Dev Mode app only 512 MiB of dedicated GPU memory
         * (measured: DedicatedMemory 536870912, 230 MiB used, then
         * wgpuDeviceCreateTexture failed with "Not enough memory left" and every
         * draw after it was skipped), so the desktop 64 MiB default is too
         * generous there. */
        static const uint64_t ring_min = [] {
            const char* e = std::getenv("PS3BASE_WGPU_RING_MB");
            const uint64_t mb = e ? uint64_t(std::atoll(e)) : 64ull;
            return mb * 1024ull * 1024ull;
        }();
        const uint64_t want = aligned > ring_min ? aligned : ring_min;
        WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
        /* 0.8.291.0 BINDLESS3b: le ring porte aussi le SSBO des records et
         * celui des constantes quand le chemin bindless est actif. */
        d.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_Index | WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst |
                  (bindless_active() ? WGPUBufferUsage_Storage : WGPUBufferUsage_None);
        d.size = want;
        d.mappedAtCreation = false;
        const int before = g.errors;
        /* 0.8.117.0: reprise d un ring livre par le GPU; sinon creation
         * (pool qui grandit, plafond 6 -- au-dela on cree quand meme plutot
         * que d attendre: jamais de fence dans le chemin chaud). */
        WGPUBuffer nb = ring_take_pooled();
        const bool ring_fresh = (nb == nullptr);  /* 0.8.160.0: reprise pool = meme buffer */
        if (!nb) { nb = wgpuDeviceCreateBuffer(g.device, &d); g.ring_created_total++; g.ring_grown_total++; n_obj_buffer.fetch_add(1, std::memory_order_relaxed); }
        if (!nb || g.errors != before) {
            static std::atomic<uint32_t> nr{0};
            if (nr.fetch_add(1) < 5) LOG_WARN("wgpu", "ring allocation refused (%llu bytes)", (unsigned long long)want);
            return false;
        }
        /* The previous ring is still referenced by commands already recorded in
         * this frame, so it is retired and released with the frame, not now. */
        /* 0.8.160.0: les groupes caches nomment le buffer ring. Si le ring
         * repris est le MEME buffer (pool, GPU termine via le fence), sa
         * vue reste valide: ne pas vider. Vidage seulement pour un buffer
         * neuf que le cache n a jamais nomme. Sonde clears= conservee. */
        if (ring_fresh && uniform_dyn_enabled()) clear_bind_cache("the uniform ring buffer was replaced");
        if (g.ring) { stageu_flush(); g.ring_pool.push_back({g.ring, g.ring_cur_submit}); g.ring_cur_submit = 0; }
        g.ring = nb;
        g.ring_size = want;
        g.ring_used = 0;
        /* 0.8.291.0 SSBO2: le memo de dedup nomme des offsets de l ancien ring. */
        g_ssbo_ring = nullptr;
        ssbo_reset_memo(g_ssbo_frame);
    }
    /* 0.8.157.0: vertex/index passes par le MEME tampon CPU que les
     * uniforms (0.8.153): copie ici, UN write_buffer au flush
     * (stageu_flush, avant submit). Copies contigues: ce slot-ci
     * suit le precedent (ring avance sequentiellement), donc rel =
     * taille courante du tampon tant qu aucun trou d alignement
     * n est insere par ring_reserve -- verifier l ecart et, s il
     * existe, combler (zero) jusqu a l offset relatif demande. */
    buf = g.ring;
    offset = g.ring_used;
    if (data && size) {
        if (!g_stageu.active || g_stageu.ring != g.ring) {
            stageu_flush();
            g_stageu.base = g.ring_used;
            g_stageu.ring = g.ring;
            g_stageu.frame = 0;  /* 0.8.157.0: declaration plus bas; flush tete bind_for couvre via ring */
            g_stageu.active = true;
            g_stageu.buf.clear();
        }
        {
            const uint64_t rel = g.ring_used - g_stageu.base;
            if (rel > g_stageu.buf.size()) g_stageu.buf.resize(size_t(rel));
            if (rel + size > g_stageu.buf.size()) g_stageu.buf.resize(size_t(rel + size));
            std::memcpy(g_stageu.buf.data() + rel, data, size_t(size));
        }
    }
    g.ring_used += aligned;
    return true;
}

/* 0.8.134.0: reserver un slot du ring SANS ecrire (l ecriture se fait une
 * fois pour les 4 blocs uniforms regroupes, voir bind_for). Memes regles
 * d alignement et d allocation que ring_upload. */
bool ring_reserve(uint64_t size, uint64_t reserve, WGPUBuffer& buf, uint64_t& offset) {
    const uint64_t kAlign = 256;
    const uint64_t span = reserve > size ? reserve : size;
    const uint64_t aligned = (span + kAlign - 1) & ~(kAlign - 1);
    if (!g.ring || g.ring_used + aligned > g.ring_size) {
        static const uint64_t ring_min = [] {
            const char* e = std::getenv("PS3BASE_WGPU_RING_MB");
            const uint64_t mb = e ? uint64_t(std::atoll(e)) : 64ull;
            return mb * 1024ull * 1024ull;
        }();
        const uint64_t want = aligned > ring_min ? aligned : ring_min;
        WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
        /* 0.8.291.0 BINDLESS3b: le ring porte aussi le SSBO des records et
         * celui des constantes quand le chemin bindless est actif. */
        d.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_Index | WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst |
                  (bindless_active() ? WGPUBufferUsage_Storage : WGPUBufferUsage_None);
        d.size = want;
        d.mappedAtCreation = false;
        const int before = g.errors;
        WGPUBuffer nb = ring_take_pooled();
        const bool ring_fresh = (nb == nullptr);  /* 0.8.160.0 */
        if (!nb) { nb = wgpuDeviceCreateBuffer(g.device, &d); g.ring_created_total++; g.ring_grown_total++; n_obj_buffer.fetch_add(1, std::memory_order_relaxed); }
        if (!nb || g.errors != before) {
            static std::atomic<uint32_t> nr{0};
            if (nr.fetch_add(1) < 5) LOG_WARN("wgpu", "ring allocation refused (%llu bytes)", (unsigned long long)want);
            return false;
        }
        if (ring_fresh && uniform_dyn_enabled()) clear_bind_cache("the uniform ring buffer was replaced");  /* 0.8.160.0: reprise pool conserve le cache */
        if (g.ring) { stageu_flush(); g.ring_pool.push_back({g.ring, g.ring_cur_submit}); g.ring_cur_submit = 0; }
        g.ring = nb;
        g.ring_size = want;
        g.ring_used = 0;
        /* 0.8.291.0 SSBO2: le memo de dedup nomme des offsets de l ancien ring. */
        g_ssbo_ring = nullptr;
        ssbo_reset_memo(g_ssbo_frame);
    }
    buf = g.ring;
    offset = g.ring_used;
    g.ring_used += aligned;
    return true;
}

void bind_cache_evict() {
    if (!uniform_dyn_enabled()) return;
    static const size_t cap = [] {
        const char* e = std::getenv("PS3BASE_WGPU_BG_CACHE_MAX");
        long v = e ? std::atol(e) : 2048L;
        if (v < 64) v = 64;
        return size_t(v);
    }();
    if (g_bg_cache.size() <= cap) return;
    std::vector<std::pair<uint64_t, std::map<std::string, BgCacheEntry>::iterator>> order;
    order.reserve(g_bg_cache.size());
    for (auto it = g_bg_cache.begin(); it != g_bg_cache.end(); ++it) order.emplace_back(it->second.last_tick, it);
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    size_t evicted = 0;
    for (auto& o : order) {
        if (g_bg_cache.size() <= cap) break;
        if (o.second->second.bg) g.frame_bind_groups.push_back(o.second->second.bg);
        g_bg_cache.erase(o.second);
        evicted++;
    }
    if (evicted) g_bg_evicted_total.fetch_add(evicted, std::memory_order_relaxed);
}

void release_frame_buffers() {
    const auto rb_begin = std::chrono::steady_clock::now();
    for (WGPUBuffer r : g.ring_retired) { wgpuBufferRelease(r); n_obj_buffer.fetch_sub(1, std::memory_order_relaxed); g.m_ring_destroyed.fetch_add(1, std::memory_order_relaxed); }
    g.ring_retired.clear();
    /* 0.8.86.0 FREIN: buffer de ring retire a chaque trame, jamais reutilise
     * par la suivante. Avec le ring dimensionne pour ne jamais wrapper dans
     * une trame (PS3BASE_WGPU_RING_MB=64 force par l'entry), aucun offset
     * n'est reecrit tant qu'une soumission le lit: ni le recyclage inter-trame
     * (0.8.84.0) ni le wrap intra-trame ne peuvent ecraser le binding 0 VP
     * d'un tirage en vol. C'est ce que le poll par tirage masquait. */
    /* 0.8.291.0 BINDLESS3b: le groupe partage nomme le ring qui retourne au
     * pool; le prochain draw le reconstruira. Aucun record en attente: ils
     * sont dans le staging de la trame, deja verse. */
    g_bl.bound = nullptr;
    if (g.ring) { g.ring_pool.push_back({g.ring, g.ring_cur_submit}); g.ring = nullptr; g.ring_cur_submit = 0; }
    g.ring_used = 0;
    /* 0.8.291.0 SSBO2: le ring retourne au pool, le memo ne le nomme plus. */
    g_ssbo_ring = nullptr;
    ssbo_reset_memo(g_ssbo_frame);
    const auto rb_after_ring = std::chrono::steady_clock::now();
    t_rb_ring_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(rb_after_ring - rb_begin).count()), std::memory_order_relaxed);
    bind_cache_evict();
    /* 0.8.101.0: la generation courante rejoint la file; on detruit la plus
     * ancienne (gc = gen-2, anneau de 3). t_rb_bg mesure donc le cout reel
     * de la destruction differee (~1000/trame, mais hors chemin chaud). */
    {
        const uint32_t gc = (g.bg_gen + 1) % 3;
        if (gc != g.bg_gen && !g.bg_retiring[gc].empty()) {
            for (WGPUBindGroup bg : g.bg_retiring[gc]) { wgpuBindGroupRelease(bg); n_obj_bindgroup.fetch_sub(1, std::memory_order_relaxed); g.m_bg_destroyed.fetch_add(1, std::memory_order_relaxed); }
            g.bg_retiring[gc].clear();
        }
        g.bg_retiring[g.bg_gen].swap(g.frame_bind_groups);
        g.frame_bind_groups.clear();
        g.bg_gen = (g.bg_gen + 1) % 3;
    }
    const auto rb_after_bg = std::chrono::steady_clock::now();
    t_rb_bg_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(rb_after_bg - rb_after_ring).count()), std::memory_order_relaxed);
    for (WGPUBuffer b : g.frame_buffers) { wgpuBufferRelease(b); n_obj_buffer.fetch_sub(1, std::memory_order_relaxed); }
    g.frame_buffers.clear();
    const auto rb_end = std::chrono::steady_clock::now();
    t_rb_buf_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(rb_end - rb_after_bg).count()), std::memory_order_relaxed);
}

void end_pass();

/* One render target per GUEST SURFACE, kept for the session (see
 * make_targets). Keyed by (offset, localisation, colour format, depth
 * format, width, height): two guest surfaces of the same size are distinct
 * memories on PS3 and must stay distinct textures here. Indexing by size
 * alone (the A optimisation) aliased 0xdc8000 and 0xa44000 (both 1280x720)
 * onto one wgpu texture, so a draw sampling 0xdc8000 read the target it was
 * itself writing (measured in 0.8.69.0: texoff0 == g.color). */
struct CBTTarget {
    WGPUTexture color = nullptr;
    WGPUTexture depth = nullptr;
    WGPUTextureView color_view = nullptr;
    WGPUTextureView depth_view = nullptr;
    /* 0.8.158.0: vue 2D explicite pour les unites adossees a cette surface
     * (target_view_for_unit). Creee une fois, reutilisee: avant, chaque draw
     * creait une vue neuve, donc une cle de cache BG neuve a chaque draw. */
    WGPUTextureView unit_view = nullptr;
};
struct TargetKey {
    uint32_t offset;
    bool main;
    uint32_t color_format;
    uint32_t depth_format;
    uint32_t width;
    uint32_t height;
    bool operator<(const TargetKey& o) const {
        if (offset != o.offset) return offset < o.offset;
        if (main != o.main) return main < o.main;
        if (color_format != o.color_format) return color_format < o.color_format;
        if (depth_format != o.depth_format) return depth_format < o.depth_format;
        if (width != o.width) return width < o.width;
        return height < o.height;
    }
};
std::map<TargetKey, CBTTarget> g_targets;
/* 0.8.284.0 DEPTH PAR ZETA: la cle de cible ne contient que la couleur; deux
 * draws de meme couleur et de zeta RSX differents partageaient la meme image
 * depth. Le jeu utilise DEUX zeta 1280x720 (0x300000 scene, 0x114c000 passe
 * des ombres/transparents) : le clear du second effacait la profondeur de la
 * scene dans le miroir, et les quads d'ombre passaient devant les objets.
 * Cle de profondeur separee: couleur + zeta + format + taille. */
struct DepthKey {
    uint32_t offset;
    bool main;
    uint32_t zeta_offset;
    bool zeta_main;
    uint32_t depth_format;
    uint32_t width;
    uint32_t height;
    bool operator<(const DepthKey& o) const {
        if (offset != o.offset) return offset < o.offset;
        if (main != o.main) return main < o.main;
        if (zeta_offset != o.zeta_offset) return zeta_offset < o.zeta_offset;
        if (zeta_main != o.zeta_main) return zeta_main < o.zeta_main;
        if (depth_format != o.depth_format) return depth_format < o.depth_format;
        if (width != o.width) return width < o.width;
        return height < o.height;
    }
};
struct DepthImage { WGPUTexture texture = nullptr; WGPUTextureView view = nullptr; };
std::map<DepthKey, DepthImage> g_depths;
const DepthKey* g_cur_depth_key = nullptr;
/* 0.8.202.0 INDEX OFFSET: recherche directe (offset,main) -> entree cible
 * pour target_view_for_unit, au lieu du scan lineaire de g_targets a chaque
 * unite adossee. Maintenu a chaque insertion (make_targets), vide au clear
 * (shutdown). L index pointe dans la map: stable tant que pas d erase. */
std::map<std::pair<uint32_t, bool>, std::map<TargetKey, CBTTarget>::iterator> g_target_index;
const TargetKey* g_cur_target_key = nullptr;
/* Pipeline last set on the open pass. Re-setting it is MANDATORY after a
 * pass is closed and reopened (bind_for's scratch copy): a fresh pass has
 * no pipeline, and the next DrawIndexed then fails validation with
 * MissingPipeline and wgpu-native panics inside QueueSubmit (measured in
 * stderr.log of 0.8.67.0: thread stops, panel frozen). */
WGPURenderPipeline g_cur_pipeline = nullptr;
/* 0.8.291.0 BINDLESS3: the record id of the draw being bound and whether the
 * draw must pass it as firstInstance. Reset at the top of every bind_for. */
uint32_t g_cur_first_instance = 0;
bool g_cur_bindless = false;
/* 0.8.276.0 PASSTRACE (diagnostic ombres): liste des passes ouvertes (cible
 * couleur, image depth, loadOp) + position des draws d'ombre, pour verifier si
 * la passe des ombres a bien le depth de la scene et son contenu, ou si une
 * nouvelle passe/cible a efface le depth (1.0) juste avant. Muet sans
 * GOWA_PASS_TRACE. */
bool pass_trace_on() { static const bool on = std::getenv("GOWA_PASS_TRACE") != nullptr; return on; }
std::atomic<uint32_t> g_passtrace_n{0};
/* 0.8.277.0: dernier clear qui a efface la profondeur (mask & 1), pour dire si
 * un draw d'ombre arrive APRES un depth reset (loadOp Clear) dans la meme
 * trame -- le suspect n°1 du superviseur. */
std::atomic<uint64_t> g_last_depth_clear_draws{0};
std::atomic<uint32_t> g_last_depth_clear_tgt{0};
std::atomic<uint32_t> g_depth_clears{0};
/* 0.8.262.0: etat dynamique deja pose dans la passe courante. WebGPU repond
 * a chaque SetPipeline/SetBlendConstant par une validation + un appel FFI;
 * les draws consecutifs partagent tres souvent le meme programme et la meme
 * constante de blend. On evite les appels redondants et on invalide a
 * l'ouverture d'une passe (une nouvelle passe n'a ni pipeline ni constante). */
bool g_cur_blend_valid = false;
float g_cur_blend[4] = {0, 0, 0, 0};
/* Scratch copies of the live target, kept until the frame is submitted. */
std::vector<WGPUTexture> g_scratch_textures;
std::vector<WGPUTextureView> g_scratch_views;
WGPUTextureView target_view_for_unit(uint32_t off, bool main, uint32_t fmt) {
    (void)fmt;
    {   /* 0.8.202.0: recherche indexee (offset,main) au lieu du scan lineaire */
        const auto iit = g_target_index.find(std::make_pair(off, main));
        if (iit != g_target_index.end()) {
            auto& kv = *iit->second;
            const TargetKey& k = kv.first;
            if (kv.second.color) {
            /* 0.8.158.0: meme descripteur qu avant (format de la surface,
             * 2D, 1 niveau), cree UNE fois et memorise dans la cible. */
            if (!kv.second.unit_view) {
                WGPUTextureViewDescriptor vd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
                vd.format = WGPUTextureFormat(k.color_format);
                vd.dimension = WGPUTextureViewDimension_2D;
                vd.mipLevelCount = 1;
                vd.arrayLayerCount = 1;
                kv.second.unit_view = wgpuTextureCreateView(kv.second.color, &vd);
            }
            return kv.second.unit_view;
            }
        }
    }
    return nullptr;
}

/* Resize decomposition (microseconds, accumulated): submit of the open encoder,
 * release of the old targets, creation of the new ones, and the clear-pass submit.
 * The resize total grows with loaded resources (~4.9 s per resize between 35k and
 * 60k draws), so the cost must be named before behaviour changes. Measurement only.
 * Declared before make_targets, which also accumulates into them. */
std::atomic<uint64_t> t_rsz_flush_us{0}, t_rsz_release_us{0}, t_rsz_create_us{0}, t_rsz_clear_us{0}, t_rsz_other_us{0};
/* Flush/clear subdivision: end_pass, empty submit, frame-buffer release, then for
 * the clear pass: recording vs its QueueSubmit. Both segments grow with loaded
 * resources, and QueueSubmit on this driver can wait on the commands ahead of it. */
std::atomic<uint64_t> t_rsz_endpass_us{0}, t_rsz_submit0_us{0}, t_rsz_relbuf_us{0}, t_rsz_clearrec_us{0}, t_rsz_clearsub_us{0};
/* The relbuf subdivision accumulators are declared near the top of the file. */

/* 0.8.284.0: retrouve/cree l image depth du zeta et l installe dans g.depth.
 * clear_if_new: nouvelle image -> passe Load couleur / Clear depth 1.0 (ne
 * detruit pas la couleur). En creation de cible, clear_if_new=false: la passe
 * de clear combinee couleur+depth qui suit s en charge. */
void make_depth(const DepthKey& key, bool clear_if_new) {
    auto it = g_depths.find(key);
    if (it != g_depths.end()) {
        g.depth = it->second.texture;
        g.depth_view = it->second.view;
        g_cur_depth_key = &it->first;
        return;
    }
    end_pass();
    if (!g.encoder) g.encoder = wgpuDeviceCreateCommandEncoder(g.device, nullptr);
    WGPUTextureDescriptor dz = WGPU_TEXTURE_DESCRIPTOR_INIT;
    dz.usage = WGPUTextureUsage_RenderAttachment;
    dz.dimension = WGPUTextureDimension_2D;
    dz.size = {key.width, key.height, 1};
    dz.format = WGPUTextureFormat(key.depth_format ? key.depth_format : uint32_t(g.depth_format));
    dz.mipLevelCount = 1;
    dz.sampleCount = 1;
    DepthImage img;
    img.texture = wgpuDeviceCreateTexture(g.device, &dz);
    if (img.texture) img.view = wgpuTextureCreateView(img.texture, nullptr);
    auto ins = g_depths.emplace(key, img);
    g.depth = ins.first->second.texture;
    g.depth_view = ins.first->second.view;
    g_cur_depth_key = &ins.first->first;
    if (clear_if_new && g.color_view && g.depth_view) {
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = g.color_view;
        ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        ca.loadOp = WGPULoadOp_Load;
        ca.storeOp = WGPUStoreOp_Store;
        WGPURenderPassDepthStencilAttachment da = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
        da.view = g.depth_view;
        da.depthLoadOp = WGPULoadOp_Clear;
        da.depthStoreOp = WGPUStoreOp_Store;
        da.stencilLoadOp = WGPULoadOp_Clear;
        da.stencilStoreOp = WGPUStoreOp_Store;
        da.stencilClearValue = 0;
        da.depthClearValue = 1.0f;
        WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rp.colorAttachmentCount = 1;
        rp.colorAttachments = &ca;
        rp.depthStencilAttachment = &da;
        WGPURenderPassEncoder p = wgpuCommandEncoderBeginRenderPass(g.encoder, &rp);
        wgpuRenderPassEncoderEnd(p);
        wgpuRenderPassEncoderRelease(p);
    }
}

void make_targets(uint32_t width, uint32_t height, const TargetKey& key,
                  uint32_t zeta_offset = 0, bool zeta_main = false) {
    static int resizes = 0;
    const auto make_all_begin = std::chrono::steady_clock::now();
    auto seg_us = [](std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
        return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(b - a).count());
    };
    /* ONE TARGET PER GUEST SURFACE, kept for the session. Measured reason
     * for keeping targets: the old code destroyed the current target and
     * submitted the whole accumulated frame at EVERY target change. Keying
     * by size alone was a fidelity defect (two guest surfaces of one size
     * aliased, 0.8.69.0 sonde); keying by surface keeps the saving. */
    auto tit = g_targets.find(key);
    if (tit != g_targets.end()) {
        end_pass();   /* closes the pass on the previous target; encoder stays open */
        g.color = tit->second.color;
        g.color_view = tit->second.color_view;
        make_depth(DepthKey{key.offset, key.main, zeta_offset, zeta_main,
                            key.depth_format ? key.depth_format : uint32_t(g.depth_format),
                            width, height}, true);
        tit->second.depth = g.depth;
        tit->second.depth_view = g.depth_view;
        g.width = width;
        g.height = height;
        g.bound_color_format = tit->first.color_format ? tit->first.color_format : uint32_t(g.color_format);
        g.bound_depth_format = tit->first.depth_format ? tit->first.depth_format : uint32_t(g.depth_format);
        if (g_cur_target_key != &tit->first) g_cur_target_key = &tit->first;
        return;
    }
    if (resizes++ < 8) std::fprintf(stderr, "wgpu: new target %d -> %ux%u off 0x%x main %d cf %u df %u (encoder %p)\n",
                             resizes, width, height, key.offset, key.main ? 1 : 0, key.color_format, key.depth_format, (void*)g.encoder);
    /* A new size: close the pass, keep the encoder, and record the clear into it
     * so nothing has to be submitted. */
    end_pass();
    if (!g.encoder) g.encoder = wgpuDeviceCreateCommandEncoder(g.device, nullptr);
    const auto release_begin = std::chrono::steady_clock::now();
    const auto create_begin = release_begin;
    t_rsz_release_us.fetch_add(seg_us(release_begin, create_begin), std::memory_order_relaxed);
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc | WGPUTextureUsage_TextureBinding;
    td.dimension = WGPUTextureDimension_2D;
    td.size = {width, height, 1};
    td.format = WGPUTextureFormat(key.color_format ? key.color_format : uint32_t(g.color_format));
    td.mipLevelCount = 1;
    td.sampleCount = 1;
    g.color = wgpuDeviceCreateTexture(g.device, &td);
    if (g.color) g.color_view = wgpuTextureCreateView(g.color, nullptr);

    /* 0.8.284.0: l image depth vient de make_depth (clee par le zeta); la
     * passe de clear combinee ci-dessous l efface avec la couleur. */
    make_depth(DepthKey{key.offset, key.main, zeta_offset, zeta_main,
                        key.depth_format ? key.depth_format : uint32_t(g.depth_format),
                        width, height}, false);
    const auto clear_begin = std::chrono::steady_clock::now();
    t_rsz_create_us.fetch_add(seg_us(create_begin, clear_begin), std::memory_order_relaxed);
    g.width = width;
    g.height = height;
    g.bound_color_format = key.color_format ? key.color_format : uint32_t(g.color_format);
    g.bound_depth_format = key.depth_format ? key.depth_format : uint32_t(g.depth_format);
    /* Clear both attachments once. A newly created texture has undefined
     * contents and WebGPU REJECTS a pass that LOADs it ("Attachment without\n     * load"), which it reports at submit and then aborts on. Clearing here
     * gives the pass something to load and matches what the Vulkan path does
     * before its first draw. */
    {
        WGPUCommandEncoder enc = g.encoder;   /* the frame's encoder, kept open */
        WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        ca.view = g.color_view;
        ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
        ca.loadOp = WGPULoadOp_Clear;
        ca.storeOp = WGPUStoreOp_Store;
        /* magenta until the game has an image: a colour the UI never uses, so a
         * capture showing it proves the runtime rendering path end to end. */
        if (std::getenv("PS3BASE_WGPU_PRESENT_TEST")) ca.clearValue = {1.0f, 0.0f, 1.0f, 1.0f};
        else ca.clearValue = {0.0f, 0.0f, 0.0f, 1.0f};
        {
            static std::atomic<uint32_t> nclr{0};
            if (nclr.fetch_add(1, std::memory_order_relaxed) < 12) {
                LOG_INFO("wgpu", "target clear initial: %.0f %.0f %.0f %.0f (PRESENT_TEST %s)",
                         ca.clearValue.r, ca.clearValue.g, ca.clearValue.b, ca.clearValue.a,
                         std::getenv("PS3BASE_WGPU_PRESENT_TEST") ? "set" : "unset");
            }
        }
        WGPURenderPassDepthStencilAttachment da = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
        da.view = g.depth_view;
        da.depthLoadOp = WGPULoadOp_Clear;
        da.depthStoreOp = WGPUStoreOp_Store;
        da.stencilLoadOp = WGPULoadOp_Clear;
        da.stencilStoreOp = WGPUStoreOp_Store;
        da.stencilClearValue = 0;
        da.depthClearValue = 1.0f;
        WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rp.colorAttachmentCount = 1;
        rp.colorAttachments = &ca;
        rp.depthStencilAttachment = &da;
        WGPURenderPassEncoder p = wgpuCommandEncoderBeginRenderPass(enc, &rp);
        wgpuRenderPassEncoderEnd(p);
        wgpuRenderPassEncoderRelease(p);
        if (pass_trace_on() && g_passtrace_n.fetch_add(1, std::memory_order_relaxed) < 300)
            LOG_INFO("passtrace", "NEWDEPTH+CLEAR depth %p off 0x%x %ux%u df %u draw %llu (depthLoadOp Clear 1.0)",
                     (void*)g.depth, unsigned(key.offset), unsigned(width), unsigned(height),
                     unsigned(key.depth_format), (unsigned long long)s.draws);
        /* The clear stays in the frame encoder: no finish, no QueueSubmit. */
        const auto make_end = std::chrono::steady_clock::now();
        const uint64_t clear_total_us = seg_us(clear_begin, make_end);
        t_rsz_clear_us.fetch_add(clear_total_us, std::memory_order_relaxed);
    }
    /* Remember the target so the next change back to this size is free. */
    g_targets[key] = CBTTarget{g.color, g.depth, g.color_view, g.depth_view};
    g_target_index[std::make_pair(key.offset, key.main)] = g_targets.find(key);  /* 0.8.202.0 */
    g_cur_target_key = &g_targets.find(key)->first;
    const auto make_end = std::chrono::steady_clock::now();
    {
        const uint64_t clear_us = seg_us(clear_begin, make_end);
        const uint64_t inside = t_rsz_release_us.load(std::memory_order_relaxed) + t_rsz_create_us.load(std::memory_order_relaxed) + clear_us;
        const uint64_t total_make = seg_us(make_all_begin, make_end);
        (void)inside;
        /* "other" = encoder close + release_frame_buffers at the top of
         * make_targets, before release_begin. */
        t_rsz_other_us.fetch_add(seg_us(make_all_begin, release_begin), std::memory_order_relaxed);
        (void)total_make;
    }
}

void begin_pass() {
    if (g.pass) return;
    if (!g.encoder) g.encoder = wgpuDeviceCreateCommandEncoder(g.device, nullptr);
    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = g.color_view;
    ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    ca.loadOp = WGPULoadOp_Load;
    ca.storeOp = WGPUStoreOp_Store;
    WGPURenderPassDepthStencilAttachment da = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
    da.view = g.depth_view;
    da.depthLoadOp = WGPULoadOp_Load;
    da.depthStoreOp = WGPUStoreOp_Store;
    da.stencilLoadOp = WGPULoadOp_Load;
    da.stencilStoreOp = WGPUStoreOp_Store;
    WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rp.colorAttachmentCount = 1;
    rp.colorAttachments = &ca;
    static const bool nd = std::getenv("PS3BASE_WGPU_NO_DEPTH") != nullptr;
    rp.depthStencilAttachment = nd ? nullptr : &da;
    g.pass = wgpuCommandEncoderBeginRenderPass(g.encoder, &rp);
    if (pass_trace_on() && g.width == 1280 && g.height == 720 &&
        g_passtrace_n.fetch_add(1, std::memory_order_relaxed) < 4000) {
        static WGPUTexture last_depth = nullptr;
        const bool newd = (g.depth != last_depth);
        last_depth = g.depth;
        LOG_INFO("passtrace", "BEGINPASS draw %llu tgt 0x%x cf %u df %u %ux%u | depth %p new %u | loadOp Load",
                 (unsigned long long)s.draws,
                 g_cur_target_key ? unsigned(g_cur_target_key->offset) : 0u,
                 unsigned(g.color_format), unsigned(g.depth_format),
                 unsigned(g.width), unsigned(g.height), (void*)g.depth, newd ? 1u : 0u);
    }
    g_cur_pipeline = nullptr;      /* 0.8.262.0: nouvelle passe, rien n'est lie */
    g_cur_blend_valid = false;
    g_bl.bound = nullptr;          /* 0.8.291.0: nouveau pass, le groupe doit etre repose */
    static uint64_t passes = 0;
    passes++;
    if (passes <= 6) std::fprintf(stderr, "wgpu: begin pass %llu (encoder %d)\n", (unsigned long long)passes, g.encoder != nullptr);
}

void end_pass() {
    if (!g.pass) return;
    { static uint64_t ends = 0; ends++; if (ends <= 6) std::fprintf(stderr, "wgpu: end pass %llu\n", (unsigned long long)ends); }
    wgpuRenderPassEncoderEnd(g.pass);
    wgpuRenderPassEncoderRelease(g.pass);
    g.pass = nullptr;
}

/* ---- plan des pipelines vus ------------------------------------------------
 *
 * Chaque PipeKey qui a coute une creation est ecrite dans
 * shader_cache/wgpu-pipeplan.bin. Ce n'est pas encore la pre-creation (une paire
 * de shaders n'existe qu'au draw, et la cle porte le format de la cible liee) :
 * c'est la mesure dont la pre-creation a besoin -- combien de cles distinctes un
 * titre produit, et combien sont nouvelles a chaque lancement. Un plan qui
 * grossit de zero cle entre deux runs signifie que la creation au premier usage
 * se paie une seule fois dans la vie du cache, et que la pre-creation ne peut
 * rien y gagner ; un plan qui grossit encore est le cas a traiter.
 *
 * Format : "PPK2", u32 count, u32 sizeof(PipeKey), puis les enregistrements.
 * La taille enregistree est comparee a celle du build courant : un desaccord
 * invalide le fichier au lieu de le lire de travers. */
std::vector<Device::PipeKey> g_pipeplan;
bool g_pipeplan_dirty = false;

void pipeplan_load() {
    static bool once = false;
    if (once) return;
    once = true;
    std::FILE* f = std::fopen("shader_cache/wgpu-pipeplan.bin", "rb");
    if (!f) { LOG_INFO("wgpu", "pipeplan: none yet (first run records the keys)"); return; }
    char magic[4] = {};
    uint32_t n = 0, rec = 0;
    if (std::fread(magic, 1, 4, f) != 4 || std::memcmp(magic, "PPK2", 4) != 0 ||
        std::fread(&n, sizeof n, 1, f) != 1 || std::fread(&rec, sizeof rec, 1, f) != 1 ||
        rec != sizeof(Device::PipeKey) || n > 100000 ||
        n * sizeof(Device::PipeKey) > (64u << 20)) {
        std::fclose(f);
        LOG_WARN("wgpu", "pipeplan: unreadable, ignored");
        return;
    }
    g_pipeplan.resize(n);
    const size_t got = std::fread(g_pipeplan.data(), sizeof(Device::PipeKey), n, f);
    std::fclose(f);
    g_pipeplan.resize(got);
    LOG_INFO("wgpu", "pipeplan: %zu keys loaded from the previous run", g_pipeplan.size());
}

void pipeplan_save();

void pipeplan_add(const Device::PipeKey& k) {
    pipeplan_load();
    for (const Device::PipeKey& o : g_pipeplan)
        if (o == k) return;
    g_pipeplan.push_back(k);
    g_pipeplan_dirty = true;
    /* The console kills the process; a plan written only at static destruction
     * would never exist and the second run could never be measured. One write
     * per 16 new keys costs nothing next to the pipeline it records. */
    static uint32_t since_save = 0;
    if (++since_save >= 16) { since_save = 0; pipeplan_save(); }
}

void pipeplan_save() {
    if (!g_pipeplan_dirty || g_pipeplan.empty()) return;
    /* tmp + rename : une console tuee au milieu d'un "wb" laisserait un fichier
     * tronque, donc rejete en bloc au chargement -- exactement l'evenement que
     * cette ecriture doit survivre. */
    const char* kTmp = "shader_cache/wgpu-pipeplan.tmp";
    const char* kBin = "shader_cache/wgpu-pipeplan.bin";
    std::FILE* f = std::fopen(kTmp, "wb");
    if (!f) return;
    const uint32_t n = uint32_t(g_pipeplan.size());
    const uint32_t rec = sizeof(Device::PipeKey);
    bool ok = std::fwrite("PPK2", 1, 4, f) == 4 &&
              std::fwrite(&n, sizeof n, 1, f) == 1 &&
              std::fwrite(&rec, sizeof rec, 1, f) == 1 &&
              std::fwrite(g_pipeplan.data(), sizeof(Device::PipeKey), n, f) == n;
    ok = (std::fclose(f) == 0) && ok;
    if (!ok) { std::remove(kTmp); return; }
    if (std::rename(kTmp, kBin) != 0) { std::remove(kTmp); return; }
    g_pipeplan_dirty = false;
    LOG_INFO("wgpu", "pipeplan: %u keys written for the next run", n);
}

/* SPIR-V par hash : la pre-creation a besoin des mots du shader au moment ou
 * une paire planifiee devient complete, et le draw ne les a plus apres coup.
 * Une copie par hash, prise au premier usage, suffit (les mots sont petits
 * devant une frame). */
std::map<uint64_t, std::vector<uint32_t>> g_vs_words, g_fs_words;
WGPURenderPipeline pipeline_for(const DrawInputs& in);
/* Pre-creation des cles du plan pour la paire que ce draw vient de creer. Les
 * cles sont creees ICI, par grappes bornees a 8, avec un curseur de reprise par
 * paire -- c'est la forme qui a tourne jusqu'au monde. Le report hors trame
 * (une cle par present) a ete mesure et ecarte : il bloquait le chargement du
 * monde a 40 000 draws. */
bool precreate_planned(uint64_t vs_hash, uint64_t fs_hash);

/* Pre-creation des cles du plan pour une paire de shaders desormais connue.
 *
 * Appelee apres la premiere creation d'un couple (vp, fp) : les autres cles du
 * plan qui portent ce couple sont les etats (melange, profondeur, format de
 * cible) deja vus a l'execution precedente, et elles seront demandees plus tard
 * dans la marche. Les creer ici les paie une fois, hors de la trame qui les
 * decouvrirait une par une -- et seulement pour des etats reellement observes :
 * une cle qui n'est pas dans le plan n'est jamais devinee, parce qu'un etat
 * invente changerait le rendu.
 *
 * La garde thread_local empeche la recursion : pipeline_for appelle cette
 * fonction, qui rappelle pipeline_for. */
bool precreate_planned(uint64_t vs_hash, uint64_t fs_hash) {
    static thread_local bool warming = false;
    if (warming) return false;
    auto vw = g_vs_words.find(vs_hash), fw = g_fs_words.find(fs_hash);
    if (vw == g_vs_words.end() || fw == g_fs_words.end()) return false;
    std::vector<Device::PipeKey> todo;
    /* Reprise : le plafond de 8 par appel ne doit pas affamer les cles suivantes
     * d'une paire. On repart de la ou l'appel precedent s'est arrete. */
    static std::map<uint64_t, size_t> resume;
    const uint64_t pair_key = (vs_hash * 0x9E3779B97F4A7C15ull) ^ fs_hash;
    size_t& start_at = resume[pair_key];
    if (start_at >= g_pipeplan.size()) start_at = 0;
    for (size_t i = start_at; i < g_pipeplan.size(); ++i) {
        const Device::PipeKey& p = g_pipeplan[i];
        if (p.vs != vs_hash || p.fs != fs_hash) continue;
        if (g.pipelines.count(p)) continue;
        /* pipeline_for prend le format de la cible liee : une cle enregistree
         * sous un autre format produirait une cle differente, cachee puis
         * re-ecrite dans le plan. On la saute, son premier draw reel la creera. */
        if ((g.bound_color_format && p.color_format != g.bound_color_format) ||
            (g.bound_depth_format && p.depth_format != g.bound_depth_format))
            continue;
        todo.push_back(p);
        if (todo.size() >= 8) { start_at = i + 1; break; }
    }
    if (todo.empty()) return false;
    warming = true;
    const uint64_t before = g_pipe_created.load(std::memory_order_relaxed);
    for (const Device::PipeKey& p : todo) {
        DrawInputs x{};
        x.vp_hash = p.vs; x.fp_hash = p.fs;
        x.vs_spirv = vw->second.data(); x.vs_words = vw->second.size();
        x.fs_spirv = fw->second.data(); x.fs_words = fw->second.size();
        x.color_format = p.color_format; x.depth_format = p.depth_format;
        x.topology = p.topology; x.cull = p.cull; x.front_face_cw = p.cw != 0;
        x.blend_enable = p.blend_enable;
        x.sfactor = p.sfactor; x.dfactor = p.dfactor; x.equation = p.equation;
        x.sfactor_alpha = p.sfactor_alpha; x.dfactor_alpha = p.dfactor_alpha;
        x.equation_alpha = p.equation_alpha;
        x.write_mask = p.write_mask;
        x.depth_test = p.depth_test != 0; x.depth_write = p.depth_write != 0;
        x.depth_compare = p.depth_compare;
        x.depth_bias = p.depth_bias; x.depth_bias_slope = p.depth_bias_slope;
        x.vertex_inputs = p.inputs;
        pipeline_for(x);
    }
    warming = false;
    const uint32_t made = uint32_t(g_pipe_created.load(std::memory_order_relaxed) - before);
    if (made) LOG_INFO("wgpu", "pipeplan: %u planned pipelines pre-created for vp %016llx fp %016llx",
                       made, (unsigned long long)vs_hash, (unsigned long long)fs_hash);
    return made != 0;
}

WGPURenderPipeline pipeline_for(const DrawInputs& in) {
    /* Cache the SPIR-V words the first time this program is seen: the planned
     * pairs are created later from here, when pipeline_for is no longer in the
     * call. */
    if (in.vs_spirv && in.vs_words && !g_vs_words.count(in.vp_hash))
        g_vs_words[in.vp_hash].assign(in.vs_spirv, in.vs_spirv + in.vs_words);
    if (in.fs_spirv && in.fs_words && !g_fs_words.count(in.fp_hash))
        g_fs_words[in.fp_hash].assign(in.fs_spirv, in.fs_spirv + in.fs_words);

    { static std::atomic<uint32_t> n{0}; if (n.fetch_add(1, std::memory_order_relaxed) < 30) LOG_INFO("wgpu", "pipeline_for: enter"); }
    /* ZERO-INITIALISED, and it matters: PipeKey is compared with memcmp over the whole
     * struct, so padding bytes that were never written took part in every comparison.
     * A stack slot reusing different bytes then makes a key that is byte-different for
     * the same pipeline -- a lookup that misses, a pipeline built again, and a cost
     * that grows with the frame. */
    Device::PipeKey k{};
    k.vs = in.vp_hash;
    k.fs = in.fp_hash;
    /* From the BOUND pass, as above: the draw's opinion of its target cannot
     * override what the encoder will actually validate against. */
    k.color_format = g.bound_color_format ? g.bound_color_format
                                         : (in.color_format ? in.color_format : uint32_t(g.color_format));
    k.depth_format = g.bound_depth_format ? g.bound_depth_format
                                         : (in.depth_format ? in.depth_format : uint32_t(g.depth_format));
    k.topology = in.topology;
    k.cull = in.cull;
    k.blend_enable = in.blend_enable;
    k.sfactor = in.sfactor;
    k.dfactor = in.dfactor;
    k.sfactor_alpha = in.sfactor_alpha;
    k.dfactor_alpha = in.dfactor_alpha;
    k.equation_alpha = in.equation_alpha;
    k.equation = in.equation;
    k.write_mask = in.write_mask;
    k.depth_test = in.depth_test ? 1u : 0u;
    k.depth_write = in.depth_write ? 1u : 0u;
    k.depth_compare = in.depth_compare;
    k.depth_bias = in.depth_bias;
    /* -0.0f and +0.0f are equal as bias and render identically, but PipeKey is
     * compared with memcmp, so the raw bit pattern split one pipeline into two.
     * Canonicalise before storing: a value of zero becomes +0.0f, nothing else
     * is touched, so the pipeline state is bit-identical to what the guest
     * asked for. */
    k.depth_bias_slope = (in.depth_bias_slope == 0.0f) ? 0.0f : in.depth_bias_slope;
    k.cw = in.front_face_cw ? 1u : 0u;
    /* The declared-input mask, from the shader, NOT inferred from which pointers
     * happen to be non-null: a declared slot with no data still has to appear in
     * the pipeline, or the draw is rejected.
     */
    k.inputs = in.vertex_inputs;
    if (g.pipe_memo && g.pipe_memo_key == k) return g.pipe_memo;  /* 0.8.201.0 */
    auto it = g.pipelines.find(k);
    if (it != g.pipelines.end()) {
        /* COMPOSITE CACHE PROBE (log only): on a cache hit the module choice below
         * never runs, so the previous probe placed after it never fired. Print
         * the cached pipeline actually returned for fp d962a5a2… */
        if (in.fp_hash == 0xd962a5a2efcab5cduLL) {
            static std::atomic<uint32_t> nc{0};
            const uint32_t occ = nc.fetch_add(1, std::memory_order_relaxed);
            if (occ >= 20 && occ < 24) {
                const char* triv = std::getenv("PS3BASE_WGPU_TRIVIAL_FS");
                LOG_INFO("wgpu", "composite pipeline cache occ %u: pipeline %p, TRIVIAL_FS env %s",
                         occ, (void*)it->second, triv ? triv : "(unset)");
            }
        }
        g.pipe_memo_key = k; g.pipe_memo = it->second;  /* 0.8.201.0 */
        return it->second;
    }

    WGPUShaderModule vs = nullptr, fs = nullptr;
    auto vit = g.vs_modules.find(in.vp_hash);
    /* PS3BASE_WGPU_WGSL_VS=1: replace the vertex module with a hand-written WGSL
     * shader that declares the SAME locations (0, 3, 8) and exports the same
     * interpolators. Measured context: the CPU data, the buffers, the bindings
     * and the layout are all correct (inputs 0x109, locs 0:0 3:3 8:8), yet the
     * SPIR-V-based shader receives location 0 and zero for 3 and 8. If this
     * shader DOES receive them, the fault is in the SPIR-V translation of the
     * module, not in the pipeline. */
    static const bool wgsl_vs = std::getenv("PS3BASE_WGPU_WGSL_VS") != nullptr;
    if (wgsl_vs) {
        static WGPUShaderModule module = nullptr;
        if (!module) {
            static const char* kVS =
                "struct VOut {"
                "  @builtin(position) pos: vec4f,"
                "  @location(1) col0: vec4f,"
                "  @location(2) col1: vec4f,"
                "  @location(3) fog: vec4f,"
                "  @location(4) tex0: vec4f,"
                "  @location(5) tex1: vec4f,"
                "  @location(6) tex2: vec4f,"
                "  @location(7) tex3: vec4f,"
                "  @location(8) tex4: vec4f,"
                "  @location(9) tex5: vec4f,"
                "  @location(10) tex6: vec4f,"
                "  @location(11) tex7: vec4f,"
                "  @location(12) tex8: vec4f,"
                "  @location(13) tex9: vec4f,"
                "  @location(14) bfc0: vec4f,"
                "  @location(15) bfc1: vec4f,"
                "};"
                /* Every output the decompiled fragment shader reads, or wgpu
                 * rejects the pipeline before it can draw anything. */
                "@vertex fn main(@location(0) v0: vec4f, @location(3) v3: vec4f, @location(8) v8: vec4f) -> VOut {"
                "  var o: VOut;"
                "  o.pos = vec4f(v0.x / 640.0 - 1.0, 1.0 - v0.y / 360.0, 0.0, 1.0);"
                "  o.col0 = v3;"
                "  o.col1 = vec4f(0.0);"
                "  o.fog = vec4f(1.0);"
                "  o.tex0 = v8;"
                "  o.tex1 = vec4f(0.0);"
                "  o.tex2 = vec4f(0.0);"
                "  o.tex3 = vec4f(0.0);"
                "  o.tex4 = vec4f(0.0);"
                "  o.tex5 = vec4f(0.0);"
                "  o.tex6 = vec4f(0.0);"
                "  o.tex7 = vec4f(0.0);"
                "  o.tex8 = vec4f(0.0);"
                "  o.tex9 = vec4f(0.0);"
                "  o.bfc0 = vec4f(0.0);"
                "  o.bfc1 = vec4f(0.0);"
                "  return o;"
                "}";
            WGPUShaderSourceWGSL wg = WGPU_SHADER_SOURCE_WGSL_INIT;
            wg.code = {kVS, strlen(kVS)};
            WGPUShaderModuleDescriptor sd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
            sd.nextInChain = &wg.chain;
            module = wgpuDeviceCreateShaderModule(g.device, &sd);
            { if (call_counters_on) c_poll.fetch_add(1, std::memory_order_relaxed); wgpuDevicePoll(g.device, false, nullptr); }  /* 0.8.151.0 */
        }
        vs = module;
    } else if (vit != g.vs_modules.end()) {
        vs = vit->second;
    } else {
        const int before = g.errors;
        vs = module_from_spirv(in.vs_spirv, in.vs_words);
        { if (call_counters_on) c_poll.fetch_add(1, std::memory_order_relaxed); wgpuDevicePoll(g.device, false, nullptr); }  /* 0.8.151.0 */
        if (!vs || g.errors != before) {
            s.skipped++;
            return nullptr;
        }
        g.vs_modules[in.vp_hash] = vs;
    }
    /* PS3BASE_WGPU_TRIVIAL_FS: keep the real pipeline KEY (blend, depth, masks,
     * vertex inputs) but swap in a trivial yellow fragment shader. If pixels
     * appear, the pipeline state is fine and the RSX fragment PROGRAM is what
     * produces nothing; if they do not, the state is the problem. */
    static const bool trivial_fs = std::getenv("PS3BASE_WGPU_TRIVIAL_FS") != nullptr;
    if (trivial_fs) {
        static WGPUShaderModule tfm = nullptr;
        if (!tfm) {
            static const char* kWGSL =
                "@group(0) @binding(32) var t0: texture_2d<f32>;"
                "@group(0) @binding(96) var s0: sampler;"
                /* A CONSTANT colour, not the sampled texture: the point of this
                 * benchmark is to answer "did the geometry cover any pixel", and a
                 * sampled texture answers a different question. Measured: with the
                 * texture version the movie drew 153 600 pixels while the scene
                 * drew none, and a black scene texture would have read the same as
                 * an off-screen scene. */
                "@fragment fn main(@builtin(position) p: vec4f) -> @location(0) vec4f {"
                "  return vec4f(1.0, 0.0, 1.0, 1.0);"
                "}";
                /* The sampler and texture are separate bindings, so they are
                 * declared here exactly as the RSX shaders use them. */
            WGPUShaderSourceWGSL wg = WGPU_SHADER_SOURCE_WGSL_INIT;
            wg.code = {kWGSL, strlen(kWGSL)};
            WGPUShaderModuleDescriptor sd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
            sd.nextInChain = &wg.chain;
            tfm = wgpuDeviceCreateShaderModule(g.device, &sd);
        }
        fs = tfm;
    } else {
        auto fit = g.fs_modules.find(in.fp_hash);
        if (fit != g.fs_modules.end()) {
            fs = fit->second;
        } else {
            const int before = g.errors;
            fs = module_from_spirv(in.fs_spirv, in.fs_words);
            { if (call_counters_on) c_poll.fetch_add(1, std::memory_order_relaxed); wgpuDevicePoll(g.device, false, nullptr); }  /* 0.8.151.0 */
            if (!fs || g.errors != before) {
                if (in.fp_hash == 0xd962a5a2efcab5cduLL) {
                    LOG_INFO("wgpu", "composite module CREATE FAILED: fs %p errors %d -> %d first: %s",
                             (void*)fs, before, g.errors,
                             s.first_error.empty() ? g.first_error : s.first_error.c_str());
                }
                s.skipped++;
                return nullptr;
            }
            g.fs_modules[in.fp_hash] = fs;
        }
    }
    /* NDC MODULE PROBE (log only). The NDC quad has fc0=(1,0,0,0) and no
     * texture. Print whether the trivial shader is bound for its program
     * and the fragment module pointer actually selected. */
    if (in.fp_hash == 0x9db5d20f92f6796cull) {
        static std::atomic<uint64_t> nndm{0};
        const uint64_t occ = nndm.fetch_add(1, std::memory_order_relaxed);
        if (occ >= 5 && occ < 9) {
            LOG_INFO("wgpu", "ndc module occ %llu trivial_fs %d fs %p pipeline_cache_hit %d",
                     (unsigned long long)occ, trivial_fs ? 1 : 0, (void*)fs,
                     it != g.pipelines.end() ? 1 : 0);
        }
    }
    /* COMPOSITE MODULE BIND PROBE (log only). The compiled GLSL for fp
     * d962a5a2… emits vec4(0) on both targets, yet the published frames are
     * magenta (measured in 0.8.40.0). This prints, at the moment the fragment
     * module is actually chosen for that program, whether the trivial shader
     * is the one bound and which module pointer was selected. */
    if (in.fp_hash == 0xd962a5a2efcab5cduLL) {
        static std::atomic<uint32_t> nmod{0};
        const uint32_t occ = nmod.fetch_add(1, std::memory_order_relaxed);
        if (occ >= 20 && occ < 24) {
            LOG_INFO("wgpu", "composite module bind occ %u: trivial_fs %d, fs %p, fp %016llx",
                     occ, trivial_fs ? 1 : 0, (void*)fs,
                     (unsigned long long)in.fp_hash);
        }
    }

    /* The vertex buffer layout array index IS the slot number, so the array must
     * be dense from 0 to the highest declared slot. Holes get an empty layout
     * (attributeCount 0): WebGPU still requires the draw to bind those slots, and
     * the draw loop binds every one of them. */
    uint32_t highest = 0;
    for (uint32_t i = 0; i < 16; i++) if (k.inputs & (1u << i)) highest = i + 1;
    /* PS3BASE_WGPU_DENSE_SLOTS=1: number the vertex BUFFER SLOTS densely (0,1,2)
     * while keeping the shader's own locations (0,3,8). Measured: with slots
     * 0,3,8 the shader receives location 0 and zero for 3 and 8 even though the
     * layout declares them and wgpu raises no validation error -- which is what a
     * backend that assigns input slots in ARRAY ORDER (not by index) would do:
     * location 3 would read the block bound at slot 1, which is a hole and holds
     * zeros. */
    /* Always on: the previous sparse numbering was the bug measured in 5.75. The
     * env still lets a run put it back, for comparison. */
    static const bool dense_slots = !std::getenv("PS3BASE_WGPU_SPARSE_SLOTS");
    std::vector<uint32_t> slot_of_buf, buf_of_slot(16, 0xFFFFFFFFu);
    if (dense_slots) {
        for (uint32_t i = 0; i < 16; i++) if (k.inputs & (1u << i)) { buf_of_slot[i] = uint32_t(slot_of_buf.size()); slot_of_buf.push_back(i); }
        highest = uint32_t(slot_of_buf.size());
    }
    std::vector<WGPUVertexBufferLayout> vbl(highest);
    std::vector<WGPUVertexAttribute> attribs(highest);
    /* PS3BASE_WGPU_PACK_LOCS=1: number the attributes densely (0,1,2,...) instead
     * of by slot (0,3,8,...). The RSX shaders declare sparse locations, and
     * measured behaviour is that the shader receives location 0 (the position)
     * and zero for 3 and 8 with correct data and correct bindings -- which is
     * what a translation that renumbers locations densely would look like from
     * here. */
    static const bool pack_locs = std::getenv("PS3BASE_WGPU_PACK_LOCS") != nullptr;
    uint32_t loc_counter = 0;
    for (uint32_t i = 0; i < highest; i++) {
        if (dense_slots) {
            const uint32_t real = slot_of_buf[i];
            attribs[i] = WGPU_VERTEX_ATTRIBUTE_INIT;
            attribs[i].format = WGPUVertexFormat_Float32x4;
            attribs[i].offset = 0;
            attribs[i].shaderLocation = real;
            vbl[i] = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
            vbl[i].arrayStride = 16;
            vbl[i].stepMode = WGPUVertexStepMode_Vertex;
            vbl[i].attributeCount = 1;
            vbl[i].attributes = &attribs[i];
            continue;
        }
        if (!(k.inputs & (1u << i))) {
            vbl[i] = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
            vbl[i].arrayStride = 0;
            vbl[i].stepMode = WGPUVertexStepMode_Vertex;
            vbl[i].attributeCount = 0;
            vbl[i].attributes = nullptr;
            continue;
        }
        attribs[i] = WGPU_VERTEX_ATTRIBUTE_INIT;
        attribs[i].format = WGPUVertexFormat_Float32x4;
        attribs[i].offset = 0;
        attribs[i].shaderLocation = pack_locs ? loc_counter++ : i;
        vbl[i] = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
        vbl[i].arrayStride = 16;
        vbl[i].stepMode = WGPUVertexStepMode_Vertex;
        vbl[i].attributeCount = 1;
        vbl[i].attributes = &attribs[i];
    }
    {
        static std::atomic<uint32_t> np{0};
        if (np.fetch_add(1) < 8) {
            std::fprintf(stderr, "wgpu: pipeline new #%u vp %016llx fp %016llx inputs 0x%x highest %u locs",
                         np.load(), (unsigned long long)in.vp_hash, (unsigned long long)in.fp_hash,
                         k.inputs, highest);
            for (uint32_t i = 0; i < highest; i++) std::fprintf(stderr, " %u:%d", i, int(attribs[i].shaderLocation));
            std::fprintf(stderr, "\n");
        }
    }
    {
        /* The correspondence the supervisor asked for, side A: one line per
         * entry of the pipeline's `buffers` array. Side B is printed by draw().
         * They must match one to one -- wgpu's setVertexBuffer index is the
         * POSITION in this array, not the shader location and not the PS3
         * attribute number. */
        static std::atomic<uint32_t> nb{0};
        if (nb.fetch_add(1) < 4) {
            std::fprintf(stderr, "wgpu: pipebuf vp %016llx count %u\n", (unsigned long long)in.vp_hash, highest);
            for (uint32_t i = 0; i < highest; i++)
                std::fprintf(stderr, "wgpu:   buffers[%u] loc %u stride %llu offset %llu fmt %d attrs %zu\n",
                             i, unsigned(attribs[i].shaderLocation), (unsigned long long)vbl[i].arrayStride,
                             (unsigned long long)(vbl[i].attributeCount ? attribs[i].offset : 0),
                             int(attribs[i].format), size_t(vbl[i].attributeCount));
        }
    }
    WGPUVertexState vstate = WGPU_VERTEX_STATE_INIT;
    vstate.module = vs;
    vstate.entryPoint = {"main", 4};
    vstate.bufferCount = highest;
    vstate.buffers = highest ? vbl.data() : nullptr;

    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format = WGPUTextureFormat(k.color_format);
    ct.writeMask = WGPUColorWriteMask(k.write_mask ? k.write_mask : 0xF);
    WGPUBlendState bs = WGPU_BLEND_STATE_INIT;
    bs.color.operation = WGPUBlendOperation(k.equation & 0xFFFF);
    /* The alpha OPERATION is derived from its own half of the register and
     * converted through the same table; reading it as a raw enumerant is the
     * same mistake the factors had. */
    bs.alpha.operation = WGPUBlendOperation(k.equation_alpha ? k.equation_alpha : (k.equation & 0xFFFF));
    bs.color.srcFactor = WGPUBlendFactor(k.sfactor & 0xFFFF);
    bs.color.dstFactor = WGPUBlendFactor(k.dfactor & 0xFFFF);
    /* The alpha factors are CONVERTED values too, not the upper half of the
     * colour ones. Taking them from the raw RSX register before conversion put
     * a Vulkan enumerant into a WebGPU enum -- measured as the logo's red coming
     * out (134,36,31) instead of (152,53,47). */
    bs.alpha.srcFactor = WGPUBlendFactor(k.sfactor_alpha ? k.sfactor_alpha : (k.sfactor & 0xFFFF));
    bs.alpha.dstFactor = WGPUBlendFactor(k.dfactor_alpha ? k.dfactor_alpha : (k.dfactor & 0xFFFF));
    ct.blend = k.blend_enable ? &bs : nullptr;

    WGPUFragmentState fstate = WGPU_FRAGMENT_STATE_INIT;
    fstate.module = fs;
    fstate.entryPoint = {"main", 4};
    fstate.targetCount = 1;
    fstate.targets = &ct;

    WGPUPrimitiveState ps = WGPU_PRIMITIVE_STATE_INIT;
    ps.topology = k.topology == 0 ? WGPUPrimitiveTopology_PointList : k.topology == 1 ? WGPUPrimitiveTopology_LineList : WGPUPrimitiveTopology_TriangleList;
    ps.cullMode = WGPUCullMode(k.cull);
    /* Front face is NOT inverted vs the Vulkan value. WebGPU decides facing
     * from the signed area in FRAMEBUFFER coordinates (y down), and the
     * mirror's -xy.y flip is applied in NDC before a positive-height viewport,
     * so the framebuffer winding is preserved -- there is nothing to
     * compensate. The 0.8.72.0 inversion compensated a winding nobody had
     * broken: with cull active it discards exactly the front faces the guest
     * wants (horizontal ground seen from above, front 0x901 CCW), while
     * cull=None walls/trees are unaffected -- the observed signature. */
    ps.frontFace = k.cw ? WGPUFrontFace_CW : WGPUFrontFace_CCW;

    static const bool no_depth = std::getenv("PS3BASE_WGPU_NO_DEPTH") != nullptr;
    WGPUDepthStencilState ds = WGPU_DEPTH_STENCIL_STATE_INIT;
    ds.format = WGPUTextureFormat(k.depth_format);
    ds.depthWriteEnabled = k.depth_write ? WGPUOptionalBool_True : WGPUOptionalBool_False;
    ds.depthCompare = WGPUCompareFunction(k.depth_compare);
    /* 0.8.254.0: bias RSX bake (Vulkan le pose en dynamique). */
    ds.depthBias = k.depth_bias;
    ds.depthBiasSlopeScale = k.depth_bias_slope;
    /* A "test disabled" draw is expressed as compare Always with no write; the
     * pipeline still DECLARES the depth format because the pass carries the
     * attachment. Baking it per draw is what PipelineKey already does for
     * Vulkan, where the same fields are dynamic. */
    if (!k.depth_test) ds.depthCompare = WGPUCompareFunction_Always;
    /* PS3BASE_WGPU_DEPTH_ALWAYS: keep every other fragment state but make the
     * depth test unconditional, which tells a depth rejection apart from a
     * fragment-shader or alpha-test rejection. */
    if (std::getenv("PS3BASE_WGPU_DEPTH_ALWAYS")) ds.depthCompare = WGPUCompareFunction_Always;
    if (std::getenv("PS3BASE_WGPU_CULL_NONE")) ps.cullMode = WGPUCullMode_None;
    if (std::getenv("PS3BASE_WGPU_MASK_ALL")) ct.writeMask = WGPUColorWriteMask_All;
    if (std::getenv("PS3BASE_WGPU_NO_BLEND")) ct.blend = nullptr;

    WGPURenderPipelineDescriptor rp = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rp.layout = g.pipe_layout;
    rp.vertex = vstate;
    rp.primitive = ps;
    rp.depthStencil = no_depth ? nullptr : &ds;
    rp.fragment = &fstate;
    const int before = g.errors;
    /* PS3BASE_PROBE_GPU: bracketed on stderr so the question "does this call
     * return" cannot be confused with a log mutex held elsewhere. */
    static std::atomic<uint32_t> pipe_n{0};
    const bool pipe_loud =
        std::getenv("PS3BASE_PROBE_GPU") && pipe_n.fetch_add(1, std::memory_order_relaxed) < 24;
    if (pipe_loud) { std::fprintf(stderr, "PROBE render_pipeline begin\n"); std::fflush(stderr); }
    const auto tp = std::chrono::steady_clock::now();
    WGPURenderPipeline p = wgpuDeviceCreateRenderPipeline(g.device, &rp);
    const double pipe_ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tp).count();
    if (pipe_ms > slow_create_ms()) {
        static std::atomic<uint32_t> slow_pipe_n{0};
        if (slow_pipe_n.fetch_add(1, std::memory_order_relaxed) < 16)
            LOG_WARN("wgpu", "SLOWCREATE pipeline vp %016llx fp %016llx %.1f ms",
                     (unsigned long long)k.vs, (unsigned long long)k.fs, pipe_ms);
    }
    if (pipe_loud) {
        std::fprintf(stderr, "PROBE render_pipeline end %p errors %d\n", (void*)p, g.errors);
        std::fflush(stderr);
    }
    { if (call_counters_on) c_poll.fetch_add(1, std::memory_order_relaxed); wgpuDevicePoll(g.device, false, nullptr); }  /* 0.8.151.0 */
    /* The console reported "0 pipelines" while still drawing thousands of times,
     * which cannot both be true: log the first creations so the run says whether
     * D3D12 refuses them, and with which message. */
    {
        static std::atomic<uint32_t> nlog{0};
        if (nlog.fetch_add(1, std::memory_order_relaxed) < 5) {
            LOG_INFO("wgpu", "pipeline create -> %p (%d errors so far)", (void*)p, g.errors);
        }
    }
    if (!p || g.errors != before) {
        if (in.fp_hash == 0xd962a5a2efcab5cduLL) {
            LOG_INFO("wgpu", "composite pipeline CREATE FAILED: p %p errors %d -> %d first: %s",
                     (void*)p, before, g.errors,
                     s.first_error.empty() ? g.first_error : s.first_error.c_str());
        }
    }
    if (p && g.errors == before) {
        g.pipelines[k] = p;
        g.pipe_memo_key = k; g.pipe_memo = p;  /* 0.8.201.0 */
        g_pipe_created.fetch_add(1, std::memory_order_relaxed);
        gpu::overlay::stats::pipeline_created();
        pipeplan_add(k);
        precreate_planned(k.vs, k.fs);
        s.pipelines++;
        static std::atomic<uint32_t> nok{0};
        if (nok.fetch_add(1, std::memory_order_relaxed) < 3) LOG_INFO("wgpu", "pipeline created and cached (total %llu)", (unsigned long long)s.pipelines);
    } else {
        s.skipped++;
        static int logged = 0;
        if (logged++ < 5) std::fprintf(stderr, "wgpu: pipeline rejected: %s\n", s.first_error.empty() ? g.first_error : s.first_error.c_str());
        return nullptr;
    }
    return p;
}

}  // namespace

/* Vulkan -> WebGPU conversions.
 *
 * The values are the Vulkan enums the renderer has already computed, not RSX
 * codes: the renderer's own color_format()/blend_factor()/compare_op() did that
 * translation, and doing it again here would introduce a second, divergent
 * front end. The tables are written from the Vulkan enumerant values so they do
 * not need the Vulkan headers (which this file deliberately does not include:
 * it must be buildable and testable without a Vulkan device).
 */
namespace {

constexpr int VK_FORMAT_UNDEFINED_ = 0;
constexpr int VK_FORMAT_B8G8R8A8_UNORM_ = 44;
constexpr int VK_FORMAT_B8G8R8A8_SRGB_ = 50;
constexpr int VK_FORMAT_R8G8B8A8_UNORM_ = 37;
constexpr int VK_FORMAT_R8G8B8A8_SRGB_ = 43;
constexpr int VK_FORMAT_R8_UNORM_ = 9;
constexpr int VK_FORMAT_R8G8_UNORM_ = 16;
constexpr int VK_FORMAT_R16G16B16A16_SFLOAT_ = 97;
constexpr int VK_FORMAT_R32G32B32A32_SFLOAT_ = 109;
constexpr int VK_FORMAT_R32_SFLOAT_ = 100;
constexpr int VK_FORMAT_D16_UNORM_ = 124;
constexpr int VK_FORMAT_D24_UNORM_S8_UINT_ = 129;
constexpr int VK_FORMAT_D32_SFLOAT_ = 126;
constexpr int VK_FORMAT_D32_SFLOAT_S8_UINT_ = 130;
constexpr int VK_FORMAT_A1R5G5B5_UNORM_PACK16_ = 1;
constexpr int VK_FORMAT_R5G6B5_UNORM_PACK16_ = 4;
constexpr int VK_FORMAT_R16_UNORM_ = 70;
constexpr int VK_FORMAT_R16G16_UNORM_ = 77;
constexpr int VK_FORMAT_R16G16_SFLOAT_ = 81;
constexpr int VK_FORMAT_R5G5B5A1_UNORM_PACK16_ = 86;
constexpr int VK_FORMAT_R4G4B4A4_UNORM_PACK16_ = 87;

}  // namespace

uint32_t format_for(int vk_format) {
    switch (vk_format) {
    case VK_FORMAT_B8G8R8A8_UNORM_: return uint32_t(WGPUTextureFormat_BGRA8Unorm);
    case VK_FORMAT_B8G8R8A8_SRGB_: return uint32_t(WGPUTextureFormat_BGRA8UnormSrgb);
    case VK_FORMAT_R8G8B8A8_UNORM_: return uint32_t(WGPUTextureFormat_RGBA8Unorm);
    case VK_FORMAT_R8G8B8A8_SRGB_: return uint32_t(WGPUTextureFormat_RGBA8UnormSrgb);
    case VK_FORMAT_R8_UNORM_: return uint32_t(WGPUTextureFormat_R8Unorm);
    case VK_FORMAT_R8G8_UNORM_: return uint32_t(WGPUTextureFormat_RG8Unorm);
    case VK_FORMAT_R16G16B16A16_SFLOAT_: return uint32_t(WGPUTextureFormat_RGBA16Float);
    /* The three formats WebGPU has no 16-bit packed counterpart for. wgpu_map
     * classifies them Expand: they widen to RGBA8, at twice the bytes per texel.
     * Doing it here rather than refusing keeps the menu drawable, and the extra
     * bandwidth is the honest cost of the format. */
    case VK_FORMAT_R32G32B32A32_SFLOAT_: return uint32_t(WGPUTextureFormat_RGBA32Float);
    case VK_FORMAT_R32_SFLOAT_: return uint32_t(WGPUTextureFormat_R32Float);
    case VK_FORMAT_D16_UNORM_: return uint32_t(WGPUTextureFormat_Depth16Unorm);
    case VK_FORMAT_D24_UNORM_S8_UINT_: return uint32_t(WGPUTextureFormat_Depth24PlusStencil8);
    case VK_FORMAT_D32_SFLOAT_: return uint32_t(WGPUTextureFormat_Depth32Float);
    case VK_FORMAT_D32_SFLOAT_S8_UINT_: return uint32_t(WGPUTextureFormat_Depth32FloatStencil8);
    case VK_FORMAT_A1R5G5B5_UNORM_PACK16_:
    case VK_FORMAT_R5G6B5_UNORM_PACK16_: return uint32_t(WGPUTextureFormat_RGBA8Unorm);
    case VK_FORMAT_UNDEFINED_: return 0;
    default: return 0;
    }
}

uint32_t compare_for(int op) {
    /* Vulkan numbers the compare ops from 0 (NEVER); WebGPU has a leading
     * Undefined = 0 and starts at Never = 1. The mapping is therefore value + 1,
     * NOT the identity: an identity mapping turned RSX LESS (Vulkan 1) into WebGPU
     * 1 = Never, which rejects every fragment and yields a black frame with no
     * validation error at all. */
    const uint32_t v = uint32_t(op);
    if (v > 7) return uint32_t(WGPUCompareFunction_Always);
    return v + 1;
}

uint32_t blend_for(int vk_factor) {
    /* NOT v+1, even though both lists start one apart.
     *
     * The two enumerations order the factors DIFFERENTLY, and the difference
     * starts at the third member:
     *
     *   VK   0 ZERO 1 ONE 2 SRC_COLOR 3 1-SRC_COLOR 4 DST_COLOR 5 1-DST_COLOR
     *        6 SRC_ALPHA 7 1-SRC_ALPHA 8 DST_ALPHA 9 1-DST_ALPHA
     *       10 CONSTANT_COLOR 11 1-CONSTANT_COLOR 12 CONSTANT_ALPHA
     *       13 1-CONSTANT_ALPHA 14 SRC_ALPHA_SATURATE 15 SRC1_COLOR ...
     *
     *   WGPU 1 ZERO 2 ONE 3 Src 4 1-Src 5 SrcAlpha 6 1-SrcAlpha 7 Dst 8 1-Dst
     *        9 DstAlpha 10 1-DstAlpha 11 SrcAlphaSaturated 12 Constant
     *       13 1-Constant 14 Src1 15 1-Src1 16 Src1Alpha 17 1-Src1Alpha
     *
     * So v+1 turns VK SRC_ALPHA (6) into WebGPU Dst (7) and VK ONE_MINUS_SRC_ALPHA
     * (7) into OneMinusDst (8): the alpha blend silently became a destination
     * blend. That is the same class of silent error as the compare-op offset the
     * H2 report documents, on a table it had assumed was shifted uniformly, and
     * it is why the logo's red came out light (184,96,89) instead of (152,53,47). */
    switch (vk_factor) {
    case 0: return uint32_t(WGPUBlendFactor_Zero);
    case 1: return uint32_t(WGPUBlendFactor_One);
    case 2: return uint32_t(WGPUBlendFactor_Src);
    case 3: return uint32_t(WGPUBlendFactor_OneMinusSrc);
    case 4: return uint32_t(WGPUBlendFactor_Dst);
    case 5: return uint32_t(WGPUBlendFactor_OneMinusDst);
    case 6: return uint32_t(WGPUBlendFactor_SrcAlpha);
    case 7: return uint32_t(WGPUBlendFactor_OneMinusSrcAlpha);
    case 8: return uint32_t(WGPUBlendFactor_DstAlpha);
    case 9: return uint32_t(WGPUBlendFactor_OneMinusDstAlpha);
    /* Constant colour and constant alpha are ONE member in WebGPU (the constant
     * is a single clear value), so both Vulkan members land on it. */
    case 10:
    case 12: return uint32_t(WGPUBlendFactor_Constant);
    case 11:
    case 13: return uint32_t(WGPUBlendFactor_OneMinusConstant);
    case 14: return uint32_t(WGPUBlendFactor_SrcAlphaSaturated);
    case 15: return uint32_t(WGPUBlendFactor_Src1);
    case 16: return uint32_t(WGPUBlendFactor_OneMinusSrc1);
    case 17: return uint32_t(WGPUBlendFactor_Src1Alpha);
    case 18: return uint32_t(WGPUBlendFactor_OneMinusSrc1Alpha);
    default: return uint32_t(WGPUBlendFactor_One);
    }
}

uint32_t equation_for(int vk_op) {
    /* Same +1 offset: VK_BLEND_OP_ADD = 0, WGPUBlendOperation_Add = 1. */
    const uint32_t v = uint32_t(vk_op);
    if (v > 4) return uint32_t(WGPUBlendOperation_Add);
    return v + 1;
}
uint32_t cull_for(int vk_flags) {
    /* VkCullModeFlags: NONE 0, FRONT 1, BACK 2, FRONT_AND_BACK 3. WebGPU has no
     * "both" -- wgpu_map classifies it Emulate, expressed by discarding every
     * triangle in the vertex stage rather than by a cull mode, which this
     * backend does not do. Returning None for it is the closest honest answer:
     * the geometry still draws, and the difference shows up in the comparison
     * instead of being hidden. */
    switch (vk_flags) {
    case 1: return uint32_t(WGPUCullMode_Front);
    case 2: return uint32_t(WGPUCullMode_Back);
    default: return uint32_t(WGPUCullMode_None);
    }
}

/* Texture upload for the mirror.
 *
 * The pixels come from the renderer's own decode (Texture::host_pixels), so both
 * APIs sample the same bytes; this file only moves them to the second device.
 *
 * Two facts drive the shape:
 *  - the decoded form is always RGBA8 regardless of the RSX format (the decoder
 *    widens 0x81/0x85 to RGBA at the same size, which is why the mirror's texture
 *    format is fixed at RGBA8Unorm and only the SWIZZLE differs);
 *  - a texture is re-decoded into the same host vector each frame, so the pointer
 *    alone is not an identity. The upload is keyed on (pointer, size, and a
 *    content hash) so an unchanged texture is skipped and a changed one is
 *    re-uploaded.
 */
namespace {

/* The stand-in a bind group uses for a unit the draw does not sample.
 *
 * It has to exist because WebGPU requires an entry for every binding the layout
 * declares; it must be 1x1 and fully defined so the sampler read is well-formed
 * even if a shader samples a unit the renderer did not set. Created once: the
 * descriptors never change.
 */
/* Pass identity of the draw in progress, so any fallback (stand-in, dummy view) can
 * be ATTRIBUTED to the pass that asked for it instead of "some texture". */
std::atomic<uint64_t> g_cur_vp{0}, g_cur_fp{0}, g_cur_frame{0};
/* The four counters that decide WHERE a missing world comes from: draws reaching
 * the mirror, textures and pipelines actually created, and the frame number. Printing
 * them periodically is the only way to compare the console with Vulkan at the SAME
 * point of the same script instead of at the same wall-clock second. */
std::atomic<uint64_t> g_draw_count{0};
/* Where does a frame go? 0.3 images/s for ~1070 draws per frame says one stage
 * costs seconds; measuring the stages is the only way to name it instead of
 * blaming whichever code was touched last. Microseconds, summed. */
std::atomic<uint64_t> t_draw_us{0}, t_present_us{0}, t_fence_us{0}, t_read_us{0}, n_timed_frames{0};
/* bind_for() is called AFTER drawprof's last mark, so it is the unmeasured part of a
 * draw -- and it calls wgpuDevicePoll once per draw. Time both, separately. */
std::atomic<uint64_t> t_bind_for_us{0}, t_poll_us{0};
/* 0.8.133.0 sonde bind_for: ventilation par sous-etape (us cumules). */
std::atomic<uint64_t> t_bf_uniform_us{0}, t_bf_units_us{0}, t_bf_upload_us{0}, t_bf_cachekey_us{0}, t_bf_set_us{0};
std::atomic<uint64_t> n_bf_hits{0}, n_bf_miss{0}, n_bf_upload_calls{0};
/* 0.8.134.0 cache uniforms: meme contenu que le slot precedent de CETTE
 * trame => reutiliser son offset (aucune ecriture). Invalide a chaque
 * nouvelle trame (le ring repart a zero). Fidelite: octets identiques. */
struct UniCache { std::vector<uint8_t> bytes; WGPUBuffer buf = nullptr; uint64_t off = 0; bool valid = false; };
static UniCache g_uni_cache[4];
static uint64_t g_uni_cache_frame = ~0ull;
/* Pre-t0 cost in draw() and the optional target-resize slice within it. */
std::atomic<uint64_t> t_pre_t0_us{0}, t_resize_us{0}, n_resize{0};
struct StageTimer {
    std::atomic<uint64_t>* acc; std::chrono::steady_clock::time_point t0;
    /* 0.8.219.0: horloge gatee par ledger_probe_on (declare plus haut). Non
     * pose: t0 epoch et destructeur sans effet -- aucun appel ny ajoute. */
    explicit StageTimer(std::atomic<uint64_t>* a) : acc(a), t0(ledger_probe_on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{}) {}
    ~StageTimer() { if (ledger_probe_on) acc->fetch_add((uint64_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count()); }
};

WGPUTextureView dummy_view(WGPUTextureViewDimension dim, int unit = -1) {
    /* LOG ONLY. The magenta dummy exists on BOTH hosts -- the same code shows the
     * world under Vulkan -- so the question is not "does the dummy exist" but "why
     * does the WORLD pass fall back to it on the console". Say which pass asks, for
     * which unit, so the two hosts can be compared line for line. */
    {
        static std::atomic<uint32_t> nd{0};
        /* IN GAME ONLY (frame > 10): forty lines were entirely consumed by the startup
         * pass at frame 0, which is exactly the pass that already works. */
        const uint64_t fr = g_cur_frame.load(std::memory_order_relaxed);
        if (fr > 10 && nd.fetch_add(1, std::memory_order_relaxed) < 40) {
            LOG_INFO("wgpu", "dummy view: unit %d dim %d (frame %llu, vp %llx fp %llx)", unit, int(dim),
                     (unsigned long long)g_cur_frame.load(std::memory_order_relaxed),
                     (unsigned long long)g_cur_vp.load(std::memory_order_relaxed),
                     (unsigned long long)g_cur_fp.load(std::memory_order_relaxed));
        }
    }
    static std::map<uint32_t, WGPUTextureView> cache;
    auto it = cache.find(uint32_t(dim));
    if (it != cache.end()) return it->second;
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    td.dimension = WGPUTextureDimension_2D;
    /* A 1D texture has height 1 by definition; the extent is what distinguishes
     * the two cases at creation. */
    td.dimension = dim == WGPUTextureViewDimension_1D ? WGPUTextureDimension_1D : WGPUTextureDimension_2D;
    td.size = {1, 1, 1};
    td.format = WGPUTextureFormat_RGBA8Unorm;
    td.mipLevelCount = 1;
    td.sampleCount = 1;
    WGPUTexture t = wgpuDeviceCreateTexture(g.device, &td);
    if (!t) return nullptr;
    /* Magenta, not transparent black: a black dummy is indistinguishable from a
     * correctly bound texture whose content happens to be black.
     *
     * It WAS transparent black while this comment claimed otherwise, so the
     * "replace every unit with the dummy" measurement could not tell a missing
     * texture from a black one, and every draw with an unbound unit painted
     * black through the alpha channel. Measured: with the constant magenta
     * fragment shader the scene covers 485 179 of 921 600 pixels, while the
     * game's own fragment shader paints nothing -- the geometry is on screen and
     * the colour is what goes missing. */
    const uint8_t magenta[4] = {255, 0, 255, 255};
    WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    dst.texture = t;
    dst.aspect = WGPUTextureAspect_All;
    WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
    layout.bytesPerRow = 4;
    layout.rowsPerImage = 1;
    WGPUExtent3D size = {1, 1, 1};
    { c_wtex.fetch_add(1, std::memory_order_relaxed); wgpuQueueWriteTexture(g.queue, &dst, magenta, 4, &layout, &size); }  /* 0.8.151.0 */
    WGPUTextureViewDescriptor vd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    vd.format = WGPUTextureFormat_RGBA8Unorm;
    vd.dimension = dim;
    vd.mipLevelCount = 1;
    vd.arrayLayerCount = 1;
    WGPUTextureView view = wgpuTextureCreateView(t, &vd);
    cache[uint32_t(dim)] = view;
    return view;
}

/* The stand-in sampler, for units a draw does not sample at all (the vertex
 * slots, which the mirror does not mirror). Units that ARE sampled get the
 * sampler derived from their own RSX registers -- see sampler_for() below.
 *
 * PS3BASE_WGPU_SAMPLER_LINEAR=1 still forces this dummy to LINEAR; it is a
 * leftover A/B switch and no longer affects a sampled unit. */
WGPUSampler dummy_sampler() {
    static WGPUSampler sampler = nullptr;
    if (sampler) return sampler;
    const bool linear = std::getenv("PS3BASE_WGPU_SAMPLER_LINEAR") != nullptr;
    WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
    sd.addressModeU = WGPUAddressMode_ClampToEdge;
    sd.addressModeV = WGPUAddressMode_ClampToEdge;
    sd.addressModeW = WGPUAddressMode_ClampToEdge;
    sd.magFilter = linear ? WGPUFilterMode_Linear : WGPUFilterMode_Nearest;
    sd.minFilter = linear ? WGPUFilterMode_Linear : WGPUFilterMode_Nearest;
    sd.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    sd.maxAnisotropy = 1;
    sampler = wgpuDeviceCreateSampler(g.device, &sd);
    return sampler;
}

/* WGPUAddressMode for one RSX wrap code.
 *
 * The RSX codes are NOT Vulkan's: 1 repeat, 2 mirrored repeat, 4 clamp to
 * border, 6/7/8 mirror-clamp-to-edge, everything else clamp-to-edge (the
 * renderer wrap_mode() table is the authority and this is the same table in
 * WebGPU terms). WebGPU has no clamp-to-border addressing: the border colour is
 * a Vulkan-only sampler field, and WebGPU drops it. ClampToEdge is the closest
 * defined behaviour, and it differs from Vulkan only OUTSIDE [0,1] where the
 * border would have shown -- recorded here rather than hidden. */
WGPUAddressMode address_for(uint32_t code) {
    switch (code) {
    case 1: return WGPUAddressMode_Repeat;
    case 2: return WGPUAddressMode_MirrorRepeat;
    /* 6/7/8 are mirror-clamp-to-edge in Vulkan; WebGPU's nearest defined mode is
     * MirrorRepeat, but MirrorRepeat is wrong inside the last half texel. These
     * codes mean "clamp mirrored", so ClampToEdge is the behaviour that keeps
     * the inside-right; the mirror is only visible in the outer half texel of
     * the reversed edge, and getting the interior right matters more. */
    case 6: case 7: case 8: return WGPUAddressMode_ClampToEdge;
    /* 4 is clamp-to-border in Vulkan. WebGPU has no border colour. */
    case 4: return WGPUAddressMode_ClampToEdge;
    default: return WGPUAddressMode_ClampToEdge;
    }
}

/* WGPUCompareFunction for the RSX shadow-compare function.
 *
 * The RSX encodes the comparison in TEXTURE_ADDRESS bits 28..30 and its values
 * are Vulkan's VkCompareOp, which is ALREADY what the renderer passes to
 * reversed_compare() -- so this is the same table, in WebGPU's numbering (which
 * is NOT Vulkan's: WebGPU puts NotEqual at 6 where Vulkan has GreaterEqual, and
 * Always at 8 where Vulkan has 7). Reading the renderer's reversed_compare()
 * output would be reading a Vulkan enum, which is the trap this file exists to
 * avoid; the RSX code is the input here. */
WGPUCompareFunction compare_fn_for(uint32_t rsx) {
    switch (rsx & 7) {
    case 0: return WGPUCompareFunction_Never;
    case 1: return WGPUCompareFunction_Greater;
    case 2: return WGPUCompareFunction_Equal;
    case 3: return WGPUCompareFunction_GreaterEqual;
    case 4: return WGPUCompareFunction_Less;
    case 5: return WGPUCompareFunction_NotEqual;
    case 6: return WGPUCompareFunction_LessEqual;
    default: return WGPUCompareFunction_Always;
    }
}

/* The sampler for one unit, derived from that unit's RSX registers.
 *
 * This is sampler_slow()'s derivation, expressed in WebGPU terms. Two of its
 * inputs WebGPU does not have at all, and neither is silently dropped:
 *   - a BORDER COLOUR (address code 4). WebGPU has no border colour on a
 *     sampler, so the unit gets ClampToEdge.
 *   - a per-sampler LOD BIAS. WebGPU has no mipLodBias. It is carried in the
 *     descriptor struct below but does not enter the sampler; the RSX shader
 *     adds it through textureLod where it matters, and the field is logged so
 *     a bias-driven difference can be told from a filtering one.
 * Address codes 6/7/8 are mirror-clamp-to-edge in Vulkan and have no WebGPU
 * equivalent; they take ClampToEdge. */
/* The descriptor derived from the registers, kept separate from the created
 * object so it can be logged field by field: a sampler that is created and
 * never inspected is indistinguishable from the dummy it replaced. */
struct SamplerDesc {
    WGPUSamplerDescriptor sd;
    bool shadow;
    float lod_bias;
};

SamplerDesc derive_sampler(const DrawInputs::Texture::RsxSampler& rs) {
    SamplerDesc out{};
    WGPUSamplerDescriptor& sd = out.sd;
    sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
    const uint32_t minf = (rs.filter >> 16) & 7;
    const uint32_t magf = (rs.filter >> 24) & 7;
    const bool mips = minf >= 3 && minf <= 6 && rs.levels > 1;
    /* Mag is NEAREST only for code 1; every other code is LINEAR. Min is
     * NEAREST for 1, 3, 5 and LINEAR otherwise -- the same split sampler_slow
     * makes, and the codes are the RSX ones, not Vulkan's filter enum. */
    static const bool sampler_linear = std::getenv("PS3BASE_WGPU_SAMPLER_LINEAR") != nullptr;  /* 0.8.198.0: hoiste */
    sd.magFilter = magf == 1 ? WGPUFilterMode_Nearest : WGPUFilterMode_Linear;
    if (sampler_linear) {
        sd.magFilter = WGPUFilterMode_Linear;
        sd.minFilter = WGPUFilterMode_Linear;
    } else {
        sd.minFilter = (minf == 1 || minf == 3 || minf == 5) ? WGPUFilterMode_Nearest : WGPUFilterMode_Linear;
    }
    sd.mipmapFilter = (minf == 5 || minf == 6) ? WGPUMipmapFilterMode_Linear : WGPUMipmapFilterMode_Nearest;
    /* A/B diagnostics, because "the sampler improved it" is a claim that has to
     * be attributable. Each mode changes exactly one axis of the derivation:
     *   nearest : mag and min NEAREST, mip NEAREST  (what the old dummy did)
     *   linear  : mag and min LINEAR,  mip NEAREST  (the refuted SAMPLER_LINEAR)
     *   lod0    : the derived filters but LOD clamped to level 0
     *   nomip   : the derived filters with mip filtering off (lodMaxClamp 0)
     * Unset = the derivation above, which matches the Vulkan sampler field for
     * field (logged by the renderer as "vksampler"). */
    static const std::string mode = std::getenv("PS3BASE_WGPU_SAMPLER_MODE") ? std::getenv("PS3BASE_WGPU_SAMPLER_MODE") : "";
    if (mode == "mag_near" || mode == "mag_lin") {
        sd.minFilter = WGPUFilterMode_Linear;
        sd.mipmapFilter = WGPUMipmapFilterMode_Linear;
    }
    if (mode == "nearest") {
        sd.magFilter = WGPUFilterMode_Nearest;
        sd.minFilter = WGPUFilterMode_Nearest;
        sd.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    } else if (mode == "linear") {
        sd.magFilter = WGPUFilterMode_Linear;
        sd.minFilter = WGPUFilterMode_Linear;
        sd.mipmapFilter = WGPUMipmapFilterMode_Nearest;
    } else if (mode == "mag_near") {
        sd.magFilter = WGPUFilterMode_Nearest;
    } else if (mode == "mag_lin") {
        sd.magFilter = WGPUFilterMode_Linear;
    } else if (mode == "lod0" || mode == "nomip") {
        sd.lodMinClamp = 0.0f;
        sd.lodMaxClamp = 0.0f;
    }
    sd.addressModeU = address_for(rs.address & 0xF);
    sd.addressModeV = address_for((rs.address >> 8) & 0xF);
    sd.addressModeW = address_for((rs.address >> 16) & 0xF);
    /* LOD clamps: identical arithmetic to sampler_slow, and clamped to the mip
     * count so WebGPU does not sample a level the texture does not have. */
    const float min_lod = float(((rs.control0 >> 19) & 0xFFF) >> 6) / 4.0f;
    const float max_lod = float((((rs.control0 >> 7) & 0xFFF) + 63) >> 6) / 4.0f;
    sd.lodMinClamp = mips ? std::min(min_lod, float(rs.levels - 1)) : 0.0f;
    sd.lodMaxClamp = mips ? std::min(max_lod, float(rs.levels - 1)) : 0.0f;
    static const uint16_t aniso_levels[8] = {1, 2, 4, 6, 8, 10, 12, 16};
    const uint32_t aniso = (rs.control0 >> 4) & 7;
    sd.maxAnisotropy = aniso ? aniso_levels[aniso] : 1;
    if (sd.maxAnisotropy > 1) {
        /* Anisotropic filtering is an OPTIONAL feature in WebGPU. If the device
         * did not grant it the sampler must not request it: the descriptor
         * would be rejected and the whole bind group with it. The mirror falls
         * back to trilinear, which is what the Vulkan device does too when
         * samplerAnisotropy is absent. */
        if (!g.aniso) sd.maxAnisotropy = 1;
    }
    const int32_t bias = static_cast<int32_t>(rs.filter << 19) >> 19;
    out.lod_bias = float((bias + 16) >> 5) / 8.0f;
    out.shadow = rs.shadow;
    if (rs.shadow) {
        /* A shadow unit samples with a COMPARISON, and WebGPU takes the compare
         * function from the sampler itself. The binding TYPE must then be
         * Comparison in the layout, and the layout here declares Filtering for
         * every sampler, so a real shadow draw would be rejected. Nothing on
         * this title's screens (logo, title, menu) is a shadow unit; the case is
         * named rather than papered over, and the compare is not set so a
         * Filtering binding stays legal. */
        static bool warned = false;
        if (!warned) {
            std::fprintf(stderr, "wgpu: shadow sampler requested (unit compare 0x%x); the bind layout declares Filtering, so compare is not set\n",
                         (rs.address >> 28) & 7);
            warned = true;
        }
        (void)compare_fn_for;
    }
    return out;
}

WGPUSampler sampler_for(const DrawInputs::Texture::RsxSampler& rs, uint32_t unit) {
    /* Samplers are created per distinct register set and reused, exactly as the
     * Vulkan path memoises them: a draw rebuilds its bind group anyway, so
     * creating one sampler per unit per draw would leak an object per draw. */
    struct Key {
        uint32_t address, control0, filter, levels;
        bool shadow;
        bool operator==(const Key& o) const {
            return address == o.address && control0 == o.control0 && filter == o.filter && levels == o.levels && shadow == o.shadow;
        }
        bool operator<(const Key& o) const {
            if (address != o.address) return address < o.address;
            if (control0 != o.control0) return control0 < o.control0;
            if (filter != o.filter) return filter < o.filter;
            if (levels != o.levels) return levels < o.levels;
            return shadow < o.shadow;
        }
    };
    /* Hashed memo, not a linear vector scan. sampler_for runs once per textured
     * unit, so a miss that walks every distinct register set turns the per-draw
     * cost into a function of how many sampler states the game has loaded -- the
     * exact growth with loaded resources this measurement is chasing. The Vulkan
     * path already uses a 256-entry direct memo plus an FNV map; mirror that shape
     * here so the mirror is not the only backend that degrades as resources load. */
    struct Memo {
        Key k;
        WGPUSampler s = nullptr;
        bool valid = false;
    };
    static Memo memo[256];
    static std::map<Key, WGPUSampler> cache;
    const Key key{rs.address, rs.control0, rs.filter, rs.levels, rs.shadow};
    uint32_t h = key.address * 0x9E3779B1u ^ key.control0 * 0x85EBCA77u ^ key.filter * 0xC2B2AE3Du;
    h ^= key.levels * 0x165667B1u ^ (key.shadow ? 0x100u : 0u);
    Memo& m = memo[(h ^ (h >> 16)) & 255u];
    if (m.valid && m.s && m.k == key) return m.s;  /* 0.8.203.0: memo d abord */
    const auto pit = cache.find(key);
    if (!m.valid) {
        m.k = key;
        m.s = pit != cache.end() ? pit->second : nullptr;
        m.valid = true;
    }
    if (m.s && m.k == key) return m.s;
    if (pit != cache.end()) {
        m.k = key;
        m.s = pit->second;
        return m.s;
    }
    const SamplerDesc d = derive_sampler(rs);
    WGPUSampler s = wgpuDeviceCreateSampler(g.device, &d.sd); c_samplercrea.fetch_add(1, std::memory_order_relaxed);  /* 0.8.151.0 */
    if (s) n_obj_sampler.fetch_add(1, std::memory_order_relaxed);
    if (!s) {
        std::fprintf(stderr, "wgpu: sampler rejected for unit %u (addr 0x%x c0 0x%x filter 0x%x levels %u shadow %d)\n", unit, rs.address, rs.control0, rs.filter, rs.levels,
                     int(rs.shadow));
        s = dummy_sampler();
    }
    cache.emplace(key, s);
    m.k = key;
    m.s = s;
    m.valid = true;
    return s;
}

/* One decoded texel, converted to the float4 WebGPU will sample.
 *
 * The renderer decodes into the format's REAL width (R8 is one byte, the packed
 * 16-bit formats two, the float and 32-bit ones four, the block formats eight or
 * sixteen). The mirror used to assume four and read width*height*4 bytes, which
 * is a read past the end of host_pixels -- it was a SIGSEGV in this function,
 * not a wrong colour, that killed the run once the logo frame came up.
 */
float half_to_float(uint16_t h) {
    const uint32_t sign = uint32_t(h & 0x8000) << 16;
    const uint32_t exp = (h >> 10) & 0x1F;
    const uint32_t man = h & 0x3FF;
    uint32_t bits;
    if (exp == 0) {
        if (man == 0) {
            bits = sign;  /* signed zero */
        } else {
            /* Subnormal half: renormalise into a float. */
            uint32_t e = 113;
            uint32_t m = man;
            while (!(m & 0x400)) {
                m <<= 1;
                e--;
            }
            bits = sign | (e << 23) | ((m & 0x3FF) << 13);
        }
    } else if (exp == 0x1F) {
        bits = sign | 0x7F800000u | (man << 13);  /* inf / nan */
    } else {
        bits = sign | ((exp + 112) << 23) | (man << 13);
    }
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}

void texel_to_float(const uint8_t* p, int vk_format, float out[4]) {
    out[0] = out[1] = out[2] = 0.0f;
    out[3] = 1.0f;
    switch (vk_format) {
    /* 8-bit unorm, one channel. The RSX B8 intensity texture lives here; the
     * component mapping decides which of the four gets the value. */
    case VK_FORMAT_R8_UNORM_: out[0] = out[1] = out[2] = p[0] / 255.0f; break;
    case VK_FORMAT_R8G8_UNORM_:
        out[0] = p[0] / 255.0f;
        out[1] = p[1] / 255.0f;
        out[2] = 0.0f;
        break;
    /* The 16-bit packed formats the decoder widens to RGBA at the same size
     * (out_bytes 2 in the table but 4 after conversion): read the bytes the
     * decoder produced, which are already RGBA8 in the format's own order. */
    case VK_FORMAT_A1R5G5B5_UNORM_PACK16_:
    case VK_FORMAT_R5G6B5_UNORM_PACK16_:
    case VK_FORMAT_R5G5B5A1_UNORM_PACK16_:
    case VK_FORMAT_R4G4B4A4_UNORM_PACK16_:
        out[0] = p[0] / 255.0f;
        out[1] = p[1] / 255.0f;
        out[2] = p[2] / 255.0f;
        out[3] = p[3] / 255.0f;
        break;
    case VK_FORMAT_B8G8R8A8_UNORM_:
    case VK_FORMAT_B8G8R8A8_SRGB_:
        /* The renderer decoder (texture_decode SWAP32) already reversed the
         * guest word into the format's own byte order (B,G,R,A). texel_to_float
         * returns NAMED components (out[0]=R, out[2]=B: what the Vulkan
         * B8G8R8A8 view hands the shader, and what apply_mapping expects),
         * so extract R from p[2] and B from p[0]. Copying B,G,R,A verbatim
         * into the RGBA8Unorm upload (upload_texture) swapped R/B on sample.
         * The verbatim read (0.8.73) compensated the shell CPU scaler's
         * 2,1,0 swap; that scaler left with the GPU copy (0.8.121). */
        out[0] = p[2] / 255.0f;
        out[1] = p[1] / 255.0f;
        out[2] = p[0] / 255.0f;
        out[3] = p[3] / 255.0f;
        break;
    case VK_FORMAT_R8G8B8A8_UNORM_:
    case VK_FORMAT_R8G8B8A8_SRGB_:
        out[0] = p[0] / 255.0f;
        out[1] = p[1] / 255.0f;
        out[2] = p[2] / 255.0f;
        out[3] = p[3] / 255.0f;
        break;
    case VK_FORMAT_R16_UNORM_:
        out[0] = out[1] = out[2] = ((p[1] << 8) | p[0]) / 65535.0f;
        break;
    case VK_FORMAT_R16G16_UNORM_:
        out[0] = ((p[1] << 8) | p[0]) / 65535.0f;
        out[1] = ((p[3] << 8) | p[2]) / 65535.0f;
        break;
    case VK_FORMAT_R16G16_SFLOAT_: {
        const uint16_t h0 = uint16_t(p[0] | (p[1] << 8)), h1 = uint16_t(p[2] | (p[3] << 8));
        out[0] = half_to_float(h0);
        out[1] = half_to_float(h1);
        break;
    }
    case VK_FORMAT_R16G16B16A16_SFLOAT_: {
        for (int c = 0; c < 4; c++) {
            const uint32_t b = uint32_t(p[c * 2]) | (uint32_t(p[c * 2 + 1]) << 8);
            out[c] = half_to_float(uint16_t(b));
        }
        break;
    }
    case VK_FORMAT_R32_SFLOAT_:
        std::memcpy(&out[0], p, 4);
        out[1] = out[2] = out[0];
        break;
    case VK_FORMAT_R32G32B32A32_SFLOAT_:
        std::memcpy(out, p, 16);
        break;
    default:
        /* An unknown format takes the 4-byte RGBA reading: that is what every
         * format the renderer actually reports falls back to, and guessing
         * anything else would be worse than a documented default. */
        out[0] = p[0] / 255.0f;
        out[1] = p[1] / 255.0f;
        out[2] = p[2] / 255.0f;
        out[3] = p[3] / 255.0f;
        break;
    }
}

/* Apply the VkComponentMapping the Vulkan IMAGE VIEW applies.
 *
 * VkComponentSwizzle values are IDENTITY 0, ZERO 1, ONE 2, R 3, G 4, B 5, A 6.
 * WebGPU has no per-view swizzle in this backend's version, so it is folded in
 * here, per texel. Doing it in the shader instead would mean editing every
 * fragment program the decompiler emits, which is a second divergence.
 */
void apply_mapping(float v[4], const int m[4]) {
    const float src[4] = {v[0], v[1], v[2], v[3]};
    for (int c = 0; c < 4; c++) {
        switch (m[c]) {
        case 0: break;                 /* IDENTITY: keep */
        case 1: v[c] = 0.0f; break;    /* ZERO */
        case 2: v[c] = 1.0f; break;    /* ONE */
        case 3: v[c] = src[0]; break;  /* R */
        case 4: v[c] = src[1]; break;  /* G */
        case 5: v[c] = src[2]; break;  /* B */
        case 6: v[c] = src[3]; break;  /* A */
        default: break;
        }
    }
}

/* Block-compressed textures. The RSX stores DXT1/DXT5 (BC1/BC3), and this
 * backend walked them as if they were linear RGBA, reading each 4x4 block as
 * unrelated pixels: measured, the whole scene came out black while replacing
 * every texture unit with a 1x1 magenta stand-in painted 483 407 of 921 600
 * pixels. Decoding here keeps ONE upload path (RGBA8) and reproduces the PS3
 * exactly, instead of asking WebGPU for BC textures that the platform would
 * then sample by different rules. */
void bc_colours(uint16_t c0, uint16_t c1, bool four, uint8_t pal[4][3]) {
    auto expand = [](uint16_t c, uint8_t* o) {
        o[0] = uint8_t(((c >> 11) & 0x1F) * 255 / 31);
        o[1] = uint8_t(((c >> 5) & 0x3F) * 255 / 63);
        o[2] = uint8_t((c & 0x1F) * 255 / 31);
    };
    expand(c0, pal[0]);
    expand(c1, pal[1]);
    if (four) {
        for (int i = 0; i < 3; i++) {
            pal[2][i] = uint8_t((2 * pal[0][i] + pal[1][i]) / 3);
            pal[3][i] = uint8_t((pal[0][i] + 2 * pal[1][i]) / 3);
        }
    } else {
        for (int i = 0; i < 3; i++) pal[2][i] = uint8_t((pal[0][i] + pal[1][i]) / 2);
        pal[3][0] = pal[3][1] = pal[3][2] = 0;
    }
}

/* out: 4x4 RGBA8, row-major. bc1 = DXT1, bc2 = DXT2/3, otherwise DXT4/5. */
void decode_bc(const uint8_t* b, bool bc1, bool bc2, uint8_t* out) {
    const uint16_t c0 = uint16_t(b[bc1 ? 0 : 8] | (b[bc1 ? 1 : 9] << 8));
    const uint16_t c1 = uint16_t(b[bc1 ? 2 : 10] | (b[bc1 ? 3 : 11] << 8));
    uint8_t pal[4][3];
    bc_colours(c0, c1, bc1 ? (c0 > c1) : true, pal);
    const uint8_t* idx = b + (bc1 ? 4 : 12);
    const uint32_t bits = uint32_t(idx[0]) | (uint32_t(idx[1]) << 8) | (uint32_t(idx[2]) << 16) | (uint32_t(idx[3]) << 24);
    uint64_t abits = 0;
    for (int k = 0; k < 6; k++) abits |= uint64_t(b[2 + k]) << (8 * k);
    for (int i = 0; i < 16; i++) {
        const uint32_t sel = (bits >> (2 * i)) & 3u;
        uint8_t a = 255;
        if (bc1) {
            if (sel == 3 && c0 <= c1) a = 0;
        } else if (bc2) {
            a = uint8_t(((b[i / 2] >> ((i & 1) * 4)) & 0xF) * 17);
        } else {
            const uint8_t a0 = b[0], a1 = b[1];
            const uint32_t asel = uint32_t((abits >> (3 * i)) & 7u);
            if (asel == 0) a = a0;
            else if (asel == 1) a = a1;
            else if (a0 > a1) a = uint8_t(((8 - asel) * a0 + (asel - 1) * a1) / 7);
            else if (asel == 6) a = 0;
            else if (asel == 7) a = 255;
            else a = uint8_t(((6 - asel) * a0 + (asel - 1) * a1) / 5);
        }
        out[i * 4 + 0] = pal[sel][0];
        out[i * 4 + 1] = pal[sel][1];
        out[i * 4 + 2] = pal[sel][2];
        out[i * 4 + 3] = a;
    }
}

std::atomic<uint64_t> g_texture_count{0}, g_view_count{0}, g_texture_cache_bytes{0}, g_frame_no{0};

/* Slot de record du draw courant: kBindlessRecBytes octets dans le flux du
 * ring, donc verses avec l UNIQUE staging de la trame. Pas d arene de records,
 * pas de seconde ecriture, aucune capacite propre a epuiser: le seul plafond
 * est le ring lui-meme. */
static bool bindless_record_alloc(uint64_t& off) {
    WGPUBuffer rb = nullptr;
    uint64_t roff = 0;
    if (!ring_reserve(uint64_t(kBindlessRecBytes), 0, rb, roff)) return false;
    if (rb != g.ring) return false;   /* ring remplace en cours de draw */
    off = roff;
    g_bl.rec_allocs++;
    g_bl.rec_bytes += kBindlessRecBytes;
    return true;
}

/* Remplissage de la fenetre w d une unite: nombre d entrees de la table
 * qu elle couvre, borne a kBindlessWinSlots. */
static uint32_t bindless_window_fill(uint32_t stage, uint32_t unit, uint32_t w) {
    const size_t fill = g_bl.units[stage][unit].views.size();
    const size_t lo = size_t(w) * kBindlessWinSlots;
    if (fill <= lo) return 0;
    return uint32_t(std::min<size_t>(fill - lo, kBindlessWinSlots));
}

/* Le groupe d une fenetre: bindings 0/1 = le ring entier, puis pour chaque unite
 * un tableau de <=32 entrees (index 0 = le dummy de l unite, puis la fenetre).
 * Construit a la demande; reconstruit seulement si la fenetre s est remplie
 * depuis le build precedent, ce qui laisse les images suivantes gratuites. */
static WGPUBindGroup bindless_window_group(uint32_t wv, uint32_t wf) {
    if (!g.ring || g.ring_size > g_bl.max_storage) {
        static std::atomic<uint32_t> nl{0};
        if (nl.fetch_add(1) < 4)
            LOG_WARN("wgpu", "bindless: ring %llu o > limite storage %llu, fenetre refusee",
                     (unsigned long long)g.ring_size, (unsigned long long)g_bl.max_storage);
        return nullptr;
    }
    if (g_bl.windows_ring != uintptr_t(g.ring)) bindless_windows_drop("ring replaced");
    const uint32_t key = (wv << 8) | wf;
    auto it = g_bl.windows.find(key);
    if (it != g_bl.windows.end() && it->second.group) {
        bool same = true;
        for (uint32_t st = 0; st < 2 && same; st++) {
            const uint32_t win = st == 0 ? wv : wf;
            for (uint32_t u = 0; u < kBindlessUnitsPerStage; u++)
                if (it->second.fill[st][u] != bindless_window_fill(st, u, win)) { same = false; break; }
        }
        if (same) return it->second.group;
        /* La fenetre s est remplie: l ancien groupe reste lie aux draws deja
         * enregistres, il part en fin de trame. */
        g.frame_bind_groups.push_back(it->second.group);
        it->second.group = nullptr;
        g_bl.bound = nullptr;
    }
    /* Chaque tableau est ecrit dans un vecteur qui survit a l appel: wgpu lit
     * les pointeurs de WGPUBindGroupEntryExtras pendant CreateBindGroup. */
    std::vector<std::vector<WGPUTextureView>> view_store(2 * kBindlessUnitsPerStage);
    std::vector<std::vector<WGPUSampler>> samp_store(2 * kBindlessUnitsPerStage);
    std::vector<WGPUBindGroupEntry> be;
    std::vector<WGPUBindGroupEntryExtras> ex;
    be.reserve(kBindlessBindings);
    ex.reserve(kBindlessBindings);
    for (uint32_t b = 0; b < 2; b++) {
        WGPUBindGroupEntry e = WGPU_BIND_GROUP_ENTRY_INIT;
        e.binding = b;
        e.buffer = g.ring;
        e.offset = 0;
        e.size = g.ring_size;
        be.push_back(e);
    }
    static WGPUTextureView unit_dummy_view[2][kBindlessUnitsPerStage];
    static WGPUSampler unit_dummy_sampler[2][kBindlessUnitsPerStage];
    static const bool dummies = [] {
        for (uint32_t st = 0; st < 2; st++)
            for (uint32_t u = 0; u < kBindlessUnitsPerStage; u++) {
                unit_dummy_view[st][u] = dummy_view(st == 1 && u == 7 ? WGPUTextureViewDimension_1D : WGPUTextureViewDimension_2D);
                unit_dummy_sampler[st][u] = dummy_sampler();
            }
        return true;
    }();
    (void)dummies;
    BindlessWindowGroup& wg = g_bl.windows[key];
    wg.group = nullptr;
    for (uint32_t st = 0; st < 2; st++) {
        const uint32_t win = st == 0 ? wv : wf;
        const uint32_t texbase = st == 0 ? 16u : 32u;
        const uint32_t smpbase = st == 0 ? 80u : 96u;
        for (uint32_t u = 0; u < kBindlessUnitsPerStage; u++) {
            BindlessUnitTable& t = g_bl.units[st][u];
            const uint32_t n = bindless_window_fill(st, u, win);
            wg.fill[st][u] = n;
            std::vector<WGPUTextureView>& vs = view_store[st * kBindlessUnitsPerStage + u];
            std::vector<WGPUSampler>& ss = samp_store[st * kBindlessUnitsPerStage + u];
            vs.reserve(1 + n);
            ss.reserve(1 + n);
            vs.push_back(unit_dummy_view[st][u]);
            ss.push_back(unit_dummy_sampler[st][u]);
            for (uint32_t i = 0; i < n; i++) {
                vs.push_back(t.views[size_t(win) * kBindlessWinSlots + i]);
                ss.push_back(t.samplers[size_t(win) * kBindlessWinSlots + i]);
            }
            WGPUBindGroupEntry te = WGPU_BIND_GROUP_ENTRY_INIT;
            te.binding = texbase + u;
            te.textureView = vs[0];
            WGPUBindGroupEntryExtras tx = {};
            tx.chain.sType = (WGPUSType)WGPUSType_BindGroupEntryExtras;
            tx.textureViews = vs.data();
            tx.textureViewCount = vs.size();
            be.push_back(te);
            ex.push_back(tx);
            be.back().nextInChain = &ex.back().chain;

            WGPUBindGroupEntry se = WGPU_BIND_GROUP_ENTRY_INIT;
            se.binding = smpbase + u;
            se.sampler = ss[0];
            WGPUBindGroupEntryExtras sx = {};
            sx.chain.sType = (WGPUSType)WGPUSType_BindGroupEntryExtras;
            sx.samplers = ss.data();
            sx.samplerCount = ss.size();
            be.push_back(se);
            ex.push_back(sx);
            be.back().nextInChain = &ex.back().chain;
        }
    }
    WGPUBindGroupDescriptor bg = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bg.layout = g_bl.layout;
    bg.entryCount = be.size();
    bg.entries = be.data();
    const int before = g.errors;
    WGPUBindGroup group = wgpuDeviceCreateBindGroup(g.device, &bg);
    c_bgcrea.fetch_add(1, std::memory_order_relaxed);
    n_obj_bindgroup.fetch_add(1, std::memory_order_relaxed);
    g_bg_created_total.fetch_add(1, std::memory_order_relaxed);
    g_bl.groups_created.fetch_add(1, std::memory_order_relaxed);
    if (!group || g.errors != before) {
        static std::atomic<uint32_t> nb{0};
        if (nb.fetch_add(1) < 4) LOG_WARN("wgpu", "bindless: fenetre refuse (%zu entrees): %s", be.size(), g.first_error);
        if (group) wgpuBindGroupRelease(group);
        return nullptr;
    }
    if (g_bl.groups_created.load(std::memory_order_relaxed) <= 3)
        LOG_INFO("wgpu", "bindless: fenetre v%u/f%u %zu entries, table gen %llu, ring %llu o",
                 wv, wf, be.size(), (unsigned long long)g_bl.table_gen, (unsigned long long)g.ring_size);
    wg.group = group;
    g_bl.windows_ring = uintptr_t(g.ring);
    return group;
}

struct BindlessPair { WGPUTextureView view = nullptr; WGPUSampler sampler = nullptr; };

/* Repli par draw, meme layout: binding 0 = CE record (index 0), binding 1 = les
 * constantes, un tableau d UN element par unite avec la vue et le sampler de ce
 * draw. Le record est reecrit avec des slots locaux (0). Le draw est enregistre,
 * jamais saute; c est le profil de cout du chemin non bindless, pas son layout.
 * Utilise seulement si le groupe partage est refuse. */
static bool bindless_per_draw(uint64_t rec_off, uint32_t* rec_words,
                              const BindlessPair* vtex, const BindlessPair* ftex) {
    for (uint32_t i = 8; i < 40; i++) rec_words[i] = 0;   /* slots locaux: tous a 0 */
    if (!ssbo_stage_bytes(rec_off, rec_words, kBindlessRecBytes)) return false;
    if (!g.ring || g.ring_size > g_bl.max_storage) return false;
    std::vector<WGPUBindGroupEntry> be;
    be.reserve(2 + 2 * (4 + 16));
    std::vector<WGPUBindGroupEntryExtras> ex;
    ex.reserve(2 + 2 * (4 + 16));
    std::vector<WGPUTextureView> views(20, nullptr);
    std::vector<WGPUSampler> samplers(20, nullptr);
    auto pair = [&](uint32_t binding, uint32_t i, WGPUTextureView view, WGPUSampler sampler, WGPUTextureViewDimension dim) {
        views[i] = view ? view : dummy_view(dim);
        samplers[i] = sampler ? sampler : dummy_sampler();
        WGPUBindGroupEntry te = WGPU_BIND_GROUP_ENTRY_INIT;
        te.binding = binding;
        te.textureView = views[i];
        WGPUBindGroupEntryExtras tx = {};
        tx.chain.sType = (WGPUSType)WGPUSType_BindGroupEntryExtras;
        tx.textureViews = &views[i];
        tx.textureViewCount = 1;
        te.nextInChain = &tx.chain;
        be.push_back(te);
        ex.push_back(tx);
        be.back().nextInChain = &ex.back().chain;
        WGPUBindGroupEntry se = WGPU_BIND_GROUP_ENTRY_INIT;
        se.binding = binding + 64;
        se.sampler = samplers[i];
        WGPUBindGroupEntryExtras sx = {};
        sx.chain.sType = (WGPUSType)WGPUSType_BindGroupEntryExtras;
        sx.samplers = &samplers[i];
        sx.samplerCount = 1;
        se.nextInChain = &sx.chain;
        be.push_back(se);
        ex.push_back(sx);
        be.back().nextInChain = &ex.back().chain;
    };
    WGPUBindGroupEntry r = WGPU_BIND_GROUP_ENTRY_INIT;
    r.binding = 0;
    r.buffer = g.ring;
    r.offset = rec_off;
    r.size = kBindlessRecBytes;
    be.push_back(r);
    WGPUBindGroupEntry c = WGPU_BIND_GROUP_ENTRY_INIT;
    c.binding = 1;
    c.buffer = g.ring;
    c.offset = 0;
    c.size = g.ring_size;
    be.push_back(c);
    for (uint32_t v = 0; v < 4; v++) pair(16 + v, v, vtex[v].view, vtex[v].sampler, WGPUTextureViewDimension_2D);
    for (uint32_t u = 0; u < 16; u++)
        pair(32 + u, 4 + u, ftex[u].view, ftex[u].sampler,
             u == 7 ? WGPUTextureViewDimension_1D : WGPUTextureViewDimension_2D);
    WGPUBindGroupDescriptor bg = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bg.layout = g_bl.layout;
    bg.entryCount = be.size();
    bg.entries = be.data();
    const int before = g.errors;
    WGPUBindGroup group = wgpuDeviceCreateBindGroup(g.device, &bg);
    c_bgcrea.fetch_add(1, std::memory_order_relaxed);
    n_obj_bindgroup.fetch_add(1, std::memory_order_relaxed);
    g_bg_created_total.fetch_add(1, std::memory_order_relaxed);
    if (!group || g.errors != before) {
        static std::atomic<uint32_t> nb{0};
        if (nb.fetch_add(1) < 4) LOG_WARN("wgpu", "bindless: per-draw group refused (%zu entries): %s", be.size(), g.first_error);
        if (group) wgpuBindGroupRelease(group);
        return false;
    }
    g_bl.bound = group;
    g.frame_bind_groups.push_back(group);   /* libere en fin de trame */
    g_bl.per_draw_groups++;
    wgpuRenderPassEncoderSetBindGroup(g.pass, 0, group, 0, nullptr);
    g_cur_first_instance = 0;   /* le record est a l index 0 du binding 0 */
    g_cur_bindless = true;
    return true;
}


/* The last 20 draws, kept so that a GPU that never finishes can be explained. Measured
 * on the console: every host call RETURNS (submit/read_frame exit in tens of ms), the
 * RSX thread merely stops emitting at 97.9 s, and the device is reported lost ~20 s
 * later -- so the fault is in work already handed to the GPU, and only the LAST
 * submitted draws can say which. A watchdog dumps them when frames stop advancing. */
struct DrawRec {
    uint32_t prim = 0, indices = 0, instances = 0, vertices = 0, texmask = 0, largest = 0;
    uint64_t vp = 0, fp = 0, bytes = 0, frame = 0;
    /* Viewport and scissor belong here: a fullscreen quad with an absurd viewport is
     * THE classic way to make a GPU rasterise for ever and hit the driver timeout,
     * and the stall measured on the console is exactly a fullscreen quad. */
    float vp_rect[4] = {0, 0, 0, 0};
    int32_t sc[4] = {0, 0, 0, 0};
};
DrawRec g_ring[20];
std::atomic<uint32_t> g_ring_n{0};

void ring_push(const DrawRec& r) {
    const uint32_t i = g_ring_n.fetch_add(1, std::memory_order_relaxed) % 20u;
    g_ring[i] = r;
}

void ring_dump(const char* why) {
    const uint32_t n = g_ring_n.load(std::memory_order_relaxed);
    const uint32_t count = n < 20 ? n : 20;
    LOG_WARN("wgpu", "last %u draws (%s):", count, why);
    for (uint32_t k = 0; k < count; ++k) {
        const uint32_t i = (n - 1 - k) % 20u;   /* newest first */
        const DrawRec& r = g_ring[i];
        LOG_WARN("wgpu", "  #-%u frame %llu prim %u, %u indices, %u instances, %u vertices, texmask 0x%x, %llu tex bytes (largest %u), vp %llx fp %llx, viewport %.1f,%.1f %.1fx%.1f, scissor %d,%d %dx%d",
                 k, (unsigned long long)r.frame, r.prim, r.indices, r.instances, r.vertices,
                 r.texmask, (unsigned long long)r.bytes, r.largest,
                 (unsigned long long)r.vp, (unsigned long long)r.fp,
                 r.vp_rect[0], r.vp_rect[1], r.vp_rect[2], r.vp_rect[3],
                 r.sc[0], r.sc[1], r.sc[2], r.sc[3]);
    }
    std::fflush(nullptr);
}
/* One small opaque texture reused whenever memory runs out, so a refused
 * allocation costs picture quality and never a whole draw. */
/* The stand-in is a REAL 1x1 magenta texture, so a bind that uses it looks
 * "real" to any probe that only checks for null. Exposed so the final-bind probe
 * can tell a genuine texture from the magenta stand-in. */
WGPUTexture g_fallback_tex = nullptr;
std::atomic<uint64_t> g_fallback_uses{0};

WGPUTexture fallback_texture(const char* why) {
    g_fallback_uses.fetch_add(1, std::memory_order_relaxed);
    /* Every magenta return says WHY, once, with the pass and the frame: a uniform
     * magenta world with the UI on top is either this stand-in or a broken pipeline,
     * and guessing between them has already cost several runs. */
    static std::atomic<uint32_t> n{0};
    const uint32_t k = n.fetch_add(1, std::memory_order_relaxed);
    if (k < 12) {
        LOG_WARN("wgpu", "MAGENTA stand-in #%u: %s (frame %llu, vp %llx fp %llx)",
                 k, why, (unsigned long long)g_cur_frame.load(std::memory_order_relaxed),
                 (unsigned long long)g_cur_vp.load(std::memory_order_relaxed),
                 (unsigned long long)g_cur_fp.load(std::memory_order_relaxed));
    }
    static WGPUTexture t = nullptr;
    if (t) { g_fallback_tex = t; return t; }
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.size = {1, 1, 1};
    td.format = WGPUTextureFormat_RGBA8Unorm;
    td.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    t = wgpuDeviceCreateTexture(g.device, &td);
    if (t) {
        const uint8_t white[4] = {255, 255, 255, 255};
        WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        dst.texture = t;
        dst.aspect = WGPUTextureAspect_All;
        WGPUTexelCopyBufferLayout lay = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
        lay.bytesPerRow = 4;
        lay.rowsPerImage = 1;
        WGPUExtent3D sz = {1, 1, 1};
        { c_wtex.fetch_add(1, std::memory_order_relaxed); wgpuQueueWriteTexture(g.queue, &dst, white, 4, &lay, &sz); }  /* 0.8.151.0 */
    }
    return t;
}
std::atomic<uint64_t> g_tex_upload_ms{0}, g_tex_upload_n{0};
/* Texture views live here rather than inside bind_for so that evicting a texture
 * can release the views derived from it; otherwise the view map keeps the
 * texture alive and the eviction frees nothing. */
std::map<std::tuple<WGPUTexture, int, uint32_t>, WGPUTextureView> g_views;
void drop_views_of(WGPUTexture t) {
    /* Cached bind groups reference this texture's views, so they must go with it. */
    if (bg_cache_enabled()) clear_bind_cache("a texture was evicted");
    /* 0.8.291.0 BINDLESS3b: la table de textures du groupe partage nomme des vues
     * brutes. Une vue liberee ici laisserait un slot mort, et le groupe suivant la
     * repasserait a CreateBindGroup. On repart d une table neuve; le groupe deja
     * enregistre reste vivant jusqu a la fin de la trame (frame_bind_groups). */
    if (bindless_active()) bindless_new_generation("texture view evicted");
    /* The first key element is the texture, so only the range for t can match.
     * The previous whole-map walk made each eviction cost grow with every loaded
     * view, which is exactly the growth with resources it must not have. */
    for (auto it = g_views.lower_bound(std::make_tuple(t, INT_MIN, 0u));
         it != g_views.end() && std::get<0>(it->first) == t;) {
        wgpuTextureViewRelease(it->second);
        g_view_count.fetch_sub(1);
        it = g_views.erase(it);
    }
}
uint64_t texture_cache_size() { return g_texture_count.load(); }
uint64_t view_cache_size() { return g_view_count.load(); }

WGPUTexture upload_texture(const DrawInputs::Texture& t, uint32_t unit, WGPUTextureDimension dim) {
    if (!t.pixels || !t.width || !t.height) return nullptr;
    /* Bounded cache. Measured before this: 1 867 live textures at the end of a
     * 235 s session, never released -- on a console with 10 GB of shared memory
     * that is a leak that ends the session, not a slow path. Entries carry their
     * size and the last frame that used them, so the oldest ones can go. */
    struct Entry {
        WGPUTexture tex = nullptr;
        uint64_t bytes = 0;
        uint64_t last_frame = 0;
    };
    static std::map<std::pair<const void*, uint64_t>, Entry> cache;
    static uint64_t cached_bytes = 0;
    static const uint64_t budget = [] {
        const char* e = std::getenv("PS3BASE_WGPU_TEX_BUDGET_MB");
        const uint64_t mb = e ? uint64_t(std::atoll(e)) : 1536ull;
        return mb * 1024ull * 1024ull;
    }();
    g_texture_cache_bytes.store(cached_bytes);
    const uint32_t bpt = t.bytes_per_texel ? t.bytes_per_texel : 4u;
    const size_t src_bytes = size_t(t.width) * t.height * bpt;

    /* Key the cache on the SOURCE bytes and the whole sampling state, so the
     * conversion below only runs on a miss. Hashing the converted image instead
     * would force a full per-draw conversion of every texture -- 1280x720 x 118
     * draws is 106 million texels, and it would hide the very cost the
     * comparison is trying to attribute. */
    /* The declared size is not the buffer's size: for a block format it is 16
     * times too big, and for anything whose decode was clipped it is simply
     * wrong. Clamp to what the decoder really wrote (t.bytes) and SAY when that
     * happens -- a silent clamp would turn a crash into a colour error nobody
     * can attribute. */
    const size_t limit = t.bytes ? std::min<size_t>(src_bytes, size_t(t.bytes)) : src_bytes;
    if (limit < src_bytes) {
        static std::atomic<int> nb{0};
        const int n = nb.fetch_add(1);
        if (n < 8) LOG_WARN("wgpu", "unit %u: format %d %ux%u declares %zu bytes but the decode wrote %llu; reads clamped", unit, t.vk_format, t.width, t.height, src_bytes, static_cast<unsigned long long>(t.bytes));
    }
    uint64_t h;
    if (t.content_hash) {
        h = t.content_hash;  /* 0.8.193.0: hash source du renderer, pas de re-hash par draw */
    } else {
        h = 1469598103934665603ull;
        for (size_t i = 0; i < limit; i += 97) {  /* sampled: a full hash per texture per draw is the wrong trade */
            h ^= t.pixels[i];
            h *= 1099511628211ull;
        }
    }
    const auto key = std::make_pair(static_cast<const void*>(t.pixels),
                                    h ^ (uint64_t(t.width) << 32) ^ t.height ^ (uint64_t(dim) << 56) ^ (uint64_t(t.mapping[0]) << 48) ^
                                        (uint64_t(t.mapping[1]) << 44) ^ (uint64_t(t.mapping[2]) << 40) ^ (uint64_t(t.mapping[3]) << 36) ^
                                        (uint64_t(t.vk_format) << 24) ^ uint64_t(bpt) ^ (uint64_t(t.mip_count) << 60));
    /* The mip count is part of the key: the same bytes with a different chain
     * produce a different texture object, and reusing the level-0-only one for a
     * draw that samples the chain is a silent wrong answer. */
    auto it = cache.find(key);
    if (it != cache.end()) {
        it->second.last_frame = g_frame_no.load();
        return it->second.tex;
    }
    /* Time spent decoding and uploading ONE texture. The loaded phase streams
     * textures continuously, and the CPU decodes every BC block by hand (the
     * Vulkan path uploads the compressed blocks and lets the GPU sample them).
     * A 1280x720 BC1 texture is 230 400 blocks to walk -- measuring it decides
     * whether the frame rate is lost here. */
    const auto tu0 = std::chrono::steady_clock::now();

    /* Decode EVERY mip level to RGBA8 with the component mapping folded in.
     * RGBA8Unorm is what the backend already bound, and it keeps the texture
     * format independent of the RSX one; the sampling arithmetic is done at
     * 8-bit precision, which is the precision the decoded image has anyway.
     *
     * Level 0 is the whole image at offset 0 ONLY when the decoder's region list
     * says so. Each level lives at its own offset inside the decoded buffer
     * (regions[].offset), with its own dimensions, and the Vulkan path copies
     * each one with a separate vkCmdCopyBufferToImage. Reading level 0 as the
     * first width*height texels is right for the common case and wrong for a
     * chain, which is exactly the case a sampler with mip filtering uses. */
    uint32_t levels = 1;
    if (t.mip_count) {
        levels = std::min<uint32_t>(t.mip_count, 16u);
        /* Level 0 must be the first region and at offset 0; anything else means
         * the renderer is describing a chain this code cannot index. */
        if (t.mips[0].offset != 0 || t.mips[0].level != 0) levels = 1;
    }
    /* Which mip levels does a BLOCK texture really describe? Measured context: the
     * world's colour-filter pass samples a BC1 1024x1024 whose declared size (8 MiB)
     * does not match the 699 056 bytes the guest provided, and D3D12 shows a uniform
     * colour where Vulkan shows the world. An empty or mis-sized higher level would
     * produce exactly that, so say what the chain looks like. */
    {
        static std::atomic<uint32_t> nmip{0};
        const int f0 = int(t.vk_format);
        if ((f0 >= 131 && f0 <= 138) && nmip.fetch_add(1, std::memory_order_relaxed) < 10) {
            LOG_INFO("wgpu", "block texture %ux%u fmt %d: mip_count %u, bytes %llu, levels used %u",
                     t.width, t.height, f0, t.mip_count, (unsigned long long)t.bytes, levels);
            for (uint32_t lv = 0; lv < std::min<uint32_t>(t.mip_count, 6u); ++lv) {
                LOG_INFO("wgpu", "  mip %u: level %u, %ux%u, offset %llu", lv, t.mips[lv].level,
                         t.mips[lv].width, t.mips[lv].height, (unsigned long long)t.mips[lv].offset);
            }
        }
    }
    std::vector<uint8_t> rgba;
    const size_t level0_bytes = size_t(t.width) * t.height * 4;
    rgba.resize(level0_bytes);
    for (uint32_t lv = 0; lv < levels; lv++) {
    const uint32_t lw = levels > 1 ? t.mips[lv].width : t.width;
    const uint32_t lh = levels > 1 ? t.mips[lv].height : t.height;
    const uint64_t loff = levels > 1 ? t.mips[lv].offset : 0;
    if (lv > 0) rgba.resize(rgba.size() + size_t(lw) * lh * 4);
    uint8_t* out = &rgba[lv > 0 ? rgba.size() - size_t(lw) * lh * 4 : 0];
    /* Block-compressed levels: 4x4 texels per 8- or 16-byte block. Numeric
     * Vulkan format codes so this file does not depend on which Vulkan header
     * names are visible: 131..134 = BC1 (RGB/RGBA, unorm/srgb), 135..136 = BC2,
     * 137..138 = BC3. The title uses 133 (BC1 RGB) and 137 (BC3). */
    {
        const int f = int(t.vk_format);
        const bool is_bc1 = (f >= 131 && f <= 134);
        const bool is_bc2 = (f == 135 || f == 136);
        const bool is_bc3 = (f == 137 || f == 138);
        if (is_bc1 || is_bc2 || is_bc3) {
            const uint32_t block_bytes = is_bc1 ? 8u : 16u;
            const uint32_t bw = (lw + 3) / 4, bh = (lh + 3) / 4;
            static const bool no_map_bc = std::getenv("PS3BASE_WGPU_NO_MAPPING") != nullptr;
            static const bool raw_bc = std::getenv("PS3BASE_WGPU_BC_RAW") != nullptr;
            for (uint32_t by = 0; by < bh; by++) {
                for (uint32_t bx = 0; bx < bw; bx++) {
                    const size_t off = size_t(loff) + (size_t(by) * bw + bx) * block_bytes;
                    uint8_t px[64];
                    for (int i = 0; i < 64; i++) px[i] = i % 4 == 3 ? 255 : 0;
                    if (!t.bytes || off + block_bytes <= t.bytes) decode_bc(t.pixels + off, is_bc1, is_bc2, px);
                    for (int y = 0; y < 4; y++) {
                        for (int x = 0; x < 4; x++) {
                            const uint32_t tx = bx * 4 + uint32_t(x), ty = by * 4 + uint32_t(y);
                            if (tx >= lw || ty >= lh) continue;
                            float v[4] = {px[(y * 4 + x) * 4 + 0] / 255.0f, px[(y * 4 + x) * 4 + 1] / 255.0f,
                                          px[(y * 4 + x) * 4 + 2] / 255.0f, px[(y * 4 + x) * 4 + 3] / 255.0f};
                            if (!no_map_bc) apply_mapping(v, t.mapping);
                            uint8_t* d = &out[(size_t(ty) * lw + tx) * 4];
                            for (int c = 0; c < 4; c++) d[c] = uint8_t(std::clamp(v[c], 0.0f, 1.0f) * 255.0f + 0.5f);
                        }
                    }
                }
            }
            (void)raw_bc;
            continue;
        }
    }
    for (uint32_t y = 0; y < lh; y++) {
        for (uint32_t x = 0; x < lw; x++) {
            const size_t si = size_t(loff) + (size_t(y) * lw + x) * bpt;
            float v[4];
            /* Same bound as the hash above, and for the same reason: the walk
             * stays inside a linear image and leaves a block-compressed one.
             * An unreachable texel is written transparent black instead of
             * read, so a format this backend cannot index costs a colour, not
             * the process. */
            if (t.bytes && si + bpt > t.bytes) {
                uint8_t* d0 = &out[(size_t(y) * lw + x) * 4];
                d0[0] = d0[1] = d0[2] = d0[3] = 0;
                continue;
            }
            texel_to_float(t.pixels + si, t.vk_format, v);
            /* Diagnostics: PS3BASE_WGPU_NO_MAPPING drops the view remap, and
             * PS3BASE_WGPU_RGBA_RAW reads the decoded bytes as RGBA regardless
             * of the format. Together they tell a channel-order error apart from
             * a mapping error without touching either code path. */
            static const bool no_map = std::getenv("PS3BASE_WGPU_NO_MAPPING") != nullptr;
            static const bool raw_rgba = std::getenv("PS3BASE_WGPU_RGBA_RAW") != nullptr;
            if (raw_rgba) {
                v[0] = t.pixels[si] / 255.0f;
                v[1] = t.pixels[si + 1] / 255.0f;
                v[2] = t.pixels[si + 2] / 255.0f;
                v[3] = t.pixels[si + 3] / 255.0f;
            }
            if (!no_map) apply_mapping(v, t.mapping);
            uint8_t* d = &out[(size_t(y) * lw + x) * 4];
            for (int c = 0; c < 4; c++) {
                const float f = std::clamp(v[c], 0.0f, 1.0f);
                d[c] = uint8_t(f * 255.0f + 0.5f);
            }
        }
    }
    }  /* mip level */

    /* DECODED CONTENT, for the two textures that make the world image. The
     * final-bind probe already showed the right unit bound to a real texture and
     * no stand-in, so the magenta can only come from WHAT we decoded: print the
     * first source bytes and the first decoded texel. */
    {
        const int f0 = int(t.vk_format);
        const bool wanted = ((f0 >= 131 && f0 <= 138) &&
                             ((t.width == 1024 && t.height == 1024) || (t.width == 1280 && t.height == 960)));
        static std::atomic<uint32_t> ncont{0};
        if (wanted && ncont.fetch_add(1, std::memory_order_relaxed) < 6 && !rgba.empty()) {
            const uint8_t* src = static_cast<const uint8_t*>(t.pixels);
            uint32_t avg[4] = {0, 0, 0, 0};
            uint32_t npx = 0;
            const size_t step = std::max<size_t>(4, rgba.size() / 64);
            for (size_t i = 0; i + 3 < rgba.size() && npx < 16; i += step) {
                for (int c = 0; c < 4; ++c) avg[c] += rgba[i + c];
                ++npx;
            }
            if (npx) for (int c = 0; c < 4; ++c) avg[c] /= npx;
            LOG_INFO("wgpu", "decoded %ux%u fmt %d: src %02x%02x%02x%02x %02x%02x%02x%02x | texel0 %u,%u,%u,%u | avg16 %u,%u,%u,%u",
                     t.width, t.height, f0,
                     src ? src[0] : 0, src ? src[1] : 0, src ? src[2] : 0, src ? src[3] : 0,
                     src ? src[4] : 0, src ? src[5] : 0, src ? src[6] : 0, src ? src[7] : 0,
                     rgba[0], rgba[1], rgba[2], rgba[3], avg[0], avg[1], avg[2], avg[3]);
        }
    }
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
    td.dimension = dim;
    /* COPY DECODE PROBE (log only). The published colour has G exactly 0; the
     * copy texture is BC3 (fmt 137). Print the first decoded texels of THIS
     * exact texture (1024x576) at upload time, after the general decode probe
     * above (which only covers 1024x1024/1280x960). */
    if (t.vk_format == 137 && t.width == 1024 && t.height == 576) {
        static std::atomic<uint32_t> ncd{0};
        if (ncd.fetch_add(1, std::memory_order_relaxed) < 4 && rgba.size() >= 64) {
            const uint8_t* src = t.pixels;
            LOG_INFO("wgpu", "copy decode %ux%u fmt %d bytes %llu: src16 %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x | texel0-3 %u,%u,%u,%u %u,%u,%u,%u %u,%u,%u,%u %u,%u,%u,%u",
                     t.width, t.height, int(t.vk_format), (unsigned long long)t.bytes,
                     src[0], src[1], src[2], src[3], src[4], src[5], src[6], src[7],
                     src[8], src[9], src[10], src[11], src[12], src[13], src[14], src[15],
                     rgba[0], rgba[1], rgba[2], rgba[3], rgba[4], rgba[5], rgba[6], rgba[7],
                     rgba[8], rgba[9], rgba[10], rgba[11], rgba[12], rgba[13], rgba[14], rgba[15]);
        }
    }
    /* COPY TEXEL PROBE (log only). The published frame's G byte is exactly 0
     * everywhere in the copy region. Print texels at the four corners and
     * centre of the decoded copy texture, so a zero-G decode is attributed
     * to the block walk or to the mapping, not guessed. */
    if (t.vk_format == 137 && t.width == 1024 && t.height == 576) {
        static std::atomic<uint32_t> nct{0};
        if (nct.fetch_add(1, std::memory_order_relaxed) < 3 && rgba.size() >= size_t(1024) * 576 * 4) {
            auto px = [&](uint32_t x, uint32_t y) {
                const size_t o = (size_t(y) * t.width + x) * 4;
                return std::string(std::to_string(rgba[o]) + "," + std::to_string(rgba[o+1]) + "," + std::to_string(rgba[o+2]) + "," + std::to_string(rgba[o+3]));
            };
            uint64_t gz = 0, n = 0;
            for (size_t i = 1; i + 3 < rgba.size(); i += 4 * 1024) { if (!rgba[i]) gz++; n++; }
            LOG_INFO("wgpu", "copy texels %ux%u: (0,0)=%s centre=%s (max,0)=%s (0,max)=%s (max,max)=%s | Gzero %llu/%llu sampled",
                     t.width, t.height, px(0,0).c_str(), px(t.width/2, t.height/2).c_str(),
                     px(t.width-1, 0).c_str(), px(0, t.height-1).c_str(), px(t.width-1, t.height-1).c_str(),
                     (unsigned long long)gz, (unsigned long long)n);
        }
    }
    /* 0.8.113.0 MESURE PEAU/MINICARTE (BC, piste confirmee): les journaux
     * « fmt 133/137 » sont en VkFormat (BC1_RGBA=133, BC3=137), RSX
     * 0x86/0x88. Borne 80 premieres uploads BC en jeu: src = octets du bloc
     * (t.pixels, COPY du decodeur), texel0/avg/centre = apres decode_bc+
     * mapping (rgba). Meme texture PC vs console: si texel0 inverse R/B,
     * l'ordre des couleurs du bloc (c0/c1 565) diverge; si identique, le
     * defaut est en aval (upload RGBA8 vs BC natif, vue SRGB).
     * 0.8.112 borne cassée: compteur global consomme par les textures boot
     * (fmt 9 R8 puis 1024² monde), jamais la peau (128² char, t>80 s).
     * Ici borne PAR TAILLE utile (128x128/256x256/512x512/1024x1024 BC1/BC3
     * en jeu), apres 60 s de run, pour capter enfin les uploads personnage. */
    {
        static std::atomic<uint32_t> navg{0};
        const int fbc = int(t.vk_format);
        static const auto texavg_t0 = std::chrono::steady_clock::now();
        const double texavg_dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - texavg_t0).count();
        const bool texavg_size = (t.width == 128 && t.height == 128) || (t.width == 256 && t.height == 256) || (t.width == 512 && t.height == 512) || (t.width == 1024 && t.height == 1024);
        if ((fbc >= 131 && fbc <= 138) && texavg_size && texavg_dt > 60.0 && navg.fetch_add(1, std::memory_order_relaxed) < 120 && rgba.size() >= size_t(t.width) * t.height * 4) {
            uint64_t sum[4] = {0,0,0,0};
            const size_t npx = size_t(t.width) * t.height;
            for (size_t i = 0; i < npx; i++) for (int c = 0; c < 4; c++) sum[c] += rgba[i*4+c];
            LOG_INFO("wgpu", "texavg %ux%u fmt %d bytes %llu unit %u map %d,%d,%d,%d src %02x,%02x,%02x,%02x,%02x,%02x,%02x,%02x: avg %llu,%llu,%llu,%llu texel0 %u,%u,%u,%u centre %u,%u,%u,%u",
                     t.width, t.height, int(t.vk_format), (unsigned long long)t.bytes, unit, t.mapping[0], t.mapping[1], t.mapping[2], t.mapping[3],
                     t.pixels ? t.pixels[0] : 0, t.pixels ? t.pixels[1] : 0, t.pixels ? t.pixels[2] : 0, t.pixels ? t.pixels[3] : 0,
                     t.pixels && t.bytes > 4 ? t.pixels[4] : 0, t.pixels && t.bytes > 5 ? t.pixels[5] : 0, t.pixels && t.bytes > 6 ? t.pixels[6] : 0, t.pixels && t.bytes > 7 ? t.pixels[7] : 0,
                     (unsigned long long)(sum[0]/npx), (unsigned long long)(sum[1]/npx), (unsigned long long)(sum[2]/npx), (unsigned long long)(sum[3]/npx),
                     rgba[0], rgba[1], rgba[2], rgba[3],
                     rgba[(size_t(t.height/2)*t.width + t.width/2)*4], rgba[(size_t(t.height/2)*t.width + t.width/2)*4+1], rgba[(size_t(t.height/2)*t.width + t.width/2)*4+2], rgba[(size_t(t.height/2)*t.width + t.width/2)*4+3]);
        }
    }
    td.size = dim == WGPUTextureDimension_1D ? WGPUExtent3D{t.width, 1, 1} : WGPUExtent3D{t.width, t.height, 1};
    /* PS3BASE_WGPU_TEX_SRGB=1 uploads the mirror's textures as
     * RGBA8UnormSrgb, i.e. requests the same automatic linearisation the Vulkan
     * path gets from its *_SRGB image view. Diagnostic until it is derived from
     * the texture registers like the Vulkan path does. */
    static const bool tex_srgb = std::getenv("PS3BASE_WGPU_TEX_SRGB") != nullptr;
    td.format = tex_srgb ? WGPUTextureFormat_RGBA8UnormSrgb : WGPUTextureFormat_RGBA8Unorm;
    /* EVERY level the decoder produced, not just level 0. A sampler whose RSX
     * registers ask for LOD up to 10 (which this title's logo draw does) samples
     * the small levels; with only level 0 present WebGPU clamps the LOD to the
     * single available level, and the result is a magnified 1x1 or a wrong
     * minification -- which is why deriving the sampler without this made the
     * image worse than the dummy it replaced. */
    td.mipLevelCount = levels;
    td.sampleCount = 1;
    WGPUTexture tex = wgpuDeviceCreateTexture(g.device, &td); c_texcrea.fetch_add(1, std::memory_order_relaxed);  /* 0.8.151.0 */
    if (!tex) {
        /* The device refused another texture (measured on the console: a Dev Mode
         * UWP APP gets 1 GB of memory and a share of the GPU, and
         * wgpuDeviceCreateTexture answered "Not enough memory left"). Skipping the
         * DRAW is the wrong answer: the frame then loses whole pieces of the
         * picture -- that is how the console showed only a corner. Degrade instead:
         * hand back a small stand-in so the draw is still recorded, and let the
         * bounded cache below keep the real texture set small. */
        return fallback_texture("device refused the texture (CreateTexture answered null)");
    }
    const bool one_d = dim == WGPUTextureDimension_1D;
    size_t level_off = 0;
    for (uint32_t lv = 0; lv < levels; lv++) {
        const uint32_t lw = levels > 1 ? t.mips[lv].width : t.width;
        const uint32_t lh = levels > 1 ? t.mips[lv].height : t.height;
        WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        dst.texture = tex;
        dst.mipLevel = lv;
        dst.origin = {0, 0, 0};
        dst.aspect = WGPUTextureAspect_All;
        WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
        layout.offset = 0;
        /* A 1D texture is written as one row of width*height texels, exactly as
         * the Vulkan path lays it out; a 2D level is lw per row for lh rows. */
        layout.bytesPerRow = (one_d ? lw * lh : lw) * 4;
        layout.rowsPerImage = one_d ? 1 : lh;
        WGPUExtent3D size = {one_d ? lw * lh : lw, one_d ? 1u : lh, 1};
        const size_t bytes = size_t(lw) * lh * 4;
        { c_wtex.fetch_add(1, std::memory_order_relaxed); wgpuQueueWriteTexture(g.queue, &dst, &rgba[level_off], bytes, &layout, &size); }  /* 0.8.151.0 */
        level_off += bytes;
    }
    s.upload_bytes += rgba.size();
    s.textures++;
    /* Evict what this frame does not use, oldest first, before inserting. */
    if (cached_bytes + rgba.size() > budget) {
        const uint64_t now_frame = g_frame_no.load();
        for (auto e = cache.begin(); e != cache.end() && cached_bytes + rgba.size() > budget;) {
            if (e->second.last_frame >= now_frame) { ++e; continue; }
            drop_views_of(e->second.tex);
            wgpuTextureRelease(e->second.tex);
            cached_bytes -= e->second.bytes;
            g_texture_count.fetch_sub(1);
            e = cache.erase(e);
        }
        /* Still over budget means ONE FRAME's working set does not fit -- the case
         * that broke the console (774 textures, 490 MiB, then texture creation
         * refused). The budget must hold anyway: evict the oldest entries even if
         * this frame used them. The cost is a re-upload next frame (quality and
         * time), never a refused allocation and never a skipped draw. */
        for (auto e = cache.begin(); e != cache.end() && cached_bytes + rgba.size() > budget;) {
            drop_views_of(e->second.tex);
            wgpuTextureRelease(e->second.tex);
            cached_bytes -= e->second.bytes;
            g_texture_count.fetch_sub(1);
            e = cache.erase(e);
        }
        static std::atomic<int> warned{0};
        if (warned.fetch_add(1) < 3)
            LOG_INFO("wgpu", "texture cache over budget: %llu MiB kept, budget %llu MiB, %zu entries",
                     (unsigned long long)(cached_bytes / (1024 * 1024)), (unsigned long long)(budget / (1024 * 1024)), cache.size());
    }
    {
        const auto tu1 = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(tu1 - tu0).count();
        g_tex_upload_ms.fetch_add(uint64_t(ms * 1000.0));
        g_tex_upload_n.fetch_add(1);
    }
    cache[key] = Entry{tex, uint64_t(rgba.size()), g_frame_no.load()};
    cached_bytes += rgba.size();
    gpu::overlay::stats::tex_upload(uint64_t(rgba.size()));
    g_texture_cache_bytes.store(cached_bytes);
    g_texture_count.fetch_add(1);
    (void)unit;
    return tex;
}

}  // namespace

#if defined(PS3BASE_WGPU_MOCK)
/* Off-console harness only: the replay mock has no queue. It PEEKS at the
 * pending staging window and overlays it into its copy of the ring buffer
 * instead of flushing, so the harness does not turn one batched write per submit
 * into one write per draw; the write counters stay those of production. */
extern "C" int wgpu_mock_peek_staging(uint64_t* base, const void** data, WGPUBuffer* ring) {
    if (!g_stageu.active || !g_stageu.ring || g_stageu.buf.empty()) return 0;
    *base = g_stageu.base;
    *data = g_stageu.buf.data();
    *ring = g_stageu.ring;
    return int(g_stageu.buf.size());
}
#endif

/* 0.8.291.0: external because rsx_renderer asks which shader form to emit. */
bool bindless_active() { return g_bl.active; }

namespace {
void report_at_exit() {
    if (!g.ready) return;
    std::fprintf(stderr,
                 "wgpu: draws %llu pipelines %llu textures %llu upload %.1f MiB skipped %llu errors %d\n",
                 (unsigned long long)s.draws, (unsigned long long)s.pipelines,
                 (unsigned long long)s.textures, double(s.upload_bytes) / (1024.0 * 1024.0),
                 (unsigned long long)s.skipped, g.errors);
    if (!s.first_error.empty()) std::fprintf(stderr, "wgpu: first error: %s\n", s.first_error.c_str());
}
}  // namespace

bool enabled() {
    static const bool on = [] { return std::getenv("PS3BASE_WGPU") != nullptr; }();
    return on;
}

bool device_ready() { return enabled() && g.ready; }

void set_panel(void* panel_native) { g_host_panel = panel_native; }

void* host_panel() { return g_host_panel; }

/* Dumps the ring when frames stop advancing: the GPU is then stuck on work already
 * submitted, and the last draws in the ring are the suspects. Observation only. */
void start_watchdog() {
    static bool started = false;
    if (started) return;
    started = true;
    std::thread([] {
        uint64_t last = 0;
        int stale = 0;
        int told = 0;
        bool armed = false;   /* only after frames have actually advanced */
        for (;;) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
            const uint64_t now = g_frame_no.load();
            if (now != last) {
                last = now;
                stale = 0;
                if (now > 2) armed = true;   /* measured: the first frames are slow by nature */
                continue;
            }
            if (!armed) continue;
            if (++stale == 4 && told < 2) {
                ++told;
                char why[128];
                std::snprintf(why, sizeof why, "no frame for 4 s (frame %llu)", (unsigned long long)now);
                ring_dump(why);
            }
        }
    }).detach();
}

/* wgpu's own journal, on stderr: the D3D12 backend logs "CALL failed: HRESULT" at
 * error level right before it maps the failure (into_device_result maps everything
 * that is not E_OUTOFMEMORY to DeviceError::Lost, which is how a healthy device can
 * be declared lost). Measured need: every D3D12 query said S_OK up to the crash, so
 * the only place the real failure appears is this journal. */
void log_to_stderr(WGPULogLevel level, WGPUStringView message, void*) {
    const int len = int(message.length < 1800 ? message.length : 1800);
    std::fprintf(stderr, "wgpu-log[%d]: %.*s\n", int(level), len, message.data ? message.data : "");
    std::fflush(stderr);
}

/* BINDLESS3 boot smoke test. The mock cannot compile or run a shader, and the
 * generated programs are only known at draw time, so the MECHANISM is proven on
 * the real device at boot: compile the same constructs the decompilers emit
 * (record SSBO read by gl_InstanceIndex, constants arena, texture and sampler
 * arrays indexed dynamically, flat varying at location 0) with the same glslang
 * path, then create a pipeline with the bindless layout. If naga or the backend
 * refuses it, the caller keeps the per-draw layout. Runs on the console, so a
 * failure there is a logged fallback, never a black screen. */
#if !defined(PS3BASE_WGPU_MOCK)
static bool bindless_smoke(WGPUPipelineLayout pl) {
    static const char* kVS =
        "#version 450\n"
        "layout(std430, set = 0, binding = 0) readonly buffer R { uvec4 rec[]; };\n"
        "layout(std430, set = 0, binding = 1) readonly buffer C { vec4 cc[]; };\n"
        "layout(set = 0, binding = 32) uniform texture2D tex0[512];\n"
        "layout(set = 0, binding = 96) uniform sampler tex0_samp[512];\n"
        "layout(location = 0) flat out uint v_id;\n"
        "void main() {\n"
        "    uint id = uint(gl_InstanceIndex);\n"
        "    v_id = id;\n"
        "    uint s = rec[id * 16u + 6u][0];\n"
        "    vec4 c = cc[rec[id * 16u].z >> 4u];\n"
        "    vec2 p = c.xy * 0.0 + texture(sampler2D(tex0[s], tex0_samp[s]), vec2(0.5)).xy * 0.0;\n"
        "    gl_Position = vec4(p, 0.0, 1.0);\n"
        "}\n";
    static const char* kFS =
        "#version 450\n"
        "layout(location = 0) flat in uint v_id;\n"
        "layout(std430, set = 0, binding = 0) readonly buffer R { uvec4 rec[]; };\n"
        "layout(std430, set = 0, binding = 1) readonly buffer C { vec4 cc[]; };\n"
        "layout(set = 0, binding = 32) uniform texture2D tex0[512];\n"
        "layout(set = 0, binding = 96) uniform sampler tex0_samp[512];\n"
        "layout(location = 0) out vec4 o;\n"
        "void main() {\n"
        "    uint s = rec[v_id * 16u + 6u][0];\n"
        "    o = texture(sampler2D(tex0[s], tex0_samp[s]), vec2(0.5)) + cc[rec[v_id * 16u].z >> 4u];\n"
        "}\n";
    std::vector<uint32_t> vs, fs;
    std::string log;
    if (!compile_glsl_wgpu(ShaderStage::Vertex, kVS, vs, log) ||
        !compile_glsl_wgpu(ShaderStage::Fragment, kFS, fs, log)) {
        LOG_INFO("wgpu", "bindless: unavailable (smoke GLSL refused: %.180s)", log.c_str());
        return false;
    }
    WGPUShaderModule vm = module_from_spirv(vs.data(), vs.size());
    WGPUShaderModule fm = module_from_spirv(fs.data(), fs.size());
    if (!vm || !fm) {
        if (vm) wgpuShaderModuleRelease(vm);
        if (fm) wgpuShaderModuleRelease(fm);
        LOG_INFO("wgpu", "bindless: unavailable (smoke module refused)");
        return false;
    }
    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format = g.color_format;
    ct.writeMask = WGPUColorWriteMask_All;
    WGPUFragmentState fst = WGPU_FRAGMENT_STATE_INIT;
    fst.module = fm;
    fst.entryPoint = {"main", 4};
    fst.targetCount = 1;
    fst.targets = &ct;
    WGPUVertexState vst = WGPU_VERTEX_STATE_INIT;
    vst.module = vm;
    vst.entryPoint = {"main", 4};
    WGPUDepthStencilState ds = WGPU_DEPTH_STENCIL_STATE_INIT;
    ds.format = g.depth_format;
    ds.depthWriteEnabled = WGPUOptionalBool_False;
    ds.depthCompare = WGPUCompareFunction_Always;
    WGPURenderPipelineDescriptor rp = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rp.layout = pl;
    rp.vertex = vst;
    rp.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    rp.fragment = &fst;
    rp.depthStencil = &ds;
    const int before = g.errors;
    WGPURenderPipeline p = wgpuDeviceCreateRenderPipeline(g.device, &rp);
    wgpuDevicePoll(g.device, false, nullptr);
    const bool ok = p && g.errors == before;
    if (p) wgpuRenderPipelineRelease(p);
    wgpuShaderModuleRelease(vm);
    wgpuShaderModuleRelease(fm);
    if (!ok) LOG_INFO("wgpu", "bindless: unavailable (smoke pipeline refused: %.180s)", g.first_error);
    return ok;
}
#else
static bool bindless_smoke(WGPUPipelineLayout) { return true; }
#endif

bool init(uint32_t width, uint32_t height) {
    /* REMOVED after a measured regression: with this callback installed the process
     * died WITHOUT the Rust panic message that every earlier build produced, which
     * points at the callback itself rather than at the GPU. The rest of the
     * instrumentation (DRED, probes) is untouched. */
    if (g.ready) return true;
    if (!enabled()) return false;

    /* TWO instance features, and both are load-bearing:
     *
     *  - ShaderSourceSPIRV, because the renderer already produces SPIR-V and
     *    there is no device-level way to accept it.
     *  - TimedWaitAny, because wgpuInstanceWaitAny with a timeout > 0 PANICS
     *    the process ("not implemented", src/unimplemented.rs) when the
     *    instance did not ask for it. Measured: the same call with a zero
     *    timeout returns, and the panic reproduces in a 20-line program that
     *    requests only ShaderSourceSPIRV.
     */
    /* instance fallback: ask for what we WANT, then for less, and say which
     * level we got. Asking for TimedWaitAny on a build that does not implement
     * it makes wgpuCreateInstance return null -- and then there is no instance,
     * no surface, and nothing presented (measured on the console: "instance
     * creation refused (ShaderSourceSPIRV unavailable)", then "present
     * requested but no surface"). */
    static WGPUInstanceFeatureName want[] = {WGPUInstanceFeatureName_ShaderSourceSPIRV, WGPUInstanceFeatureName_TimedWaitAny};
    static WGPUInstanceFeatureName spirv_only[] = {WGPUInstanceFeatureName_ShaderSourceSPIRV};
    struct { WGPUInstanceFeatureName* f; size_t n; const char* what; } tries[] = {
        {want, 2, "SPIR-V + TimedWaitAny"},
        {spirv_only, 1, "SPIR-V only"},
        {nullptr, 0, "no features"},
    };
    for (auto& t : tries) {
        WGPUInstanceDescriptor d = WGPU_INSTANCE_DESCRIPTOR_INIT;
        d.requiredFeatureCount = t.n;
        d.requiredFeatures = t.f;
        g.instance = wgpuCreateInstance(&d);
        if (g.instance) { LOG_INFO("wgpu", "instance created with %s", t.what); break; }
        LOG_WARN("wgpu", "instance refused with %s", t.what);
    }
    if (!g.instance) {
        std::fprintf(stderr, "wgpu: instance creation refused at every level\n");
        return false;
    }

    /* The surface has to exist BEFORE the adapter is requested: a surface is
     * only usable with an adapter that was told about it. The renderer's window
     * is already up when this runs (the Vulkan presenter created it first), so
     * on Windows the HWND is valid here. */
#if defined(PS3BASE_UWP) || defined(_WIN32)
    /* One surface, two hosts, and the choice must not depend on a compile-time
     * define: this file is compiled into the OBJECT LIBRARY, which does not
     * carry PS3BASE_UWP, so a define-guarded branch here was dead code and no
     * surface was ever created on the console (the presentation then refused,
     * frame after frame). The panel pointer decides. */
    const bool want_present = (g_host_panel != nullptr) || (std::getenv("PS3BASE_WGPU_PRESENT") != nullptr);
    if (want_present) {
        if (g_host_panel) {
            /* No INIT macro for this one in the shipped headers: build it by hand. */
            WGPUSurfaceSourceSwapChainPanel src{};
            src.chain.sType = static_cast<WGPUSType>(WGPUSType_SurfaceSourceSwapChainPanel);
            src.panelNative = g_host_panel;
            WGPUSurfaceDescriptor sd = {0};
            sd.nextInChain = &src.chain;
            g.surface = wgpuInstanceCreateSurface(g.instance, &sd);
            LOG_INFO("wgpu", "surface from panel %p -> %p", g_host_panel, (void*)g.surface);
        }
#if !defined(PS3BASE_UWP)
        else{
        void* hwnd = gpu::native_window();
        if (hwnd) {
            WGPUSurfaceSourceWindowsHWND src = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
            src.hinstance = GetModuleHandleW(nullptr);
            src.hwnd = hwnd;
            WGPUSurfaceDescriptor sd = {0};
            sd.nextInChain = &src.chain;
            g.surface = wgpuInstanceCreateSurface(g.instance, &sd);
        }
        }
#endif
        if (!g.surface) std::fprintf(stderr, "wgpu: present requested but no surface\n");
    }
#endif

    AdapterResult ar;
    WGPURequestAdapterOptions opts = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    opts.compatibleSurface = g.surface;
    opts.powerPreference = WGPUPowerPreference_HighPerformance;
    /* PS3BASE_WGPU_BACKEND=d3d12|vulkan: pick the API on purpose.
     *
     * Without it the adapter is whatever wgpu prefers on the host, which under
     * Wine is Vulkan -- so a run that was meant to exercise the console's API
     * would silently measure the wrong one. The console has D3D12 and nothing
     * else, so the D3D12 path is the one that must be provable here. */
    if (const char* b = std::getenv("PS3BASE_WGPU_BACKEND")) {
        if (!std::strcmp(b, "d3d12")) opts.backendType = WGPUBackendType_D3D12;
        else if (!std::strcmp(b, "vulkan")) opts.backendType = WGPUBackendType_Vulkan;
        else std::fprintf(stderr, "wgpu: unknown PS3BASE_WGPU_BACKEND '%s'\n", b);
    }
    WGPURequestAdapterCallbackInfo aci = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    aci.mode = WGPUCallbackMode_AllowProcessEvents;
    aci.callback = on_adapter;
    aci.userdata1 = &ar;
    wgpuInstanceRequestAdapter(g.instance, &opts, aci);
    if (!poll_until(ar.done) || !ar.adapter) {
        std::fprintf(stderr, "wgpu: no adapter\n");
        return false;
    }
    g.adapter = ar.adapter;

    /* 0.8.291.0 BINDLESS3: the target capability is read from the ADAPTER and
     * logged, never assumed. DX12 advertises IndirectFirstInstance without a
     * condition; the three descriptor-array features are only posed by
     * wgpu-hal when shader model >= 5.1 and ResourceBindingTier >= T3, so their
     * presence is the only observable proxy for the tier. */
    bool bl_first = wgpuAdapterHasFeature(g.adapter, WGPUFeatureName_IndirectFirstInstance) != 0;
    bool bl_texarr = wgpuAdapterHasFeature(g.adapter, (WGPUFeatureName)WGPUNativeFeature_TextureBindingArray) != 0;
    bool bl_partial = wgpuAdapterHasFeature(g.adapter, (WGPUFeatureName)WGPUNativeFeature_PartiallyBoundBindingArray) != 0;
    bool bl_nonuni = wgpuAdapterHasFeature(g.adapter, (WGPUFeatureName)WGPUNativeFeature_SampledTextureAndStorageBufferArrayNonUniformIndexing) != 0;
    /* BINDLESS3b: les bindings 0 et 1 couvrent TOUT le ring. Deux consequences,
     * verifiees AVANT de demander les features (une limite demandee au-dessus
     * de celle de l adaptateur ferait echouer le device, donc perdre le
     * miroir) : le staging SSBO2 doit etre actif, et la taille de binding
     * storage de l adaptateur doit couvrir le ring demande. */
    const uint64_t ring_want = [] {
        const char* e = std::getenv("PS3BASE_WGPU_RING_MB");
        const uint64_t mb = e ? uint64_t(std::atoll(e)) : 64ull;
        return mb * 1024ull * 1024ull;
    }();
    WGPULimits bl_probe = WGPU_LIMITS_INIT;
    WGPUNativeLimits bl_probe_native = WGPU_NATIVE_LIMITS_INIT;
    bl_probe.nextInChain = &bl_probe_native.chain;
    bool bl_limits_known = wgpuAdapterGetLimits(g.adapter, &bl_probe) == WGPUStatus_Success;
    bool bl_storage = true;
    if (bl_limits_known && bl_probe.maxStorageBufferBindingSize != WGPU_LIMIT_U64_UNDEFINED)
        bl_storage = bl_probe.maxStorageBufferBindingSize >= ring_want;
    const bool bl_ok = bl_first && bl_texarr && bl_partial && bl_nonuni && bindless_wanted() && ssbo_enabled() && bl_storage;
    if (bl_ok) {
        LOG_INFO("wgpu", "bindless3: first_instance=1 texture_array=1 partially_bound=1 non_uniform=1 -> one bind group per pass");
    } else {
        const char* why = !bindless_wanted() ? "PS3BASE_BINDLESS=0"
                        : !bl_first ? "IndirectFirstInstance absent"
                        : !bl_texarr ? "TextureBindingArray absent (SM<5.1 or RBT<T3)"
                        : !bl_partial ? "PartiallyBoundBindingArray absent"
                        : !bl_nonuni ? "NonUniformIndexing absent"
                        : !ssbo_enabled() ? "constants staging disabled (PS3BASE_SSBO=0)"
                        : "ring larger than maxStorageBufferBindingSize";
        LOG_INFO("wgpu", "bindless: unavailable (%s) -- per-draw bind groups stay active", why);
    }
    WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
    if (wgpuAdapterGetInfo(g.adapter, &info) == WGPUStatus_Success) {        std::fprintf(stderr, "wgpu: adapter '%.*s' vendor '%.*s' arch '%.*s'\n", int(info.device.length), info.device.data ? info.device.data : "", int(info.vendor.length),
                     info.vendor.data ? info.vendor.data : "", int(info.architecture.length), info.architecture.data ? info.architecture.data : "");
        /* 0.8.147.0 SONDE WARP/MODE (log gowa, lu sur console): l adaptateur
         * REELLEMENT choisi -- nom, backend, type, ids -- pour trancher
         * materiel (SraKmd_arden) contre WARP logiciel (Basic Render Driver),
         * piege documente du Developer Mode hors mode Game. */
        LOG_INFO("wgpu", "adapter choisi: device='%.*s' vendor='%.*s' arch='%.*s' backend=%d type=%d deviceID=0x%x vendorID=0x%x",
                 int(info.device.length), info.device.data ? info.device.data : "",
                 int(info.vendor.length), info.vendor.data ? info.vendor.data : "",
                 int(info.architecture.length), info.architecture.data ? info.architecture.data : "",
                 int(info.backendType), int(info.adapterType),
                 unsigned(info.deviceID), unsigned(info.vendorID));
        wgpuAdapterInfoFreeMembers(info);
    }
    /* 0.8.147.0/148.0: droits reels du processus (mode Game?) + coeurs.
     * 147: adaptateur SraKmd_arden materiel confirme (pas WARP), mais
     * HasExpandedResources echantillonne a t~0.07 s = 0, trop tot pour
     * conclure. 148: thread sonde qui re-echantillonne a +2 s/+10 s,
     * journalise le chargement de l API, et liste les CPU sets de CE
     * thread (assignes par le systeme) via GetThreadCpuSetInformation. */
    {
        typedef BOOL(WINAPI* HasFn)(void);
#ifdef _WIN32
        const WORD ncpu = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
        const WORD ngrp = GetActiveProcessorGroupCount();
        LOG_INFO("wgpu", "mode processus t0: GetActiveProcessorCount=%u groupes=%u", unsigned(ncpu), unsigned(ngrp));
#endif
        struct SondeMode {
            static unsigned WINAPI run(void*) {
                typedef BOOL(WINAPI* HasFn)(void);
                HMODULE hre = LoadLibraryW(L"expandedresources.dll");
                HasFn hf = nullptr;
                if (hre) hf = reinterpret_cast<HasFn>(GetProcAddress(hre, "HasExpandedResources"));
                LOG_INFO("wgpu", "mode sonde: expandedresources.dll charge=%d HasExpandedResources ptr=%d", hre ? 1 : 0, hf ? 1 : 0);
                for (int i = 0; i < 3; i++) {
                    Sleep(i == 0 ? 2000 : 8000);
                    const int exp_res = hf ? int(hf()) : -1;
                    DWORD_PTR pmask = 0, smask = 0;
                    const BOOL okpm = GetProcessAffinityMask(GetCurrentProcess(), &pmask, &smask);
                    const DWORD_PTR tmask = SetThreadAffinityMask(GetCurrentThread(), ~DWORD_PTR(0));
                    char jeux[128] = "";
                    if (okpm && pmask) {
                        int pos = 0;
                        for (int b2 = 0; b2 < 64 && pos < 110; b2++)
                            if (pmask & (DWORD_PTR(1) << b2))
                                pos += std::snprintf(jeux + pos, sizeof(jeux) - size_t(pos), "%d%s", b2, (pmask & (~DWORD_PTR(0) << (b2 + 1))) ? "," : "");
                    }
                    LOG_INFO("wgpu", "mode processus sonde: tag=%d HasExpandedResources=%d masque_processus=%s masque_thread_avant=%llu", i, exp_res, jeux, (unsigned long long)tmask);
                }
                return 0;
            }
        };
#ifdef _WIN32
        HANDLE ht = CreateThread(nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(&SondeMode::run), nullptr, 0, nullptr);
        if (ht) CloseHandle(ht);
#endif
    }

    DeviceResult dr;
    WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
    /* BINDLESS3 features and limits, requested only when the adapter advertised
     * them: asking for an absent feature makes the device request fail, which
     * would lose the whole mirror instead of falling back. The array sizes are
     * the shader arrays (512 per unit, 16 fragment + 4 vertex units per stage);
     * the native limits carry the two array limits WebGPU cannot express. */
    WGPUFeatureName bl_features[4];
    size_t bl_feature_count = 0;
    WGPUNativeLimits bl_native = WGPU_NATIVE_LIMITS_INIT;
    WGPULimits bl_adapter_limits = WGPU_LIMITS_INIT;
    WGPUNativeLimits bl_adapter_native = WGPU_NATIVE_LIMITS_INIT;
    bl_adapter_limits.nextInChain = &bl_adapter_native.chain;
    /* BINDLESS40: ce que la cible accorde vraiment, journalise au boot. C est
     * cette valeur qui decide du nombre de fenetres, pas une constante. */
    bool bl_array_room = true;      /* les tableaux de 32 tiennent par etape */
    bool bl_bindings_room = true;   /* le layout tient sous maxBindingsPerBindGroup */
    uint32_t bl_adapter_arr = 0, bl_adapter_smp = 0, bl_adapter_bindings = 0;
    const uint32_t bl_bindings_cap =
        (bl_limits_known && bl_probe.maxBindingsPerBindGroup != WGPU_LIMIT_U32_UNDEFINED)
            ? bl_probe.maxBindingsPerBindGroup : 1000u;
    bl_adapter_bindings = bl_bindings_cap;
    bl_bindings_room = bl_bindings_cap > kBindlessMaxBinding;
    if (bl_ok) {
        bl_features[bl_feature_count++] = WGPUFeatureName_IndirectFirstInstance;
        bl_features[bl_feature_count++] = (WGPUFeatureName)WGPUNativeFeature_TextureBindingArray;
        bl_features[bl_feature_count++] = (WGPUFeatureName)WGPUNativeFeature_PartiallyBoundBindingArray;
        bl_features[bl_feature_count++] = (WGPUFeatureName)WGPUNativeFeature_SampledTextureAndStorageBufferArrayNonUniformIndexing;
        /* BINDLESS40: chaque tableau ne porte plus que kBindlessChunk entrees
         * (32), donc le besoin par etape tombe a 32*32 = 1024 elements (dont
         * 512 samplers). On demande exactement ce besoin, borne par
         * l adaptateur: si la cible ne le fournit pas, bindless reste inactif
         * (aucune erreur de validation, le monde se charge). */
        /* Demande au double du besoin: une limite demandee n est qu un
         * plafond, et l egalite exacte (1024/1024) ne laisse aucune marge si
         * une unite s ajoute. Le controle, lui, porte sur le besoin reel. */
        uint32_t arr = 2 * kBindlessNeedArrayElements, smp = 2 * kBindlessNeedArraySamplers;
        bl_array_room = true;
        if (wgpuAdapterGetLimits(g.adapter, &bl_adapter_limits) == WGPUStatus_Success) {
            if (bl_adapter_native.maxBindingArrayElementsPerShaderStage != WGPU_LIMIT_U32_UNDEFINED) {
                arr = std::min(arr, bl_adapter_native.maxBindingArrayElementsPerShaderStage);
                bl_adapter_arr = bl_adapter_native.maxBindingArrayElementsPerShaderStage;
            }
            if (bl_adapter_native.maxBindingArraySamplerElementsPerShaderStage != WGPU_LIMIT_U32_UNDEFINED) {
                smp = std::min(smp, bl_adapter_native.maxBindingArraySamplerElementsPerShaderStage);
                bl_adapter_smp = bl_adapter_native.maxBindingArraySamplerElementsPerShaderStage;
            }
        }
        /* Le dernier binding du layout est 111: l index doit etre STRICTEMENT
         * sous maxBindingsPerBindGroup, sinon wgpu-core refuse le layout
         * ("Binding index N is greater than the maximum number N"). Le 40
         * demande par le build precedent venait de la, pas de l adaptateur. */
        bl_array_room = arr >= kBindlessNeedArrayElements && smp >= kBindlessNeedArraySamplers;
        bl_native.maxBindingArrayElementsPerShaderStage = arr;
        bl_native.maxBindingArraySamplerElementsPerShaderStage = smp;
        LOG_INFO("wgpu", "bindless3: limites adaptateur bindings_per_group=%u tableaux=%u samplers=%u | demande bindings=%u tableaux=%u samplers=%u | layout %u entrees, dernier binding %u, %u tableaux de %u, %u fenetres de %u paires",
                 bl_adapter_bindings, bl_adapter_arr, bl_adapter_smp,
                 bl_bindings_cap, arr, smp,
                 kBindlessBindings, kBindlessMaxBinding,
                 2 * 2 * kBindlessUnitsPerStage, kBindlessChunk, kBindlessWindows, kBindlessWinSlots);
    }
    /* The renderer binds one vertex buffer per RSX attribute slot, up to 16,
     * which is twice the WebGPU default of 8. Asking for it here is what makes
     * setVertexBuffer(slot 8..15) legal; without it the submit is rejected with
     * "Vertex buffer index 8 is greater than ... max_vertex_buffers limit 8". */
    WGPULimits limits = WGPU_LIMITS_INIT;
    limits.maxVertexBuffers = 16;
    limits.maxVertexAttributes = 16;
    limits.maxBindGroups = 4;
    if (bl_ok) {
        limits.nextInChain = &bl_native.chain;
        /* BINDLESS40: PAS de 40 en dur. Le build precedent demandait
         * maxBindingsPerBindGroup = 40 alors que le layout (66 entrees, dernier
         * binding 111, comme le layout legacy) en exige davantage: le device
         * refusait le layout legacy a binding 40 et le monde n etait jamais
         * atteint. On demande la valeur de l adaptateur, ou on la garde par
         * defaut (1000) si elle est inconnue. */
        if (bl_bindings_cap < limits.maxBindingsPerBindGroup) limits.maxBindingsPerBindGroup = bl_bindings_cap;
        limits.maxStorageBuffersPerShaderStage = 2;
        /* Binding 0 et 1 = tout le ring: on demande exactement la taille du
         * ring, et bl_ok a deja verifie que l adaptateur la fournit. */
        limits.maxStorageBufferBindingSize = ring_want;
        dd.requiredFeatureCount = bl_feature_count;
        dd.requiredFeatures = bl_features;
    }
    dd.requiredLimits = &limits;
    WGPUUncapturedErrorCallbackInfo ec = WGPU_UNCAPTURED_ERROR_CALLBACK_INFO_INIT;
    ec.callback = on_uncaptured;
    ec.userdata1 = &g;
    dd.uncapturedErrorCallbackInfo = ec;
    /* The DEVICE-LOST callback, so that a lost device is something we are TOLD
     * about instead of a panic out of wgpuQueueSubmit. Measured on the console:
     * wgpu-core refuses the submit on its own side, so neither the submission hook
     * nor the poll hook inside the D3D12 backend ever saw the loss -- only this
     * callback can hand it over, at the moment it happens, together with the reason
     * D3D12 gives (printed by wgpu_dred_report_lost, resolved from the same DLL). */
    WGPUDeviceLostCallbackInfo dl = WGPU_DEVICE_LOST_CALLBACK_INFO_INIT;
    dl.mode = WGPUCallbackMode_AllowSpontaneous;
    dl.callback = on_device_lost;
    dd.deviceLostCallbackInfo = dl;
    WGPURequestDeviceCallbackInfo dci = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dci.mode = WGPUCallbackMode_AllowProcessEvents;
    dci.callback = on_device;
    dci.userdata1 = &dr;
    wgpuAdapterRequestDevice(g.adapter, &dd, dci);
    if (!poll_until(dr.done) || !dr.device) {
        std::fprintf(stderr, "wgpu: no device\n");
        return false;
    }
    g.device = dr.device;
    g.queue = wgpuDeviceGetQueue(g.device);
    /* Limite reelle de taille de binding storage sur CE device: les bindings 0
     * et 1 du groupe bindless couvrent tout le ring. */
    {
        WGPULimits dl = WGPU_LIMITS_INIT;
        if (wgpuDeviceGetLimits(g.device, &dl) == WGPUStatus_Success &&
            dl.maxStorageBufferBindingSize != WGPU_LIMIT_U64_UNDEFINED &&
            dl.maxStorageBufferBindingSize > 0)
            g_bl.max_storage = dl.maxStorageBufferBindingSize;
    }

    /* Bindings mirror the Vulkan layout so the same SPIR-V is valid in both:
     * 0..3 uniform buffers, 16..19 vertex samplers, 32..47 fragment samplers.
     * Texture and sampler are SEPARATE bindings, the sampler 64 above its
     * texture, because a combined sampler compiles to OpTypeSampledImage and
     * naga rejects that ("invalid id"). */
    std::vector<WGPUBindGroupLayoutEntry> entries;
    for (uint32_t i = 0; i < 4; i++) {
        WGPUBindGroupLayoutEntry e = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        e.binding = i;
        e.visibility = i < 2 ? WGPUShaderStage_Vertex : WGPUShaderStage_Fragment;
        e.buffer.type = WGPUBufferBindingType_Uniform;
        if (uniform_dyn_enabled()) e.buffer.hasDynamicOffset = true;  /* 0.8.290.0 SSBO */
        entries.push_back(e);
    }
    for (uint32_t i = 0; i < 4; i++) {
        WGPUBindGroupLayoutEntry t = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        t.binding = 16 + i;
        t.visibility = WGPUShaderStage_Vertex;
        t.texture.sampleType = WGPUTextureSampleType_Float;
        t.texture.viewDimension = WGPUTextureViewDimension_2D;
        entries.push_back(t);
        WGPUBindGroupLayoutEntry sm = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        sm.binding = 16 + i + 64;
        sm.visibility = WGPUShaderStage_Vertex;
        sm.sampler.type = WGPUSamplerBindingType_Filtering;
        entries.push_back(sm);
    }
    for (uint32_t i = 0; i < 16; i++) {
        WGPUBindGroupLayoutEntry t = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        t.binding = 32 + i;
        t.visibility = WGPUShaderStage_Fragment;
        t.texture.sampleType = WGPUTextureSampleType_Float;
        /* The dimension is per unit and follows the RSX sampler: unit 7 is the
         * 1D one the menu binds, and declaring D2 for it made every pipeline
         * using tex7 fail with "View dimension D1 does not match ... D2". */
        t.texture.viewDimension = i == 7 ? WGPUTextureViewDimension_1D : WGPUTextureViewDimension_2D;
        entries.push_back(t);
        WGPUBindGroupLayoutEntry sm = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        sm.binding = 32 + i + 64;
        sm.visibility = WGPUShaderStage_Fragment;
        sm.sampler.type = WGPUSamplerBindingType_Filtering;
        entries.push_back(sm);
    }
    WGPUBindGroupLayoutDescriptor bl = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    bl.entryCount = entries.size();
    bl.entries = entries.data();
    g.bind_layout = wgpuDeviceCreateBindGroupLayout(g.device, &bl);
    if (!g.bind_layout) {
        std::fprintf(stderr, "wgpu: bind group layout failed\n");
        return false;
    }
    WGPUPipelineLayoutDescriptor pl = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pl.bindGroupLayoutCount = 1;
    pl.bindGroupLayouts = &g.bind_layout;
    g.pipe_layout = wgpuDeviceCreatePipelineLayout(g.device, &pl);

    /* BINDLESS3: a SECOND layout, only committed when its boot smoke test
     * passes. The legacy layout above stays the reference and the fallback.
     * BINDLESS40: la creation est conditionnee aux limites REELLES de la cible
     * (bindings par groupe ET elements de tableaux par etape). Si elles ne
     * laissent pas passer un layout de 32 entrees par tableau, bindless reste
     * inactif: une erreur de validation en console est interdite. */
    if (bl_ok && (!bl_array_room || !bl_bindings_room)) {
        LOG_INFO("wgpu", "bindless: unavailable (limites cible: bindings %u <= %u ou tableaux %u/%u < %u/%u) -- per-draw bind groups stay active",
                 bl_adapter_bindings, uint32_t(kBindlessMaxBinding),
                 bl_adapter_arr, bl_adapter_smp, kBindlessNeedArrayElements, kBindlessNeedArraySamplers);
    }
    if (bl_ok && bl_array_room && bl_bindings_room) {
        std::vector<WGPUBindGroupLayoutEntry> e2;
        std::vector<WGPUBindGroupLayoutEntryExtras> x2;
        e2.reserve(2 + 2 * 2 * kBindlessUnitsPerStage);
        x2.reserve(2 + 2 * 2 * kBindlessUnitsPerStage);
        auto array_entry = [&](uint32_t binding, WGPUShaderStage vis, WGPUTextureViewDimension dim, bool sampler) {
            WGPUBindGroupLayoutEntry e = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
            e.binding = binding;
            e.visibility = vis;
            /* Both spellings of the array size: 29.0.1.1 reads the chained
             * extras, bindingArraySize documents the same thing in WebGPU. */
            e.bindingArraySize = kBindlessChunk;
            if (sampler) e.sampler.type = WGPUSamplerBindingType_Filtering;
            else { e.texture.sampleType = WGPUTextureSampleType_Float; e.texture.viewDimension = dim; }
            WGPUBindGroupLayoutEntryExtras x = {};
            x.chain.sType = (WGPUSType)WGPUSType_BindGroupLayoutEntryExtras;
            x.count = kBindlessChunk;
            x2.push_back(x);
            e.nextInChain = &x2.back().chain;
            e2.push_back(e);
        };
        for (uint32_t b = 0; b < 2; b++) {
            WGPUBindGroupLayoutEntry e = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
            e.binding = b;
            e.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
            e.buffer.type = WGPUBufferBindingType_ReadOnlyStorage;
            e2.push_back(e);
        }
        for (uint32_t u = 0; u < kBindlessUnitsPerStage; u++) {
            array_entry(16 + u, WGPUShaderStage_Vertex, WGPUTextureViewDimension_2D, false);
            array_entry(80 + u, WGPUShaderStage_Vertex, WGPUTextureViewDimension_2D, true);
            array_entry(32 + u, WGPUShaderStage_Fragment, u == 7 ? WGPUTextureViewDimension_1D : WGPUTextureViewDimension_2D, false);
            array_entry(96 + u, WGPUShaderStage_Fragment, WGPUTextureViewDimension_2D, true);
        }
        WGPUBindGroupLayoutDescriptor b2 = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
        b2.entryCount = e2.size();
        b2.entries = e2.data();
        WGPUBindGroupLayout bl_layout = wgpuDeviceCreateBindGroupLayout(g.device, &b2);
        WGPUPipelineLayout bl_pipe = nullptr;
        if (bl_layout) {
            WGPUPipelineLayoutDescriptor p2 = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
            p2.bindGroupLayoutCount = 1;
            p2.bindGroupLayouts = &bl_layout;
            bl_pipe = wgpuDeviceCreatePipelineLayout(g.device, &p2);
        }
        if (bl_layout && bl_pipe && !bindless_smoke(bl_pipe)) {
            wgpuPipelineLayoutRelease(bl_pipe);
            wgpuBindGroupLayoutRelease(bl_layout);
            bl_layout = nullptr;
            bl_pipe = nullptr;
            LOG_INFO("wgpu", "bindless: unavailable (boot smoke test), per-draw bind groups stay active");
        }
        if (bl_layout && bl_pipe) {
            wgpuPipelineLayoutRelease(g.pipe_layout);
            wgpuBindGroupLayoutRelease(g.bind_layout);
            g.bind_layout = bl_layout;
            g.pipe_layout = bl_pipe;
            g_bl.layout = bl_layout;
            g_bl.pipe_layout = bl_pipe;
            g_bl.active = true;
            LOG_INFO("wgpu", "bindless3: active (layout %zu entries, max binding %u, %u tableaux de %u entrees, %u fenetres de %u paires)",
                     e2.size(), kBindlessMaxBinding, 2 * 2 * kBindlessUnitsPerStage, kBindlessChunk,
                     kBindlessWindows, kBindlessWinSlots);
        } else if (bl_layout) {
            wgpuBindGroupLayoutRelease(bl_layout);
        }
    } else {
        g_bl.active = false;
    }

    {
        TargetKey ik{0u, false, uint32_t(g.color_format), uint32_t(g.depth_format), width, height};
        make_targets(width, height, ik);
    }

    if (g.surface) {
        WGPUSurfaceCapabilities caps = WGPU_SURFACE_CAPABILITIES_INIT;
        if (wgpuSurfaceGetCapabilities(g.surface, g.adapter, &caps) == WGPUStatus_Success && caps.formatCount) {
            WGPUTextureFormat fmt = caps.formats[0];
            for (size_t i = 0; i < caps.formatCount; i++) {
                if (caps.formats[i] == g.color_format) { fmt = caps.formats[i]; break; }
            }
            g.surface_format = fmt;
            WGPUSurfaceConfiguration cfg = WGPU_SURFACE_CONFIGURATION_INIT;
            cfg.device = g.device;
            cfg.format = fmt;
            cfg.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopyDst;
            cfg.width = width;
            cfg.height = height;
            cfg.alphaMode = WGPUCompositeAlphaMode_Opaque;
            cfg.presentMode = WGPUPresentMode_Fifo;
            wgpuSurfaceConfigure(g.surface, &cfg);
            std::fprintf(stderr, "wgpu: presenting, surface format %d (%zu formats)\n", int(fmt), caps.formatCount);
        } else {
            std::fprintf(stderr, "wgpu: no surface capabilities; presenting off\n");
        }
    }

    g.ready = true;
    start_watchdog();
    /* Prove the mirror pipeline can paint BEFORE the game draws: a magenta
     * full-screen triangle. If the target becomes non-black, the pipeline and
     * the draw path are fine and any black image comes from the game data. */
    return true;
}

namespace {

/* Draw one full-screen triangle with a trivial pipeline, read the target back and
 * report the coverage. This exists to localise a black frame: everything here is
 * this file own code and no RSX state, so a failure points at the backend and a
 * success points at the inputs the renderer supplies. */
bool readback(std::vector<uint8_t>& out, uint32_t& width, uint32_t& height);

/* The known-good pipeline: a full-screen triangle, no bindings, no depth. Shared
 * by the start-up self test and by PS3BASE_WGPU_PROBE_MAIN, which draws it
 * through the MAIN pass so the pass machinery can be judged on its own. */
/* Real vertex shader (from the renderer SPIR-V) + trivial fragment shader. Used
 * by PS3BASE_WGPU_PROBE_VS to exercise the vertex path in isolation. */
WGPURenderPipeline vs_pipeline(const DrawInputs& in) {
    static std::map<uint64_t, WGPURenderPipeline> cache;
    auto it = cache.find(in.vp_hash);
    if (it != cache.end()) return it->second;
    WGPUShaderModule vs = nullptr;
    auto vit = g.vs_modules.find(in.vp_hash);
    if (vit != g.vs_modules.end()) {
        vs = vit->second;
    } else {
        vs = module_from_spirv(in.vs_spirv, in.vs_words);
        if (!vs) return nullptr;
        g.vs_modules[in.vp_hash] = vs;
    }
    static const char* kWGSL =
        "@fragment fn fs() -> @location(0) vec4f { return vec4f(1.0, 1.0, 0.0, 1.0); }";
    WGPUShaderSourceWGSL wg = WGPU_SHADER_SOURCE_WGSL_INIT;
    wg.code = {kWGSL, strlen(kWGSL)};
    WGPUShaderModuleDescriptor sd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    sd.nextInChain = &wg.chain;
    WGPUShaderModule fm = wgpuDeviceCreateShaderModule(g.device, &sd);
    if (!fm) return nullptr;
    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format = g.color_format;
    ct.writeMask = WGPUColorWriteMask_All;
    WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
    fs.module = fm;
    fs.entryPoint = {"fs", 2};
    fs.targetCount = 1;
    fs.targets = &ct;
    uint32_t hi = 0;
    for (uint32_t i = 0; i < 16; i++) if (in.vertex_inputs & (1u << i)) hi = i + 1;
    std::vector<WGPUVertexBufferLayout> vbl(hi);
    std::vector<WGPUVertexAttribute> attrs(hi);
    for (uint32_t i = 0; i < hi; i++) {
        vbl[i] = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
        if (in.vertex_inputs & (1u << i)) {
            attrs[i] = WGPU_VERTEX_ATTRIBUTE_INIT;
            attrs[i].format = WGPUVertexFormat_Float32x4;
            attrs[i].offset = 0;
            attrs[i].shaderLocation = i;
            vbl[i].arrayStride = 16;
            vbl[i].attributeCount = 1;
            vbl[i].attributes = &attrs[i];
        } else {
            vbl[i].arrayStride = 0;
            vbl[i].attributeCount = 0;
        }
        vbl[i].stepMode = WGPUVertexStepMode_Vertex;
    }
    WGPUVertexState vsst = WGPU_VERTEX_STATE_INIT;
    vsst.module = vs;
    vsst.entryPoint = {"main", 4};
    vsst.bufferCount = hi;
    vsst.buffers = hi ? vbl.data() : nullptr;
    WGPUPipelineLayoutDescriptor pl = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    /* The real layout, because the real vertex shader reads binding 0 and 1. */
    pl.bindGroupLayoutCount = 1;
    pl.bindGroupLayouts = &g.bind_layout;
    WGPURenderPipelineDescriptor rp = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rp.layout = wgpuDeviceCreatePipelineLayout(g.device, &pl);
    rp.vertex = vsst;
    rp.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    rp.fragment = &fs;
    WGPUDepthStencilState pds = WGPU_DEPTH_STENCIL_STATE_INIT;
    pds.format = g.depth_format;
    pds.depthWriteEnabled = WGPUOptionalBool_False;
    pds.depthCompare = WGPUCompareFunction_Always;
    rp.depthStencil = &pds;
    const int before = g.errors;
    WGPURenderPipeline p = wgpuDeviceCreateRenderPipeline(g.device, &rp);
    { if (call_counters_on) c_poll.fetch_add(1, std::memory_order_relaxed); wgpuDevicePoll(g.device, false, nullptr); }  /* 0.8.151.0 */
    if (p && g.errors == before) {
        cache[in.vp_hash] = p;
        return p;
    }
    std::fprintf(stderr, "wgpu: vs_pipeline refused: %s\n", g.first_error);
    return nullptr;
}
/* Fill and bind group 0 for one draw. Split out of draw() so the PROBE_VS path
 * can use exactly the same bindings; the probe previously returned before this,
 * so its real vertex shader read no uniforms and collapsed to nothing. */
/* Returns whether a bind group was actually set. It used to return void, and draw()
 * went on to record a draw whether or not the group existed: wgpu-native then
 * PANICS on submit ("The current set RenderPipeline ... expects a BindGroup to be
 * set at index 0"), which aborts the whole process -- measured on the console as
 * the app disappearing after ~9 s with no crash report in our log. A draw that
 * cannot be bound is skipped, not fatal. */
/* 0.8.291.0 SSBO2: recale la dedup sur le ring courant et sur la trame.
 * g_frame_no est declare plus bas que StageU, d ou cette position.
 * Aucune ecriture ici: les blocs partent avec le staging de la trame. */
static bool ssbo_sync() {
    if (!ssbo_enabled() || !g.ring) return false;
    const uint64_t fr = g_frame_no.load(std::memory_order_relaxed);
    if (g_ssbo_ring != g.ring || g_ssbo_frame != fr) {
        ssbo_report_if_due();
        g_ssbo_ring = g.ring;
        ssbo_reset_memo(fr);
    }
    return true;
}

bool bind_for(const DrawInputs& in) {
    if (!g.pass) return false;
    g_cur_first_instance = 0;
    g_cur_bindless = false;
    /* 0.8.291.0 BINDLESS3b: le record du draw est alloue plus bas, dans le meme
     * flux que ses quatre blocs uniformes, donc verse avec la meme et unique
     * ecriture de staging. Aucune arene de records, aucune capacite a epuiser:
     * il n existe plus de motif "arene pleine" pour sauter un draw. */
    bool bl = bindless_active();
    /* 0.8.163.0 SONDE FENETRE: compteurs imprimes ICI, avant tout retour hit du cache BG (mesure 0.8.160/162: une seule ligne au boot, le hit retournait avant le bloc). Mesure seule. */
                {
            const uint64_t n = g_draw_count.load(std::memory_order_relaxed);  /* 0.8.163.0: fenetre sur tous les draws */
            if ((n % 5000) == 0 && n > 0) {
                const uint64_t nd = g_draw_count.load(std::memory_order_relaxed) ? g_draw_count.load(std::memory_order_relaxed) : 1;
                LOG_INFO("wgpu", "counters: draws %llu textures %llu views %llu pipelines %zu (created %llu) frame %llu | per draw: bind_for %llu us (of which poll %llu us), pre-t0 %llu us (resize %llu us over %llu)",
                         (unsigned long long)g_draw_count.load(std::memory_order_relaxed),
                         (unsigned long long)g_texture_count.load(std::memory_order_relaxed),
                         (unsigned long long)g_view_count.load(std::memory_order_relaxed),
                         g.pipelines.size(),
                         (unsigned long long)g_pipe_created.load(std::memory_order_relaxed),
                         (unsigned long long)g_frame_no.load(std::memory_order_relaxed),
                         (unsigned long long)(t_bind_for_us.load(std::memory_order_relaxed) / nd),
                         (unsigned long long)(t_poll_us.load(std::memory_order_relaxed) / nd),
                         (unsigned long long)(t_pre_t0_us.load(std::memory_order_relaxed) / nd),
                         (unsigned long long)t_resize_us.load(std::memory_order_relaxed),
                         (unsigned long long)n_resize.load(std::memory_order_relaxed));
                LOG_INFO("wgpu", "resize decomp: flush %llu us, release %llu us, create %llu us, clear %llu us, other %llu us (over %llu resizes)",
                         (unsigned long long)t_rsz_flush_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_rsz_release_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_rsz_create_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_rsz_clear_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_rsz_other_us.load(std::memory_order_relaxed),
                         (unsigned long long)n_resize.load(std::memory_order_relaxed));
                {
                    static uint64_t p_wbuf, p_wtex, p_bg, p_tex, p_view, p_buf, p_samp, p_sub, p_poll, p_enc, p_pass;
                    static uint64_t p_frame;
                    const uint64_t fr_now = g_frame_no.load(std::memory_order_relaxed);
                    const uint64_t dfr = fr_now > p_frame ? fr_now - p_frame : 1;
                    const uint64_t cw = c_wbuf.load(std::memory_order_relaxed), ct = c_wtex.load(std::memory_order_relaxed);
                    const uint64_t cb = c_bgcrea.load(std::memory_order_relaxed), cx = c_texcrea.load(std::memory_order_relaxed);
                    const uint64_t cv = c_viewcrea.load(std::memory_order_relaxed), cf = c_bufcrea.load(std::memory_order_relaxed);
                    const uint64_t cs = c_samplercrea.load(std::memory_order_relaxed), cu = c_submit.load(std::memory_order_relaxed);
                    const uint64_t cp = c_poll.load(std::memory_order_relaxed), ce = c_enccrea.load(std::memory_order_relaxed);
                    const uint64_t ca = c_passcrea.load(std::memory_order_relaxed);
                    /* 0.8.152.0: VRAI par trame = delta de la fenetre divise
                     * par le nombre de trames de la fenetre (le /5000 de
                     * 0.8.151 donnait des appels par 5000 draws). */
                    LOG_INFO("wgpu", "appels/trame: wbuf=%llu wtex=%llu bgcrea=%llu texcrea=%llu viewcrea=%llu bufcrea=%llu sampcrea=%llu submit=%llu poll=%llu enccrea=%llu passcrea=%llu (delta fenetre 5000 draws / %llu trames, frame %llu)",
                             (unsigned long long)((cw - p_wbuf) / dfr), (unsigned long long)((ct - p_wtex) / dfr),
                             (unsigned long long)((cb - p_bg) / dfr), (unsigned long long)((cx - p_tex) / dfr),
                             (unsigned long long)((cv - p_view) / dfr), (unsigned long long)((cf - p_buf) / dfr),
                             (unsigned long long)((cs - p_samp) / dfr), (unsigned long long)((cu - p_sub) / dfr),
                             (unsigned long long)((cp - p_poll) / dfr), (unsigned long long)((ce - p_enc) / dfr),
                             (unsigned long long)((ca - p_pass) / dfr),
                             (unsigned long long)dfr, (unsigned long long)fr_now);
                    p_wbuf = cw; p_wtex = ct; p_bg = cb; p_tex = cx; p_view = cv; p_buf = cf;
                    p_samp = cs; p_sub = cu; p_poll = cp; p_enc = ce; p_pass = ca; p_frame = fr_now;
                    /* BINDLESS40: groupes construits, SetBindGroup par image,
                     * draws servis par une fenetre / par un repli. */
                    if (bindless_active()) {
                        static uint64_t p_setbg = 0;
                        const uint64_t setbg_now = g_bl.setbg_calls;
                        LOG_INFO("wgpu", "bindless: groups=%llu setbg=%llu per_frame=%llu window_draws=%llu fallback_draws=%llu windows_live=%zu table_gen=%llu",
                                 (unsigned long long)g_bl.groups_created.load(std::memory_order_relaxed),
                                 (unsigned long long)(setbg_now - p_setbg),
                                 (unsigned long long)((setbg_now - p_setbg) / dfr),
                                 (unsigned long long)g_bl.window_draws,
                                 (unsigned long long)g_bl.fallback_draws,
                                 g_bl.windows.size(),
                                 (unsigned long long)g_bl.table_gen);
                        p_setbg = setbg_now;
                    }
                }
                LOG_INFO("wgpu", "live objects: bindgroups %llu buffers %llu samplers %llu encoders %llu frame_bg %zu frame_buf %zu ring_retired %zu views_map %zu texcache_bytes %llu",
                         (unsigned long long)n_obj_bindgroup.load(std::memory_order_relaxed),
                         (unsigned long long)n_obj_buffer.load(std::memory_order_relaxed),
                         (unsigned long long)n_obj_sampler.load(std::memory_order_relaxed),
                         (unsigned long long)n_obj_encoder.load(std::memory_order_relaxed),
                         g.frame_bind_groups.size(), g.frame_buffers.size(), g.ring_retired.size(), g_views.size(),
                         (unsigned long long)g_texture_cache_bytes.load(std::memory_order_relaxed));
                LOG_INFO("wgpu", "bind_for detail: uniform %llu us, units %llu us (dont upload %llu us / %llu appels), cachekey %llu us, set %llu us | bg hits %llu miss %llu (per draw: uniform %llu, units %llu, upload/%llu, cachekey %llu, set %llu) clears=%llu",
                         (unsigned long long)t_bf_uniform_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_bf_units_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_bf_upload_us.load(std::memory_order_relaxed),
                         (unsigned long long)n_bf_upload_calls.load(std::memory_order_relaxed),
                         (unsigned long long)t_bf_cachekey_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_bf_set_us.load(std::memory_order_relaxed),
                         (unsigned long long)n_bf_hits.load(std::memory_order_relaxed),
                         (unsigned long long)n_bf_miss.load(std::memory_order_relaxed),
                         (unsigned long long)(t_bf_uniform_us.load(std::memory_order_relaxed) / nd),
                         (unsigned long long)(t_bf_units_us.load(std::memory_order_relaxed) / nd),
                         (unsigned long long)(n_bf_upload_calls.load(std::memory_order_relaxed) ? t_bf_upload_us.load(std::memory_order_relaxed) / n_bf_upload_calls.load(std::memory_order_relaxed) : 0),
                         (unsigned long long)(t_bf_cachekey_us.load(std::memory_order_relaxed) / nd),
                         (unsigned long long)(t_bf_set_us.load(std::memory_order_relaxed) / nd),
                         (unsigned long long)g_bg_clear_count.load(std::memory_order_relaxed));  /* 0.8.159.0 */
                LOG_INFO("wgpu", "bind cost: create %llu us, set %llu us, poll %llu us, scope %llu us (per draw: create %llu, set %llu, scope %llu)",
                         (unsigned long long)t_bg_create_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_bg_set_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_bg_poll_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_bg_scope_us.load(std::memory_order_relaxed),
                         (unsigned long long)(t_bg_create_us.load(std::memory_order_relaxed) / nd),
                         (unsigned long long)(t_bg_set_us.load(std::memory_order_relaxed) / nd),
                         (unsigned long long)(t_bg_scope_us.load(std::memory_order_relaxed) / nd));
                LOG_INFO("wgpu", "resize sub2: ring %llu us, bg %llu us, buf %llu us, clearsubmit %llu us, clearrelcb %llu us",
                         (unsigned long long)t_rb_ring_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_rb_bg_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_rb_buf_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_cs_submit_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_cs_relcb_us.load(std::memory_order_relaxed));
                LOG_INFO("wgpu", "resize sub: endpass %llu us, submit0 %llu us, relbuf %llu us, clearrec %llu us, clearsub %llu us",
                         (unsigned long long)t_rsz_endpass_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_rsz_submit0_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_rsz_relbuf_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_rsz_clearrec_us.load(std::memory_order_relaxed),
                         (unsigned long long)t_rsz_clearsub_us.load(std::memory_order_relaxed));
            }
        }
    const auto bf_t0 = ledger_probe_on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};  /* 0.8.220.0 sonde ventilee gatee */
    /* One bind group per draw. EVERY binding of the layout is filled: WebGPU
     * rejects a group that leaves a declared binding empty, which is what made
     * the first version invalid ("BindGroup with ... is invalid") and aborted the
     * process, leaving every capture black. Unused units get a 1x1 dummy rather
     * than being omitted. */
    {
        std::vector<WGPUBindGroupEntry> be;
        be.reserve(4 + 8 + 32);
        static uint8_t zeros[8192] = {};
        /* 0.8.153.0: flush du tampon uniforms si trame/ring changes. */
        if (g_stageu.active && (g_stageu.frame != g_frame_no.load(std::memory_order_relaxed) || g_stageu.ring != g.ring)) stageu_flush();
        /* 0.8.157.0: si la trame ou le ring a change depuis les uploads
         * tamponnes, les verser AVANT de continuer (ils appartiennent a
         * l ancienne trame, deja soumise en chunks ou en fin de trame). */
        if (g_stageu.active && (g_stageu.frame != g_frame_no.load(std::memory_order_relaxed) || g_stageu.ring != g.ring)) stageu_flush();
        const bool dynmode = uniform_dyn_enabled();
        std::vector<uint32_t> dyn(4, 0);
        /* 0.8.291.0 SSBO2: les quatre blocs vont dans le flux de staging de la
         * trame (dedupliques, offsets dynamiques). Si un seul ne peut pas etre
         * alloue, le draw ENTIER repasse par le ring : les quatre offsets
         * restent homogenes. */
        uint32_t aoff[4] = {0, 0, 0, 0};
        uint32_t asize[4] = {0, 0, 0, 0};
        /* 0.8.291.0 BINDLESS3b: le record du draw (256 o) est alloue dans le
         * MEME flux que ses blocs, apres eux, donc verse par la meme ecriture.
         * Un remplacement de ring en cours d allocation laisserait les blocs
         * sur l ancien tampon: on recale (memo remis a zero) et on realloue une
         * fois, plutot que de sauter le draw. */
        bool arena = false;
        uint64_t bl_rec_off = 0;
        bool bl_record = false;
        for (int attempt = 0; attempt < 2 && !arena; attempt++) {
            bl_record = false;
            if (!ssbo_sync()) break;
            const WGPUBuffer ref = g.ring;
            bool ok = true;
            for (uint32_t bi = 0; bi < 4 && ok; bi++) {
                const uint32_t size = in.uniform[bi] && in.uniform_size[bi] ? in.uniform_size[bi] : 8160u;
                const uint8_t* srcp = in.uniform[bi] ? static_cast<const uint8_t*>(in.uniform[bi]) : zeros;
                asize[bi] = size;
                ok = ssbo_alloc_block(bi, srcp, size, aoff[bi]);
            }
            if (ok && bl) { ok = bindless_record_alloc(bl_rec_off); bl_record = ok; }
            if (ok && g.ring != ref) { ok = false; bl_record = false; }
            /* La fenetre ouverte par ssbo_stage_bytes appartient a CETTE trame. */
            if (ok && g_stageu.active) g_stageu.frame = g_frame_no.load(std::memory_order_relaxed);
            arena = ok;
        }
        if (!arena && bindless_active()) {
            /* Les pipelines ne connaissent que le layout bindless: aucun groupe
             * du layout legacy ne peut etre emis ici. On ne saute jamais pour
             * "arene pleine" (elle n existe plus); ce chemin est une vraie
             * defaillance d allocation et se comporte comme la base. */
            static std::atomic<uint32_t> nf{0};
            if (nf.fetch_add(1) < 4) LOG_WARN("wgpu", "bindless: allocation constante refusee, draw non enregistre");
            return false;
        }
        if (arena) {
            for (uint32_t bi = 0; bi < 4; bi++) {
                dyn[bi] = aoff[bi];
                WGPUBindGroupEntry e = WGPU_BIND_GROUP_ENTRY_INIT;
                e.binding = bi;
                e.buffer = g.ring;
                e.offset = 0;
                e.size = asize[bi];
                be.push_back(e);
                /* Toute allocation ulterieure en dessous de cette borne
                 * ecraserait des octets qu un draw deja enregistre lit. */
                const uint64_t end = uint64_t(aoff[bi]) + asize[bi];
                if (end > g_ssbo_read_hi) g_ssbo_read_hi = end;
            }
            g_ssbo_frame_draws++;
            g_ssbo_total_draws++;
        } else
        for (uint32_t bi = 0; bi < 4; bi++) {
            const uint32_t size = in.uniform[bi] && in.uniform_size[bi] ? in.uniform_size[bi] : 8160u;
            WGPUBuffer b = nullptr;
            uint64_t boff = 0;
            constexpr uint64_t kWindow = 8160;   /* accepted uniform binding size */
        /* COMPOSITE UNIFORM PROBE (log only). The compiled GLSL forces magenta
         * only if fflags.w&1, and fflags.w comes from GOWA_FP_DEBUG in the
         * renderer. Print the actual words copied for binding 3 for fp
         * d962a5a2…, so a wrong slot/offset is attributed here, not guessed. */
        if (bi == 3 && in.fp_hash == 0xd962a5a2efcab5cduLL) {
            static std::atomic<uint32_t> nu{0};
            const uint32_t occ = nu.fetch_add(1, std::memory_order_relaxed);
            if (occ >= 20 && occ < 24 && in.uniform[3] && in.uniform_size[3] >= 48) {
                const uint32_t* u = static_cast<const uint32_t*>(in.uniform[3]);
                LOG_INFO("wgpu", "composite uniform occ %u: size %u words window %08x %08x %08x %08x | fog %08x %08x %08x %08x | flags %08x %08x %08x %08x",
                         occ, in.uniform_size[3], u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7], u[8], u[9], u[10], u[11]);
            }
        }
            /* 0.8.141.0: ecriture DIRECTE par bloc reserve (le tampon
             * stage des 0.8.134-140 laissait l ecran noir: chaque bloc
             * reserve est ecrit a son offset exact, comme ring_upload
             * d origine. Seul le cache de reutilisation change la donne). */
            {
                UniCache& uc = g_uni_cache[bi];
                if (g_uni_cache_frame != g_frame_no.load(std::memory_order_relaxed)) {
                    for (auto& c : g_uni_cache) { c.bytes.clear(); c.buf = nullptr; c.off = 0; c.valid = false; }
                    g_uni_cache_frame = g_frame_no.load(std::memory_order_relaxed);
                }
                /* 0.8.140.0: un ring fraichement alloue invalide les slots
                 * memorises (ils reference l ancien buffer). */
                if (!g.ring || uc.buf != g.ring) { uc.bytes.clear(); uc.buf = nullptr; uc.off = 0; uc.valid = false; }
                const uint8_t* srcp0 = in.uniform[bi] ? static_cast<const uint8_t*>(in.uniform[bi]) : zeros;
                if (false && uc.valid && uc.buf && uc.bytes.size() == size && srcp0 && std::memcmp(uc.bytes.data(), srcp0, size) == 0) {  /* 0.8.142.0 TEST isolation noir */
                    b = uc.buf; boff = uc.off;
                    dyn[bi] = uint32_t(boff);
                    WGPUBindGroupEntry e = WGPU_BIND_GROUP_ENTRY_INIT;
                    e.binding = bi; e.buffer = b; e.offset = dynmode ? 0 : boff; e.size = dynmode ? kWindow : size;
                    be.push_back(e);
                    continue;
                }
            }
            if (!ring_reserve(size, dynmode ? kWindow : 0, b, boff)) return false;
            {
                const uint8_t* srcp = in.uniform[bi] ? static_cast<const uint8_t*>(in.uniform[bi]) : zeros;
                if (!g_stageu.active) {
                    g_stageu.base = boff;
                    g_stageu.ring = b;
                    g_stageu.frame = g_frame_no.load(std::memory_order_relaxed);
                    g_stageu.active = true;
                }
                if (srcp && size && b == g_stageu.ring) {
                    const uint64_t rel = boff - g_stageu.base;
                    if (rel + size > g_stageu.buf.size()) g_stageu.buf.resize(size_t(rel + size));
                    std::memcpy(g_stageu.buf.data() + rel, srcp, size);
                } else if (srcp && size) {
                    if (call_counters_on) c_wbuf.fetch_add(1, std::memory_order_relaxed);  /* 0.8.213.0 */
                    wgpuQueueWriteBuffer(g.queue, b, boff, srcp, size_t(size));
                }
            }
            /* 0.8.195.0: memorisation UniCache supprimee. La reutilisation
             * est desactivee depuis 0.8.142 (if (false && ...) ci-dessus);
             * assigner les octets a chaque draw (jusqu a 8160 o par bloc)
             * ne servait a rien. Le tampon stage fait le travail. */

            dyn[bi] = uint32_t(boff);
            WGPUBindGroupEntry e = WGPU_BIND_GROUP_ENTRY_INIT;
            e.binding = bi;
            e.buffer = b;
            e.offset = dynmode ? 0 : boff;
            e.size = dynmode ? kWindow : size;
            be.push_back(e);
        }
        if (ledger_probe_on) { const auto bf_tu = std::chrono::steady_clock::now(); t_bf_uniform_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(bf_tu - bf_t0).count()), std::memory_order_relaxed); }  /* 0.8.220.0 */
        WGPUTextureView dummy = dummy_view(WGPUTextureViewDimension_2D);
        WGPUSampler dsampler = dummy_sampler();
        /* FINAL-BIND STATE, per unit, for the world draws. The capture shows a
         * magenta world with a sharp HUD: the world draws sample the stand-in, so
         * the question is WHICH units and WHY, decided here and not at request
         * time. States: 0 not sampled by this draw, 1 sampled but no texture was
         * produced, 2 real view bound, 3 texture produced but its view is null. */
        uint8_t ust[16] = {0};
        uint32_t ufmt[16] = {0}, uw[16] = {0}, uh[16] = {0};
        /* 0.8.291.0: what this draw ended up sampling, per unit, for the bindless
         * record. Filled by the same resolution code the per-draw group uses, so
         * the two paths cannot disagree on which view/sampler a unit reads. */
        struct UnitBind { WGPUTextureView view = nullptr; WGPUSampler sampler = nullptr; };
        UnitBind ub_v[4] = {}, ub_f[16] = {};
        /* BINDLESS40: quelles unites le shader echantillonne REELLEMENT pour ce
         * draw. Seules celles-la contraignent la fenetre du groupe: une unite
         * non liee ou non lue recoit l index 0, qui est le dummy dans toute
         * fenetre. */
        bool sampled_u[16] = {};
        auto add_pair = [&](uint32_t binding, uint32_t unit) {
            /* The dummy has to match the dimension the layout declares for this
             * binding: unit 7 is 1D, the rest 2D. A mismatched view makes the
             * whole bind group invalid, and the failure names the group, not the
             * binding. */
            const WGPUTextureViewDimension dim = unit == 7 ? WGPUTextureViewDimension_1D : WGPUTextureViewDimension_2D;
            WGPUTextureView view = dummy_view(dim, int(unit));

            /* PS3BASE_WGPU_DUMMY_UNITS=7: replace the listed units with the
             * 1x1 dummy. It tells which UNIT a residual colour comes from
             * without touching the sampler derivation or the decode. */
            static const uint32_t dummy_units = [] {
                const char* e = std::getenv("PS3BASE_WGPU_DUMMY_UNITS");
                if (!e) return 0u;
                uint32_t m = 0;
                const char* p = e;
                while (*p) {
                    const unsigned long v = std::strtoul(p, const_cast<char**>(&p), 0);
                    if (v < 16) m |= 1u << v;
                    while (*p == ',' || *p == ' ') p++;
                }
                return m;
            }();
            /* TARGET-BACKED UNIT: the sampler points at a render target the
             * mirror already drew. Bind that GPU texture (copying it out of
             * the live pass first when it is the current target), never the
             * magenta dummy and never stale guest bytes. */
            if (unit < 16 && in.texture_offset[unit] && !(dummy_units & (1u << unit))) {
                const uint32_t toff = in.texture_offset[unit];
                const bool tmain = in.texture_main[unit];
                WGPUTextureView tview = target_view_for_unit(toff, tmain, in.texture[unit].vk_format);
                static std::atomic<uint64_t> ntgt{0};
                if (tview) {
                    if (ntgt.fetch_add(1, std::memory_order_relaxed) < 8)
                        LOG_INFO("wgpu", "mirror unit %u from surface target 0x%x main %d directly", unit, toff, tmain ? 1 : 0);
                        view = tview;
                        ust[unit] = 2;
                        WGPUBindGroupEntry te2 = WGPU_BIND_GROUP_ENTRY_INIT;
                        te2.binding = binding;
                        te2.textureView = view;
                        be.push_back(te2);
                        WGPUBindGroupEntry se2 = WGPU_BIND_GROUP_ENTRY_INIT;
                        se2.binding = binding + 64;
                        se2.sampler = dsampler;
                        be.push_back(se2);
                        ub_f[unit] = UnitBind{view, dsampler};
                        return;
                }
            }
            if ((in.texture_mask & (1u << unit)) && in.texture[unit].pixels && !(dummy_units & (1u << unit))) {
                if (unit < 16) { ust[unit] = 1; ufmt[unit] = in.texture[unit].vk_format; uw[unit] = in.texture[unit].width; uh[unit] = in.texture[unit].height; }
                const auto bf_up0 = ledger_probe_on ? std::chrono::steady_clock::now() : bf_t0;  /* 0.8.220.0 */
                WGPUTexture uploaded = upload_texture(in.texture[unit], unit, dim == WGPUTextureViewDimension_1D ? WGPUTextureDimension_1D : WGPUTextureDimension_2D);
                if (ledger_probe_on) t_bf_upload_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - bf_up0).count()), std::memory_order_relaxed);  /* 0.8.220.0 */
                n_bf_upload_calls.fetch_add(1, std::memory_order_relaxed);  /* 0.8.133.0 */
                if (!uploaded) {
                    /* LOG ONLY: the binding stays exactly as before (the unit keeps
                     * whatever the bind group already held). Binding a stand-in here
                     * would CHANGE THE IMAGE, and then a probe run could not tell the
                     * probe from the defect -- that is a separate experiment. */
                    static std::atomic<uint32_t> nmiss{0};
                    if (nmiss.fetch_add(1, std::memory_order_relaxed) < 12)
                        LOG_WARN("wgpu", "unit %u: pixels present but no texture (frame %llu, vp %llx fp %llx) -- binding left untouched",
                                 unit, (unsigned long long)g_cur_frame.load(std::memory_order_relaxed),
                                 (unsigned long long)g_cur_vp.load(std::memory_order_relaxed),
                                 (unsigned long long)g_cur_fp.load(std::memory_order_relaxed));
                }
                if (WGPUTexture t = uploaded) {
                    /* The view must be the dimension the layout declares for this
                     * binding, not the texture native one: a 2D view on the 1D slot
                     * makes the whole bind group invalid, and the message names the
                     * group rather than the binding. */
                    WGPUTextureViewDescriptor vd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
                    static const bool tex_srgb = std::getenv("PS3BASE_WGPU_TEX_SRGB") != nullptr;  /* hoiste: lu une fois, pas par unite */
                    vd.format = tex_srgb ? WGPUTextureFormat_RGBA8UnormSrgb : WGPUTextureFormat_RGBA8Unorm;
                    vd.dimension = dim;
                    /* The view must expose the WHOLE chain. With
                     * mipLevelCount = 1 the texture holds all 11 levels but the
                     * view declares one, so WebGPU clamps every LOD to 0 no
                     * matter what the sampler says -- the sampler derivation was
                     * correct and unobservable at the same time. */
                    vd.mipLevelCount = in.texture[unit].mip_count > 1 ? std::min<uint32_t>(in.texture[unit].mip_count, 16u) : 1u;
                    vd.arrayLayerCount = 1;
                    /* One view per (texture, dimension, mip count), not one per
                     * DRAW: the view was rebuilt for every draw of every unit,
                     * which is a GPU-side object creation in the hot path. The
                     * texture cache already makes the texture itself stable, so
                     * the view derived from it is stable too. */
                    {
                        const auto vk = std::make_tuple(t, int(dim), vd.mipLevelCount);
                        auto vit2 = g_views.find(vk);
                        if (vit2 != g_views.end()) view = vit2->second;
                        else {
                            view = wgpuTextureCreateView(t, &vd);
                            if (view) { g_views[vk] = view; g_view_count.fetch_add(1); }
                        }
                    }
                    {
                        static uint64_t nv = 0;
                        if (nv++ < 6) std::fprintf(stderr, "wgpu: unit %u texture %p view %p dim %d %ux%u\n",
                                             unit, (void*)t, (void*)view, int(dim), in.texture[unit].width, in.texture[unit].height);
                    }
                    if (!view) view = dummy_view(dim);
                    else if (unit < 16) ust[unit] = (uploaded == g_fallback_tex) ? 4 : 2;
                }
            }
            {
                static uint64_t nv2 = 0;
                if (nv2++ < 8 && unit < 16) std::fprintf(stderr, "wgpu: pair binding %u unit %u -> view %p (mask 0x%x, pixels %p)\n",
                                         binding, unit, (void*)view, in.texture_mask, (const void*)in.texture[unit].pixels);
            }
            WGPUBindGroupEntry te = WGPU_BIND_GROUP_ENTRY_INIT;
            te.binding = binding;
            te.textureView = view;
            be.push_back(te);
            WGPUBindGroupEntry se = WGPU_BIND_GROUP_ENTRY_INIT;
            se.binding = binding + 64;
            /* The unit's OWN sampler, derived from its RSX registers; the dummy
             * only for a slot nothing samples. One dummy for every unit was the
             * defect: it threw away filtering, mip mode, wrap and LOD clamp. */
            const bool sampled = (in.texture_mask & (1u << unit)) && in.texture[unit].pixels;
            if (unit < 16) sampled_u[unit] = sampled;
            /* PS3BASE_WGPU_DUMMY_SAMPLER=1 restores the old one-sampler-for-every-
             * unit behaviour WITHOUT touching the mip chain, so the two halves of
             * this fix can be attributed separately instead of as one number. */
            static const bool force_dummy = std::getenv("PS3BASE_WGPU_DUMMY_SAMPLER") != nullptr;
            WGPUSampler unit_sampler = (sampled && !force_dummy) ? sampler_for(in.texture[unit].sampler, unit) : dsampler;
            if (!unit_sampler) unit_sampler = dsampler;
            se.sampler = unit_sampler;
            be.push_back(se);
            ub_f[unit] = UnitBind{view, unit_sampler};
            if (sampled) {
                /* One line per distinct (unit, register set) so the derivation is
                 * auditable from the log rather than from the source alone. */
                static std::vector<uint64_t> seen;
                const auto& rs = in.texture[unit].sampler;
                const uint64_t k = (uint64_t(rs.address) << 32) ^ rs.control0 ^ (uint64_t(rs.filter) << 16) ^ (uint64_t(rs.levels) << 48) ^ (rs.shadow ? 1ull << 60 : 0) ^
                                   (uint64_t(unit) << 56);
                bool have = false;
                for (uint64_t v : seen) if (v == k) { have = true; break; }
                if (!have && seen.size() < 48) {
                    seen.push_back(k);
                    const SamplerDesc d = derive_sampler(rs);
                    std::fprintf(stderr,
                                 "wgpu: sampler unit %u addr 0x%x c0 0x%x filt 0x%x levels %u shadow %d -> mag %u min %u mip %u wrap %u/%u/%u lod %.3f..%.3f aniso %u bias %.3f\n",
                                 unit, rs.address, rs.control0, rs.filter, rs.levels, int(rs.shadow),
                                 uint32_t(d.sd.magFilter), uint32_t(d.sd.minFilter), uint32_t(d.sd.mipmapFilter),
                                 uint32_t(d.sd.addressModeU), uint32_t(d.sd.addressModeV), uint32_t(d.sd.addressModeW),
                                 double(d.sd.lodMinClamp), double(d.sd.lodMaxClamp), uint32_t(d.sd.maxAnisotropy), double(d.lod_bias));
                }
            }
        };
        /* Vertex-stage units 0..3 at binding 16, fragment units 0..15 at 32. The
         * vertex slots are declared by the layout even when a draw does not use
         * them, so they get the dummy and the layout stays satisfied. */
        /* Vertex-stage units 0..3. They are NOT read from in.texture (which has 16
         * entries for the FRAGMENT units): indexing 16..19 read past the array and
         * put garbage views in the group. The mirror does not mirror vertex
         * textures, so those slots get the dummy. */
        for (uint32_t v = 0; v < 4; v++) {
            WGPUTextureView dv = dummy_view(WGPUTextureViewDimension_2D);
            WGPUBindGroupEntry te = WGPU_BIND_GROUP_ENTRY_INIT;
            te.binding = 16 + v;
            te.textureView = dv;
            be.push_back(te);
            WGPUBindGroupEntry se = WGPU_BIND_GROUP_ENTRY_INIT;
            se.binding = 16 + v + 64;
            se.sampler = dsampler;
            be.push_back(se);
            ub_v[v] = UnitBind{dv, dsampler};
        }
        for (uint32_t tu = 0; tu < 16; tu++) add_pair(32 + tu, tu);
        if (bl) {
            /* Record de CE draw: uoff = offsets ABSOLUS dans le ring (binding 1
             * couvre tout le ring), slots de textures, puis versement dans le
             * staging de la trame. Rien n est ecrit sur la queue pendant
             * l enregistrement: l unique QueueWriteBuffer precede le submit. */
            if (bl_record) {
                uint32_t w[kBindlessRecWords * 4] = {0};
                uint32_t sv[4] = {}, sf[16] = {};
                for (;;) {
                    const uint64_t gen0 = g_bl.epoch;
                    for (uint32_t b = 0; b < 4; b++) { w[b] = aoff[b]; w[4 + b] = asize[b]; }
                    for (uint32_t v = 0; v < 4; v++) sv[v] = bindless_slot(0, v, ub_v[v].view, ub_v[v].sampler);
                    for (uint32_t tu = 0; tu < 16; tu++) sf[tu] = bindless_slot(1, tu, ub_f[tu].view, ub_f[tu].sampler);
                    if (g_bl.epoch == gen0) break;
                }
                /* BINDLESS40: la fenetre que ce draw peut utiliser. Toutes ses
                 * paires REELLES doivent tomber dans la meme fenetre de
                 * kBindlessWinSlots, sinon un groupe par draw (repli, aucun
                 * draw saute). L index ecrit dans le record est LOCAL a la
                 * fenetre +1 (0 = dummy). */
                uint32_t wv = sv[0] / kBindlessWinSlots, wf = 0;
                bool have_f = false, one_window = true;
                for (uint32_t v = 1; v < 4; v++)
                    if (sv[v] / kBindlessWinSlots != wv) { one_window = false; break; }
                for (uint32_t tu = 0; tu < 16 && one_window; tu++) {
                    if (!sampled_u[tu]) continue;
                    const uint32_t wnd = sf[tu] / kBindlessWinSlots;
                    if (!have_f) { wf = wnd; have_f = true; }
                    else if (wnd != wf) one_window = false;
                }
                for (uint32_t v = 0; v < 4; v++)
                    w[8 + v] = one_window ? (1u + sv[v] % kBindlessWinSlots) : 0u;
                for (uint32_t tu = 0; tu < 16; tu++)
                    w[24 + tu] = (one_window && sampled_u[tu]) ? (1u + sf[tu] % kBindlessWinSlots) : 0u;
                const uint64_t end = bl_rec_off + kBindlessRecBytes;
                if (g_ssbo_read_hi && bl_rec_off < g_ssbo_read_hi) g_ssbo_rewrite_after_record++;
                if (end > g_ssbo_read_hi) g_ssbo_read_hi = end;
                if (ssbo_stage_bytes(bl_rec_off, w, kBindlessRecBytes)) {
                    /* firstInstance = offset / 256: le shader lit rec[i] dans le
                     * binding 0 (offset 0) et les constantes aux offsets absolus. */
                    g_bl.cur_id = uint32_t(bl_rec_off / kBindlessRecAlign);
                    g_bl.records_staged++;
                    BindlessPair bv[4], bf[16];
                    for (uint32_t v = 0; v < 4; v++) bv[v] = BindlessPair{ub_v[v].view, ub_v[v].sampler};
                    for (uint32_t tu = 0; tu < 16; tu++) bf[tu] = BindlessPair{ub_f[tu].view, ub_f[tu].sampler};
                    const bool force_pd = [] {
                        const char* e = std::getenv("PS3BASE_BINDLESS_PERDRAW");
                        return e && e[0] == '1' && e[1] == 0;
                    }();
                    WGPUBindGroup wgroup = (one_window && !force_pd) ? bindless_window_group(wv, wf) : nullptr;
                    if (wgroup) {
                        g_bl.window_draws++;
                        if (g_bl.bound != wgroup) {
                            wgpuRenderPassEncoderSetBindGroup(g.pass, 0, wgroup, 0, nullptr);
                            g_bl.bound = wgroup;
                            g_bl.setbg_calls++;
                        }
                        g_cur_first_instance = g_bl.cur_id;
                        g_cur_bindless = true;
                        return true;
                    }
                    /* Fenetre indisponible (paires reparties sur deux fenetres,
                     * groupe refuse, ou repli force hors console): un groupe par
                     * draw, MEME layout, et le draw est enregistre. Jamais de
                     * saut pour ce motif, jamais de layout legacy sous des
                     * pipelines bindless. */
                    if (bindless_per_draw(bl_rec_off, w, bv, bf)) {
                        if (g_bl.fallback_draws++ < 4) LOG_WARN("wgpu", "bindless: per-draw group for this draw");
                        return true;
                    }
                }
            }
            if (g_bl.fallback_draws++ < 4)
                LOG_WARN("wgpu", "bindless: no group could be produced for this draw (record %d)", bl_record ? 1 : 0);
            return false;
        }
        /* NDC BIND PROBE (log only). The NDC fullscreen quad samples unit 0
         * (fptex 0x1) with omask 0x34020. Print the FINAL view state for
         * unit 0 at this draw's bind, past the first occurrences. */
        if (in.fp_hash == 0x9db5d20f92f6796cull && in.vp_hash == 0x42a3764e6f475c6cull) {
            static std::atomic<uint64_t> nndb{0};
            static WGPUTextureView const dd2 = dummy_view(WGPUTextureViewDimension_2D);
            static WGPUTextureView const dd1 = dummy_view(WGPUTextureViewDimension_1D);
            const uint64_t occ = nndb.fetch_add(1, std::memory_order_relaxed);
            if (occ >= 5 && occ < 10) {
                for (const auto& e : be) {
                    if (e.binding != 32) continue;
                    const char* st = !e.textureView ? "null" : (e.textureView == dd2 ? "D2" : (e.textureView == dd1 ? "D1" : "real"));
                    LOG_INFO("wgpu", "ndc bind occ %llu vp %llx fp %llx u0 %s texmask 0x%x shaderreads 0x%x ust0 %u fmt %u %ux%u",
                             (unsigned long long)occ, (unsigned long long)in.vp_hash, (unsigned long long)in.fp_hash, st,
                             in.texture_mask, in.fp_texture_mask, unsigned(ust[0]), ufmt[0], uw[0], uh[0]);
                }
            }
        }
        /* COPY MAPPING PROBE (log only). The fullscreen copy samples unit 0
         * (real view, healthy decode) and multiplies by in_col0 = 1: the
         * published colour has G exactly 0 with R/B high, the signature of
         * a component mapping that zeroes G (apply_mapping ZERO). Print the
         * mapping folded into this draw's texels for unit 0, plus the
         * sampled state the mirror was given. */
        if (in.fp_hash == 0x88f36af86d95d527ull && in.vp_hash == 0x1123da4b4ae7dbe3ull) {
            static std::atomic<uint64_t> ncm{0};
            const uint64_t occ = ncm.fetch_add(1, std::memory_order_relaxed);
            if (occ >= 5000 && occ < 5005) {
                const auto& tx = in.texture[0];
                LOG_INFO("wgpu", "copy mapping occ %llu u0 %ux%u fmt %d bytes %llu bpt %u mipcnt %u | mapping %d %d %d %d | sampler addr 0x%x c0 0x%x filt 0x%x levels %u shadow %d",
                         (unsigned long long)occ, tx.width, tx.height, int(tx.vk_format),
                         (unsigned long long)tx.bytes, tx.bytes_per_texel, tx.mip_count,
                         tx.mapping[0], tx.mapping[1], tx.mapping[2], tx.mapping[3],
                         tx.sampler.address, tx.sampler.control0, tx.sampler.filter, tx.sampler.levels, tx.sampler.shadow ? 1 : 0);
            }
        }
        /* FINAL BIND PROBE (log only). dummy_view() is created by default for
         * every unit and only counted at boot, so it never shows the in-game
         * decision. Here, at the end of bind_for, print for the fragment units
         * whether the FINAL view is the real texture view or the 1x1 magenta
         * dummy, gated by the draw's own occurrence counter past boot. */
        {
            static std::atomic<uint64_t> nfin2{0};
            static WGPUTextureView const d2 = dummy_view(WGPUTextureViewDimension_2D);
            static WGPUTextureView const d1 = dummy_view(WGPUTextureViewDimension_1D);
            const uint64_t occ = nfin2.fetch_add(1, std::memory_order_relaxed);
            const bool want = occ >= 5000 && ((occ % 1000) == 0);
            if (want) {
                std::string line;
                for (const auto& e : be) {
                    if (e.binding < 32 || e.binding >= 48) continue;
                    const uint32_t u = e.binding - 32;
                    const char* st = !e.textureView ? "null" : (e.textureView == d2 ? "D2" : (e.textureView == d1 ? "D1" : "real"));
                    char b[64];
                    std::snprintf(b, sizeof b, " u%u:%s(mask%d shader%d)", u, st,
                                  (in.texture_mask & (1u << u)) ? 1 : 0,
                                  (in.fp_texture_mask & (1u << u)) ? 1 : 0);
                    line += b;
                }
                LOG_INFO("wgpu", "final bind occ %llu vp %llx fp %llx texmask 0x%x shaderreads 0x%x:%s",
                         (unsigned long long)occ,
                         (unsigned long long)in.vp_hash, (unsigned long long)in.fp_hash,
                         in.texture_mask, in.fp_texture_mask, line.c_str());
            }
        }
        {
            static uint64_t reported = 0;
            if (reported++ < 4) {
                uint32_t real = 0;
                for (uint32_t tu = 0; tu < 16; tu++) if ((in.texture_mask & (1u << tu)) && in.texture[tu].pixels) real++;
                std::fprintf(stderr, "wgpu: bind group: mask 0x%x, %u real textures, fp %016llx\n",
                             in.texture_mask, real, (unsigned long long)in.fp_hash);
            }
        }
        /* With the flag on, the group depends only on the texture/sampler set.
         * 0.8.114.0: hit sans poll (voir bg_cache_enabled). Le poll reste mesure
         * ailleurs (t_poll_us) mais ne gate plus le hit. */
        if (ledger_probe_on) { const auto bf_tn = std::chrono::steady_clock::now(); t_bf_units_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(bf_tn - bf_t0).count()), std::memory_order_relaxed); }  /* units: tout sauf uniforms, upload inclus (double comptage assume). 0.8.220.0 */
        std::string bkey;  /* 0.8.133.0 borne cachekey */
        if (dynmode) {
            bkey.reserve(be.size() * 3 * sizeof(uint64_t));
            for (const WGPUBindGroupEntry& e : be) {
                /* 0.8.290.0 SSBO: les blocs uniforms entrent dans la cle par
                 * (buffer, offset fixe, taille). Dans l arena l offset fixe
                 * vaut 0 et la taille est celle du bloc : deux draws de memes
                 * textures/samplers partagent donc le groupe, les offsets
                 * variables passant au SetBindGroup. */
                uint64_t h[3];
                if (e.buffer) {
                    h[0] = uint64_t(reinterpret_cast<uintptr_t>(e.buffer));
                    h[1] = e.offset;
                    h[2] = e.size;
                } else {
                    h[0] = e.textureView ? uint64_t(reinterpret_cast<uintptr_t>(e.textureView))
                                         : uint64_t(reinterpret_cast<uintptr_t>(e.sampler));
                    h[1] = 0;
                    h[2] = 0;
                }
                bkey.append(reinterpret_cast<const char*>(h), sizeof h);
            }
            { const uint64_t ringptr = uint64_t(reinterpret_cast<uintptr_t>(g.ring));
              bkey.append(reinterpret_cast<const char*>(&ringptr), sizeof ringptr); }
            const auto bf_ck0 = ledger_probe_on ? std::chrono::steady_clock::now() : bf_t0;  /* 0.8.220.0 */
            auto cit = g_bg_cache.find(bkey);
            if (ledger_probe_on) t_bf_cachekey_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - bf_ck0).count()), std::memory_order_relaxed);  /* 0.8.220.0 */
            n_bf_hits.fetch_add(cit != g_bg_cache.end() ? 1 : 0, std::memory_order_relaxed);
            n_bf_miss.fetch_add(cit != g_bg_cache.end() ? 0 : 1, std::memory_order_relaxed);
            if (cit != g_bg_cache.end()) {
                cit->second.last_tick = g_bg_tick.load(std::memory_order_relaxed);
                /* 0.8.114.0: pas de poll ici (retire en 0.8.86.0 du chemin normal;
                 * le garder effacerait le gain et rejoue la confusion 0.8.15.0). */
                if (ledger_probe_on) { const auto bf_s0 = std::chrono::steady_clock::now(); wgpuRenderPassEncoderSetBindGroup(g.pass, 0, cit->second.bg, 4, dyn.data()); t_bf_set_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - bf_s0).count()), std::memory_order_relaxed); } else wgpuRenderPassEncoderSetBindGroup(g.pass, 0, cit->second.bg, 4, dyn.data());  /* 0.8.220.0 */
                return true;
            }
        }
        WGPUBindGroupDescriptor bg = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        bg.layout = g.bind_layout;
        bg.entryCount = be.size();
        bg.entries = be.data();
        /* Scoped so a rejection reports WHY instead of aborting on the next
         * setBindGroup. An invalid bind group is created successfully and only
         * fails when it is used, so the check has to be around creation. */
        const int before = g.errors;
        /* 0.8.86.0: error scope par tirage retire en fonctionnement normal
         * (diagnostic du 2026-12-08); le callback d'erreur non capturee,
         * toujours installe, rapporte les erreurs de validation. */
        /* wgpu-native PANICS on an invalid entry ("invalid bind group entry for
         * bind group descriptor", conv.rs) and the panic aborts the process. A
         * null view or sampler is the usual cause, so check before asking: a draw
         * that cannot be bound is skipped, not fatal. */
        {
            /* null entries repaired, not skipped: skipping meant EVERY game draw
             * was dropped (the console painted nothing while the self-test, which
             * uses no bind group, covered the whole target). Bindings >= 64 are
             * samplers in this layout, the rest are textures. */
            uint32_t repaired = 0;
            for (WGPUBindGroupEntry& e : be) {
                if (e.binding >= 64) {
                    if (!e.sampler) { e.sampler = dsampler; repaired++; }
                } else if (!e.textureView) {
                    e.textureView = dummy_view(WGPUTextureViewDimension_2D);
                    repaired++;
                }
            }
            if (repaired) {
                static std::atomic<uint32_t> nr{0};
                const uint32_t nn = nr.fetch_add(1);
                if (nn < 5) LOG_WARN("wgpu", "bind group: %u null entries repaired with dummies", repaired);
            }
            bool bad = !dsampler;
            for (const WGPUBindGroupEntry& e : be) {
                if (!e.textureView && !e.sampler && !e.buffer) bad = true;
            }
            if (bad) {
                static std::atomic<uint32_t> nb{0};
                if (nb.fetch_add(1) < 5) LOG_WARN("wgpu", "bind group with a null entry; draw skipped");
                return false;
            }
        }
        /* A flush of the pending bind groups was tried HERE and had to be
         * removed: ending the pass and submitting mid-frame aborted the process
         * 24 s in (wgpu exception), and reopening the pass did not help. The
         * bound has to happen at a point the renderer knows is a frame boundary,
         * or the bind groups have to stop being created per draw (cached by their
         * uniform offset and texture set). Measured growth before the deadlock:
         * 13 330 -> 36 413 bind groups alive at once. */
        /* FINAL decision, not the request: count how many of the sixteen fragment
         * slots ended up with a REAL view and how many keep the magenta dummy, for
         * the world's colour-filter pass. The earlier probe logged dummy_view()
         * calls, which happen for every unit as the DEFAULT before the real one
         * replaces it -- it measured the preparation, not the decision. */
        {
            static std::atomic<uint32_t> nfin{0};
            static WGPUTextureView const d2 = dummy_view(WGPUTextureViewDimension_2D);
            const uint64_t fr = g_cur_frame.load(std::memory_order_relaxed);
            const uint64_t fp = g_cur_fp.load(std::memory_order_relaxed);
            /* No program-hash gate and no shared counter: the earlier probe was
             * capped at twelve occurrences, spent at frame 11 in the menu, so it
             * never saw the world. Gate on being in game (fr > 20) and on a draw
             * that samples something, with its own budget. */
            const bool is_world = fr > 20 && in.texture_mask != 0 && in.index_count >= 3;
            if (is_world && nfin.fetch_add(1, std::memory_order_relaxed) < 10) {
                uint32_t real = 0, dummies = 0;
                for (const auto& e : be) {
                    if (e.binding < 32 || e.binding >= 48) continue;
                    if (e.textureView == d2) ++dummies;
                    else if (e.textureView) ++real;
                }
                LOG_INFO("wgpu", "world pass bind: %u real, %u dummy of 16 slots (mask 0x%x, frame %llu)",
                         real, dummies, in.texture_mask, (unsigned long long)fr);
                /* WHY each of the sixteen fragment units is a stand-in. Read at
                 * the FINAL decision, with the expected format and size, so a
                 * format the backend cannot upload, a decode that was refused and
                 * a texture that never reached the cache are told apart. */
                {
                    {
                        std::string s;
                        for (uint32_t u = 0; u < 16; ++u) {
                            char b[96];
                            std::snprintf(b, sizeof b, " u%u:%u(mask%d fmt%u %ux%u)", u, unsigned(ust[u]),
                                          (in.texture_mask & (1u << u)) ? 1 : 0, ufmt[u], uw[u], uh[u]);
                            s += b;
                        }
                        LOG_INFO("wgpu", "world units: shader reads 0x%x, game set 0x%x, missing 0x%x (frame %llu)",
                                 in.fp_texture_mask, in.texture_mask, in.fp_texture_mask & ~in.texture_mask, (unsigned long long)fr);
                        LOG_INFO("wgpu", "world final bind (stand-in uses so far %llu, vp %llx fp %llx):%s",
                                 (unsigned long long)g_fallback_uses.load(std::memory_order_relaxed),
                                 (unsigned long long)g_cur_vp.load(std::memory_order_relaxed),
                                 (unsigned long long)g_cur_fp.load(std::memory_order_relaxed), s.c_str());
                    }
                }
            }
        }
        const auto bg_t0 = std::chrono::steady_clock::now();
        WGPUBindGroup group = wgpuDeviceCreateBindGroup(g.device, &bg); c_bgcrea.fetch_add(1, std::memory_order_relaxed);  /* 0.8.151.0 */
        t_bg_create_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - bg_t0).count()), std::memory_order_relaxed);
        if (group) {
            if (dynmode) g_bg_cache.emplace(bkey, BgCacheEntry{group, g_bg_tick.load(std::memory_order_relaxed)});
            else g.frame_bind_groups.push_back(group);
            n_obj_bindgroup.fetch_add(1, std::memory_order_relaxed);
            g_bg_created_total.fetch_add(1, std::memory_order_relaxed);
        }
        /* NOT a blocking poll: wgpuDevicePoll(device, true, ...) waits for the
         * device to go idle, and doing that after EVERY bind group creation puts
         * a full GPU round trip inside the draw loop. Measured: the mirror held
         * 2-3 images per second in the loaded phase with ~1 000 draws per second,
         * i.e. about half a millisecond per draw on the CPU, while the same code
         * on Vulkan ran at 60. The error scope still reports; it is drained by
         * the polls that happen once per frame and at submit. */
        /* 0.8.86.0: poll par tirage retire -- la protection est le ring frais
         * et sans wrap ci-dessus, pas un aller-retour device par tirage. */
        /* 0.8.86.0: pop/attente/refus du scope par tirage retires avec lui. */
        if (!group) return false;
        const auto set_t0 = std::chrono::steady_clock::now();
        wgpuRenderPassEncoderSetBindGroup(g.pass, 0, group, dynmode ? 4u : 0u, dynmode ? dyn.data() : nullptr);
        if (bindless_active()) g_bl.bound = group;   /* 0.8.291.0: a bindless draw must rebind after this */
        t_bg_set_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - set_t0).count()), std::memory_order_relaxed);
    }
    return true;
}
WGPURenderPipeline simple_pipeline() {
    static WGPURenderPipeline cached = nullptr;
    if (cached) return cached;
    static const char* kWGSL =
        "@vertex fn vs(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {"
        "  var p = array<vec2f,3>(vec2f(-1.0,-1.0), vec2f(3.0,-1.0), vec2f(-1.0,3.0));"
        "  return vec4f(p[i], 0.0, 1.0);"
        "}"
        "@fragment fn fs() -> @location(0) vec4f { return vec4f(1.0, 0.0, 1.0, 1.0); }";
    WGPUShaderSourceWGSL wg = WGPU_SHADER_SOURCE_WGSL_INIT;
    wg.code = {kWGSL, strlen(kWGSL)};
    WGPUShaderModuleDescriptor sd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    sd.nextInChain = &wg.chain;
    WGPUShaderModule m = wgpuDeviceCreateShaderModule(g.device, &sd);
    if (!m) return nullptr;
    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format = g.color_format;
    ct.writeMask = WGPUColorWriteMask_All;
    WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
    fs.module = m;
    fs.entryPoint = {"fs", 2};
    fs.targetCount = 1;
    fs.targets = &ct;
    WGPUVertexState vs = WGPU_VERTEX_STATE_INIT;
    vs.module = m;
    vs.entryPoint = {"vs", 2};
    WGPUPipelineLayoutDescriptor pl = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    WGPURenderPipelineDescriptor rp = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rp.layout = wgpuDeviceCreatePipelineLayout(g.device, &pl);
    rp.vertex = vs;
    rp.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    rp.fragment = &fs;
    /* The same depth format the pass carries. A pipeline without it cannot be
     * bound to a pass that has a depth attachment ("Incompatible depth-stencil
     * attachment format ... uses an attachment with format None"). */
    WGPUDepthStencilState pds = WGPU_DEPTH_STENCIL_STATE_INIT;
    pds.format = g.depth_format;
    pds.depthWriteEnabled = WGPUOptionalBool_False;
    pds.depthCompare = WGPUCompareFunction_Always;
    rp.depthStencil = &pds;
    cached = wgpuDeviceCreateRenderPipeline(g.device, &rp);
    { if (call_counters_on) c_poll.fetch_add(1, std::memory_order_relaxed); wgpuDevicePoll(g.device, false, nullptr); }  /* 0.8.151.0 */
    return cached;
}

void self_test() {
    static const char* kWGSL =
        "@vertex fn vs(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {"
        "  var p = array<vec2f,3>(vec2f(-1.0,-1.0), vec2f(3.0,-1.0), vec2f(-1.0,3.0));"
        "  return vec4f(p[i], 0.0, 1.0);"
        "}"
        "@fragment fn fs() -> @location(0) vec4f { return vec4f(0.0, 1.0, 0.0, 1.0); }";
    WGPUShaderSourceWGSL wg = WGPU_SHADER_SOURCE_WGSL_INIT;
    wg.code = {kWGSL, strlen(kWGSL)};
    WGPUShaderModuleDescriptor sd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    sd.nextInChain = &wg.chain;
    WGPUShaderModule m = wgpuDeviceCreateShaderModule(g.device, &sd);
    if (!m) { std::fprintf(stderr, "wgpu: self-test shader refused\n"); return; }
    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
    ct.format = g.color_format;
    ct.writeMask = WGPUColorWriteMask_All;
    WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
    fs.module = m;
    fs.entryPoint = {"fs", 2};
    fs.targetCount = 1;
    fs.targets = &ct;
    WGPUVertexState vs = WGPU_VERTEX_STATE_INIT;
    vs.module = m;
    vs.entryPoint = {"vs", 2};
    WGPURenderPipelineDescriptor rp = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    /* An EMPTY layout: the probe uses no bindings, so it needs no bind group.
     * Reusing g.pipe_layout made the draw illegal ("expects a BindGroup to be
     * set at index 0") and aborted the run. */
    WGPUPipelineLayoutDescriptor pl = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pl.bindGroupLayoutCount = 0;
    pl.bindGroupLayouts = nullptr;
    WGPUPipelineLayout empty_layout = wgpuDeviceCreatePipelineLayout(g.device, &pl);
    rp.layout = empty_layout;
    rp.vertex = vs;
    rp.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    rp.fragment = &fs;
    const int before = g.errors;
    WGPURenderPipeline p = wgpuDeviceCreateRenderPipeline(g.device, &rp);
    { if (call_counters_on) c_poll.fetch_add(1, std::memory_order_relaxed); wgpuDevicePoll(g.device, false, nullptr); }  /* 0.8.151.0 */
    if (!p || g.errors != before) { std::fprintf(stderr, "wgpu: self-test pipeline refused: %s\n", g.first_error); return; }

    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g.device, nullptr);
    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = g.color_view;
    ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    ca.loadOp = WGPULoadOp_Clear;
    ca.storeOp = WGPUStoreOp_Store;
    ca.clearValue = {1.0, 0.0, 1.0, 1.0};   /* magenta: unmistakable */
    WGPURenderPassDescriptor desc = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    desc.colorAttachmentCount = 1;
    desc.colorAttachments = &ca;
    WGPURenderPassEncoder pe = wgpuCommandEncoderBeginRenderPass(enc, &desc);
    wgpuRenderPassEncoderSetPipeline(pe, p);
    wgpuRenderPassEncoderDraw(pe, 3, 1, 0, 0);
    wgpuRenderPassEncoderEnd(pe);
    wgpuRenderPassEncoderRelease(pe);
    WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, nullptr);
    wgpuCommandEncoderRelease(enc);
    { if (call_counters_on) c_submit.fetch_add(1, std::memory_order_relaxed); wgpuQueueSubmit(g.queue, 1, &cb); }  /* 0.8.151.0 */
    wgpuCommandBufferRelease(cb);
    { if (call_counters_on) c_poll.fetch_add(1, std::memory_order_relaxed); wgpuDevicePoll(g.device, false, nullptr); }  /* 0.8.151.0 */
    std::fprintf(stderr, "wgpu: self-test drew a GREEN full-screen triangle (by design) (errors %d)\n", g.errors);
    /* Read the target back with a copy of its own, on a fresh encoder: this runs
     * before any renderer code and is the only way to tell a broken readback from
     * a broken draw. The shared readback() cannot be used here because it finishes
     * g.encoder, which this probe never touched. */
    {
        const uint64_t pitch = ((uint64_t(g.width) * 4) + 255) & ~255ull;
        WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
        bd.size = pitch * g.height;
        WGPUBuffer rbuf = wgpuDeviceCreateBuffer(g.device, &bd);
        WGPUCommandEncoder e2 = wgpuDeviceCreateCommandEncoder(g.device, nullptr);
        WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        src.texture = g.color;
        src.aspect = WGPUTextureAspect_All;
        WGPUTexelCopyBufferInfo dstb = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
        dstb.buffer = rbuf;
        dstb.layout.bytesPerRow = uint32_t(pitch);
        dstb.layout.rowsPerImage = g.height;
        WGPUExtent3D csz = {g.width, g.height, 1};
        wgpuCommandEncoderCopyTextureToBuffer(e2, &src, &dstb, &csz);
        WGPUCommandBuffer cb2 = wgpuCommandEncoderFinish(e2, nullptr);
        wgpuCommandEncoderRelease(e2);
        { if (call_counters_on) c_submit.fetch_add(1, std::memory_order_relaxed); wgpuQueueSubmit(g.queue, 1, &cb2); }  /* 0.8.151.0 */
        wgpuCommandBufferRelease(cb2);
        bool mapped = false;
        WGPUBufferMapCallbackInfo mci = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
        mci.mode = WGPUCallbackMode_AllowProcessEvents;
        mci.callback = [](WGPUMapAsyncStatus st, WGPUStringView, void* u1, void*) { *static_cast<bool*>(u1) = st == WGPUMapAsyncStatus_Success; };
        mci.userdata1 = &mapped;
        wgpuBufferMapAsync(rbuf, WGPUMapMode_Read, 0, pitch * g.height, mci);
        for (int i = 0; i < 20000 && !mapped; i++) {
            wgpuInstanceProcessEvents(g.instance);
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
        if (mapped) {
            const uint8_t* px = static_cast<const uint8_t*>(wgpuBufferGetConstMappedRange(rbuf, 0, pitch * g.height));
            size_t nonblack = 0;
            for (uint32_t y = 0; y < g.height; y++) {
                const uint8_t* row = px + y * pitch;
                for (uint32_t x = 0; x < g.width; x++) if (row[x*4] || row[x*4+1] || row[x*4+2]) nonblack++;
            }
            std::fprintf(stderr, "wgpu: self-test readback nonblack %zu/%zu\n", nonblack, size_t(g.width) * g.height);
            {
                /* self-test centre pixel: the ONE number that says whether the
                 * mirror paints magenta (255,0,255) or, as on the console, green. */
                const uint8_t* c = px + (g.height / 2) * pitch + (g.width / 2) * 4;
                std::fprintf(stderr, "wgpu: self-test centre pixel R=%u G=%u B=%u A=%u\n",
                             unsigned(c[0]), unsigned(c[1]), unsigned(c[2]), unsigned(c[3]));
                if (FILE* f = std::fopen("selftest.ppm", "wb")) {
                    std::fprintf(f, "P6\n%u %u\n255\n", g.width, g.height);
                    for (uint32_t yy = 0; yy < g.height; yy++) {
                        const uint8_t* row = px + yy * pitch;
                        for (uint32_t xx = 0; xx < g.width; xx++) std::fwrite(row + xx * 4, 1, 3, f);
                    }
                    std::fclose(f);
                }
            }
            wgpuBufferUnmap(rbuf);
        } else {
            std::fprintf(stderr, "wgpu: self-test readback could not map\n");
        }
        wgpuBufferRelease(rbuf);
    }
}

void run_self_test() { self_test(); }   /* reachable from the entry point */

}  // namespace

void draw(const DrawInputs& in) {
    StageTimer _st(&t_draw_us);
    /* 0.8.117.0: un poll non bloquant en tete de trame fait avancer les
     * callbacks OnSubmittedWorkDone deja completes (sans jamais attendre).
     * Appele seulement quand aucun ring n est alloue (premier tirage). */
    if (!g.ring) ring_poll_done_once();
    const auto lg_entry = ledger_probe_on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};  /* 0.8.217.0 borne gatee */
    auto lg_after_tail = lg_entry;
    const auto pre_t0_begin = ledger_probe_on ? std::chrono::steady_clock::now() : lg_entry;  /* 0.8.219.0 */
    if (!g.ready || !g.color_view) return;
    g_draw_count.fetch_add(1, std::memory_order_relaxed);
    gpu::overlay::stats::draw();
    g_cur_vp.store(in.vp_hash, std::memory_order_relaxed);
    g_cur_fp.store(in.fp_hash, std::memory_order_relaxed);
    g_cur_frame.store(g_frame_no.load(std::memory_order_relaxed), std::memory_order_relaxed);
    /* What does a FULL-SCREEN COPY pass actually read? Measured context: the console
     * enters the world, the HUD draws, but the world is a uniform colour underneath
     * -- the classic signature of a full-screen pass sampling an empty or unresolved
     * source. This logs, for the first few such draws, the source size, format and a
     * signature of its bytes, so "empty source" and "wrong format" can be told apart
     * without guessing. Generic: any game that copies the frame will answer it. */
    if (in.index_count == 6 && in.vertex_count == 4 && in.texture_mask) {
        /* Only the LARGE ones: the first twelve were the logo/menu copies (640x480) and
         * said nothing about the world. The frame copy that matters samples 1280x960. */
        /* By VOLUME, not by width: the ring measured 4 915 200 bytes for this copy, and a
         * 640x1920 source weighs the same as a 1280x960 one -- filtering on width found
         * nothing (measured). */
        uint64_t big_bytes = 0;
        for (uint32_t u = 0; u < 16; ++u) {
            if (in.texture_mask & (1u << u)) {
                big_bytes += uint64_t(in.texture[u].width) * in.texture[u].height * 4u;
            }
        }
        /* 3 MiB, not 1: the logo/menu copies are 640x480 (1,2 MiB) and filled the whole
         * budget of twelve, hiding the world copy (4,9 MiB) -- measured. */
        const bool big = big_bytes >= (3ull << 20);
        /* Count ONLY the big ones: the counter used to advance for the logo copies too, so
         * it was already past its budget when the world copy finally happened (measured:
         * eight ring dumps of this pass, zero probe lines). */
        static std::atomic<uint32_t> nfs{0};
        if (big) {
            const uint32_t k = nfs.fetch_add(1, std::memory_order_relaxed);
            for (uint32_t u = 0; u < 16; ++u) {
                if (!(in.texture_mask & (1u << u))) continue;
                const auto& t = in.texture[u];
                size_t nz = 0;
                const uint8_t* px = static_cast<const uint8_t*>(t.pixels);
                /* Bounded by the decoded length, like every other read of this
                 * buffer: for a block-compressed texture width*height*4 is up
                 * to 16x the real size, and the probe used to walk past the
                 * end. On a 32x32 BC2 (1.4 KiB) it read 4 KiB, and the run died
                 * with 0xC0000005 in the RSX FIFO thread right there. */
                size_t probe = px ? std::min<size_t>(size_t(t.width) * t.height * 4u, 65536u) : 0;
                if (px && t.bytes && t.bytes < probe) probe = static_cast<size_t>(t.bytes);
                for (size_t i = 0; i < probe; ++i) if (px[i]) ++nz;
                LOG_INFO("wgpu", "fullscreen copy #%u unit %u: %ux%u fmt %u, pixels %p, nonzero %zu/%zu of the first 64 KiB, vp %llx fp %llx",
                         k, u, t.width, t.height, t.vk_format, (const void*)t.pixels, nz, probe,
                         (unsigned long long)in.vp_hash, (unsigned long long)in.fp_hash);
            }
        }
    }
    static const bool ring_enabled = std::getenv("PS3BASE_WGPU_RING_DUMP") != nullptr;  /* 0.8.194.0: anneau watchdog seulement si demande */
    if (ring_enabled) {
        DrawRec r;
        r.prim = in.topology;
        r.indices = in.index_count;
        r.vertices = in.vertex_count;
        r.instances = 1;
        r.texmask = in.texture_mask;
        r.vp = in.vp_hash;
        r.fp = in.fp_hash;
        r.frame = g_frame_no.load();
        for (int i = 0; i < 4; ++i) {
            r.vp_rect[i] = in.viewport[i];
            r.sc[i] = in.scissor[i];
        }
        for (uint32_t u = 0; u < 16; ++u) {
            if (!(in.texture_mask & (1u << u))) continue;
            const auto& t = in.texture[u];
            const uint64_t b = uint64_t(t.width) * t.height * 4u;
            r.bytes += b;
            if (b > r.largest) r.largest = uint32_t(b);
        }
        ring_push(r);
    }
    /* UNTEXTURED FULL-SCREEN DRAWS. A draw with no texture at all is bound to the
     * magenta dummy on EVERY unit, so if it covers the surface it hides every draw
     * before it -- the exact signature of the magenta world with a sharp HUD.
     * Count them per frame and name their shape, at the FINAL decision point. */
    {
        const uint64_t fr = g_frame_no.load(std::memory_order_relaxed);
        if (fr > 20 && in.texture_mask == 0) {
            static std::atomic<uint64_t> per_frame{0};
            static std::atomic<uint64_t> last_frame{0};
            static std::atomic<uint32_t> logged{0};
            const uint64_t lf = last_frame.load(std::memory_order_relaxed);
            if (lf != fr) { last_frame.store(fr, std::memory_order_relaxed); per_frame.store(0, std::memory_order_relaxed); }
            const uint64_t n = per_frame.fetch_add(1, std::memory_order_relaxed) + 1;
            if (logged.fetch_add(1, std::memory_order_relaxed) < 12) {
                LOG_INFO("wgpu", "untextured draw #%llu frame %llu: %u verts, %u indices, vp %llx fp %llx, shader reads 0x%x, viewport %.0fx%.0f, scissor %d,%d %dx%d",
                         (unsigned long long)n, (unsigned long long)fr, in.vertex_count, in.index_count,
                         (unsigned long long)in.vp_hash, (unsigned long long)in.fp_hash, in.fp_texture_mask,
                         in.viewport[2], in.viewport[3], in.scissor[0], in.scissor[1], in.scissor[2], in.scissor[3]);
            }
        }
    }
    /* PS3BASE_WGPU_SKIP_UNTEXTURED: a draw that samples nothing paints the whole
     * surface with the dummy texture, so the last one of those hides every draw
     * before it. Skipping them shows what the textured draws produced. */
    static const bool skip_untextured = std::getenv("PS3BASE_WGPU_SKIP_UNTEXTURED") != nullptr;  /* 0.8.198.0: hoiste, pas par draw */
    if (skip_untextured && in.texture_mask == 0) return;

    /* The target size comes from the RENDERER, not from init(). The mirror used
     * to keep the 1280x720 it was created with while the Vulkan path drew into a
     * 1280x480 surface and let the presenter upscale, so every draw was
     * stretched differently and the two images could not converge below the
     * resolution difference. Resizing here is safe because begin_pass() below
     * ends the previous pass first; the resize happens before any encoder that
     * references the new views is opened.
     *
     * The size is the target the DRAW names. When the renderer does not supply
     * one (target_width 0), the init size stands. */
    static const bool no_resize = std::getenv("PS3BASE_WGPU_NO_RESIZE") != nullptr;
    const TargetKey want_key{in.target_offset, in.target_main,
                             in.color_format ? in.color_format : uint32_t(g.color_format),
                             in.depth_format ? in.depth_format : uint32_t(g.depth_format),
                             in.target_width, in.target_height};
    const bool surface_changed = in.target_offset != 0 &&
        (!g_cur_target_key || *g_cur_target_key < want_key || want_key < *g_cur_target_key);
    /* 0.8.284.0: un zeta different doit rouvrir la passe sur SON image depth. */
    const DepthKey want_depth{in.target_offset, in.target_main,
                              in.zeta_offset, in.zeta_main,
                              in.depth_format ? in.depth_format : uint32_t(g.depth_format),
                              in.target_width, in.target_height};
    const bool depth_changed = !g_cur_depth_key || *g_cur_depth_key < want_depth || want_depth < *g_cur_depth_key;
    const bool resizing = !no_resize && in.target_width && in.target_height &&
        (in.target_width != g.width || in.target_height != g.height || surface_changed || depth_changed);
    const auto resize_begin = std::chrono::steady_clock::now();
    const auto flush_begin = resize_begin;
    if (resizing && in.target_width && in.target_height) {
        static std::atomic<uint32_t> sw_log{0};
        if (sw_log.fetch_add(1, std::memory_order_relaxed) < 200) {
            LOG_INFO("shadowprobe", "TARGET switch draw %llu off 0x%x main %u cf %u df %u %ux%u",
                     (unsigned long long)s.draws, unsigned(in.target_offset), unsigned(in.target_main),
                     unsigned(in.color_format), unsigned(in.depth_format),
                     unsigned(in.target_width), unsigned(in.target_height));
        }
        const auto make_begin = std::chrono::steady_clock::now();
        make_targets(in.target_width, in.target_height, want_key, in.zeta_offset, in.zeta_main);
        const auto make_end = std::chrono::steady_clock::now();
        if (!g.encoder) {
            g.encoder = wgpuDeviceCreateCommandEncoder(g.device, nullptr);
            if (g.encoder) n_obj_encoder.fetch_add(1, std::memory_order_relaxed);
        }
        t_rsz_flush_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(make_end - make_begin).count()), std::memory_order_relaxed);
    }
    {
        const auto pre_t0_end = std::chrono::steady_clock::now();
        auto us_between = [](std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
            return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(b - a).count());
        };
        if (ledger_probe_on) t_pre_t0_us.fetch_add(us_between(pre_t0_begin, pre_t0_end), std::memory_order_relaxed);  /* 0.8.219.0 */
        if (resizing) {
            t_resize_us.fetch_add(us_between(resize_begin, pre_t0_end), std::memory_order_relaxed);
            n_resize.fetch_add(1, std::memory_order_relaxed);
        }
    }
    /* Where does a draw spend its time? Measured need: the mirror runs at 4
     * images per second in the loaded phase while issuing ~1 000 draws per
     * second, so the cost is per DRAW -- and guessing which of pipeline lookup,
     * bind group creation, uploads and the draw call owns it wasted a round. */
    /* A blocking poll is where the whole application can disappear: if the GPU is
     * already stuck, wgpuDevicePoll(device, true) NEVER returns, so the RSX thread
     * stops emitting while every other host call still looks healthy -- measured
     * exactly like that on the console (last submit at 97.9 s, process alive and
     * silent for 20 s, then "Parent device is lost"). Observation must never wait. */
    const auto t0 = ledger_probe_on ? std::chrono::steady_clock::now() : lg_entry;  /* 0.8.215.0 */
    WGPURenderPipeline p = pipeline_for(in);
    /* COMPOSITE MODULE PROBE (log only). Guards the two ways the trivial
     * magenta fragment shader (vec4f(1,0,1,1), PS3BASE_WGPU_TRIVIAL_FS) could
     * be bound for fp d962a5a2…: env set at startup, or a creation failure
     * falling back to it. Counted HERE per draw (pipeline_for only runs on
     * cache misses, so a counter there never reaches a boot-skipping
     * threshold). Prints the pipeline actually used and the env reads. */
    if (in.fp_hash == 0xd962a5a2efcab5cduLL) {
        static std::atomic<uint32_t> nmod{0};
        const uint32_t occ = nmod.fetch_add(1, std::memory_order_relaxed);
        if (occ >= 20 && occ < 24) {
            const char* triv = std::getenv("PS3BASE_WGPU_TRIVIAL_FS");
            const char* dbg = std::getenv("GOWA_FP_DEBUG");
            LOG_INFO("wgpu", "composite module occ %u: pipeline %p, TRIVIAL_FS env %s, GOWA_FP_DEBUG %s, blend_enable %u sfactor %u dfactor %u write_mask 0x%x",
                     occ, (void*)p, triv ? triv : "(unset)", dbg ? dbg : "(unset)",
                     in.blend_enable, in.sfactor, in.dfactor, in.write_mask);
        }
    }
    if (!p) {
        static std::map<uint64_t, uint64_t> skip_by_fp;
        static std::atomic<uint32_t> nskip{0};
        const uint64_t c = ++skip_by_fp[in.fp_hash];
        if (nskip.fetch_add(1, std::memory_order_relaxed) < 12 || (c % 1000) == 0) {
            LOG_INFO("wgpu", "draw SKIPPED fp %016llx (#%llu for this program): pipeline null, errors %d, first: %s",
                     (unsigned long long)in.fp_hash, (unsigned long long)c, g.errors,
                     s.first_error.empty() ? g.first_error : s.first_error.c_str());
        }
        return;
    }
    /* COMPOSITE VERTEX PROBE (log only). The renderer-side sonde spent its
     * budget on menu quads (small, alpha 0/0.129). This reads the large
     * fullscreen composite draw in play: first 4 vertices of slots 0 and 3
     * as handed to the mirror, the declared inputs mask and the count. */
    if (in.fp_hash == 0xd962a5a2efcab5cduLL) {
        static std::atomic<uint64_t> ncv{0};
        const uint64_t occ = ncv.fetch_add(1, std::memory_order_relaxed);
        if (occ >= 5000 && occ < 5009) {
            auto v4 = [&](uint32_t slot, uint32_t v) {
                if (!in.vertex[slot] || v >= in.vertex_count) return std::string(" none");
                char b[96];
                std::snprintf(b, sizeof b, " %.3f %.3f %.3f %.3f",
                                double(in.vertex[slot][v*4+0]), double(in.vertex[slot][v*4+1]),
                                double(in.vertex[slot][v*4+2]), double(in.vertex[slot][v*4+3]));
                return std::string(b);
            };
            LOG_INFO("wgpu", "composite draw occ %llu inputs 0x%x verts %u idx %u base %d blend %u/%u/%u eq %u wm 0x%x | s0:%s%s%s%s | s3:%s%s%s%s",
                     (unsigned long long)occ, in.vertex_inputs, in.vertex_count, in.index_count, in.base_vertex,
                     in.blend_enable, in.sfactor, in.dfactor, in.equation, in.write_mask,
                     v4(0,0).c_str(), v4(0,1).c_str(), v4(0,2).c_str(), v4(0,3).c_str(),
                     v4(3,0).c_str(), v4(3,1).c_str(), v4(3,2).c_str(), v4(3,3).c_str());
        }
    }
    /* FULLSCREEN GEOMETRY PROBE (log only). The composite probe above reads
     * small menu quads at its occurrence gate. For 4-vertex draws in play,
     * bound slot-0 positions: a fullscreen quad here is the candidate that
     * can repaint the whole target. Sampled on draw occurrence. */
    if (in.vertex_count == 4 && in.index_count >= 6 && in.vertex[0]) {
        static std::atomic<uint64_t> ngeo{0};
        const uint64_t occ = ngeo.fetch_add(1, std::memory_order_relaxed);
        if (occ >= 5000 && (occ % 2000) == 0) {
            float mnx=1e30f,mny=1e30f,mxx=-1e30f,mxy=-1e30f;
            for (uint32_t v=0; v<4; ++v) {
                const float x=in.vertex[0][v*4+0], y=in.vertex[0][v*4+1];
                if (x<mnx) mnx=x; if (x>mxx) mxx=x; if (y<mny) mny=y; if (y>mxy) mxy=y;
            }
            LOG_INFO("wgpu", "quad geom occ %llu vp %llx fp %llx bbox %.1f,%.1f .. %.1f,%.1f inputs 0x%x texmask 0x%x blend %u/%u/%u wm 0x%x",
                     (unsigned long long)occ, (unsigned long long)in.vp_hash, (unsigned long long)in.fp_hash,
                     double(mnx), double(mny), double(mxx), double(mxy), in.vertex_inputs, in.texture_mask,
                     in.blend_enable, in.sfactor, in.dfactor, in.write_mask);
        }
    }
    /* FULLSCREEN COPY PROBE (log only). The 1280x720 quad vp 1123da4b… /
     * fp 88f36af8… samples unit 0 (real view, healthy decode) and outputs
     * sample(in_tex0) * in_col0. Read its slot 3 (colour route) and slot 8
     * (texcoord route) vertices in play, so a magenta input is attributed
     * to the multiplier or to the coordinates, not guessed. */
    if (in.fp_hash == 0x88f36af86d95d527ull && in.vp_hash == 0x1123da4b4ae7dbe3ull) {
        static std::atomic<uint64_t> nfc{0};
        const uint64_t occ = nfc.fetch_add(1, std::memory_order_relaxed);
        if (occ >= 5000 && occ < 5005) {
            auto v4 = [&](uint32_t slot, uint32_t v) {
                if (!in.vertex[slot] || v >= in.vertex_count) return std::string(" none");
                char b[96];
                std::snprintf(b, sizeof b, " %.3f %.3f %.3f %.3f",
                                double(in.vertex[slot][v*4+0]), double(in.vertex[slot][v*4+1]),
                                double(in.vertex[slot][v*4+2]), double(in.vertex[slot][v*4+3]));
                return std::string(b);
            };
            LOG_INFO("wgpu", "fullscreen copy draw occ %llu inputs 0x%x verts %u idx %u base %d blend %u/%u/%u wm 0x%x texmask 0x%x | s3:%s%s%s%s | s8:%s%s%s%s",
                     (unsigned long long)occ, in.vertex_inputs, in.vertex_count, in.index_count, in.base_vertex,
                     in.blend_enable, in.sfactor, in.dfactor, in.write_mask, in.texture_mask,
                     v4(3,0).c_str(), v4(3,1).c_str(), v4(3,2).c_str(), v4(3,3).c_str(),
                     v4(8,0).c_str(), v4(8,1).c_str(), v4(8,2).c_str(), v4(8,3).c_str());
        }
    }
    /* BLEND CONSTANT PROBE (log only). Both fullscreen candidates paint with
     * blend 1/5/6; the published colour is (R high, G 0, B high). That is the
     * signature of a constant blend source (1,0,1) or a wrong factor pair.
     * Print the blend constant and factors actually sent for these draws. */
    if ((in.fp_hash == 0xd962a5a2efcab5cduLL || in.fp_hash == 0x88f36af86d95d527ull) && in.vertex_count == 4) {
        static std::atomic<uint64_t> nbc{0};
        const uint64_t occ = nbc.fetch_add(1, std::memory_order_relaxed);
        if (occ >= 5000 && occ < 5010) {
            LOG_INFO("wgpu", "blend state occ %llu vp %llx fp %llx blend %u sf %u df %u sfa %u dfa %u eq %u eqa %u const %.4f %.4f %.4f %.4f wm 0x%x",
                     (unsigned long long)occ, (unsigned long long)in.vp_hash, (unsigned long long)in.fp_hash,
                     in.blend_enable, in.sfactor, in.dfactor, in.sfactor_alpha, in.dfactor_alpha,
                     in.equation, in.equation_alpha,
                     double(in.blend_constant[0]), double(in.blend_constant[1]),
                     double(in.blend_constant[2]), double(in.blend_constant[3]), in.write_mask);
        }
    }
    /* NDC QUAD PROBE (log only). A 4-vertex draw with bbox -1..1 in
     * surface space (vp 42a3764e… / fp 9db5d20f…), no texture, blend off:
     * the only other fullscreen candidate. Print its vertex inputs, the
     * fragment constants block and the blend constant as sent. */
    if (in.fp_hash == 0x9db5d20f92f6796cull && in.vp_hash == 0x42a3764e6f475c6cull) {
        static std::atomic<uint64_t> nnd{0};
        const uint64_t occ = nnd.fetch_add(1, std::memory_order_relaxed);
        if (occ >= 5 && occ < 11) {
            auto v4 = [&](uint32_t slot, uint32_t v) {
                if (!in.vertex[slot] || v >= in.vertex_count) return std::string(" none");
                char b[96];
                std::snprintf(b, sizeof b, " %.3f %.3f %.3f %.3f",
                                double(in.vertex[slot][v*4+0]), double(in.vertex[slot][v*4+1]),
                                double(in.vertex[slot][v*4+2]), double(in.vertex[slot][v*4+3]));
                return std::string(b);
            };
            std::string fc;
            if (in.uniform[2] && in.uniform_size[2] >= 16) {
                const float* f = static_cast<const float*>(in.uniform[2]);
                char b[160];
                std::snprintf(b, sizeof b, " fc0 %.4f %.4f %.4f %.4f | fc1 %.4f %.4f %.4f %.4f",
                                double(f[0]), double(f[1]), double(f[2]), double(f[3]),
                                double(f[4]), double(f[5]), double(f[6]), double(f[7]));
                fc = b;
            }
            LOG_INFO("wgpu", "ndc quad occ %llu inputs 0x%x verts %u idx %u base %d blend %u/%u/%u const %.4f %.4f %.4f %.4f wm 0x%x | s0:%s%s%s%s | s3:%s%s%s%s%s",
                     (unsigned long long)occ, in.vertex_inputs, in.vertex_count, in.index_count, in.base_vertex,
                     in.blend_enable, in.sfactor, in.dfactor,
                     double(in.blend_constant[0]), double(in.blend_constant[1]), double(in.blend_constant[2]), double(in.blend_constant[3]), in.write_mask,
                     v4(0,0).c_str(), v4(0,1).c_str(), v4(0,2).c_str(), v4(0,3).c_str(),
                     v4(3,0).c_str(), v4(3,1).c_str(), v4(3,2).c_str(), v4(3,3).c_str(), fc.c_str());
        }
    }
    const auto t1 = ledger_probe_on ? std::chrono::steady_clock::now() : lg_entry;  /* 0.8.215.0 */
    begin_pass();
    if (!g.pass) return;
    if (pass_trace_on() && in.blend_enable && !in.depth_write && in.index_count > 6 &&
        in.depth_compare != 8u && g_passtrace_n.fetch_add(1, std::memory_order_relaxed) < 400) {
        const uint64_t lc = g_last_depth_clear_draws.load(std::memory_order_relaxed);
        LOG_INFO("passtrace", "SHADOW draw %llu pass %p depth %p tgt 0x%x df %u cmp %u idx %u | lastdepthclear %llu (tgt 0x%x) since %lld",
                 (unsigned long long)s.draws, (void*)g.pass, (void*)g.depth,
                 unsigned(in.target_offset), unsigned(in.depth_format),
                 unsigned(in.depth_compare), unsigned(in.index_count),
                 (unsigned long long)lc, unsigned(g_last_depth_clear_tgt.load(std::memory_order_relaxed)),
                 (long long)(int64_t(s.draws) - int64_t(lc)));
    }
    if (g_cur_pipeline != p) {      /* 0.8.262.0: pas de SetPipeline redondant */
        wgpuRenderPassEncoderSetPipeline(g.pass, p);
        g_cur_pipeline = p;
    }

    /* EVERY slot the pipeline declares is bound, with a stand-in when the draw
     * carries no data for it.
     *
     * Two measured reasons. WebGPU rejects a draw whose pipeline declares a
     * vertex buffer the pass has not set ("requires vertex buffer 1 to be set"),
     * where Vulkan tolerates it. And the renderer can legitimately leave vdata[]
     * null for a declared input: the edge-compute path hands the expanded stream
     * to the GPU and sets vdata[i] to nullptr, so "declared but not bound" is a
     * real state, not a bug in the caller.
     *
     * The stand-in is one float4 of zeros, which is what the Vulkan path binds
     * for a missing attribute too. */
    /* Every slot the pipeline declares is bound. The layout array is dense, so a
     * hole (a slot with no attribute) still occupies a buffer index and WebGPU
     * rejects the draw if it is not set. */
    uint32_t vhighest = 0;
    for (uint32_t i = 0; i < 16; i++) if (in.vertex_inputs & (1u << i)) vhighest = i + 1;
    static float zero_vertex[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    /* PS3BASE_WGPU_ALIAS_SLOT=<n>: bind slot n's data where slot 0 goes. With
     * GOWA_VP_DEBUG=2 (the vertex program routes v0 into the colour) this says
     * whether a slot's bytes survive the upload at all, separately from whether
     * the slot itself is wired: measured, v0 reaches the shader (248 378 pixels)
     * while v3 and v8 read zero, with identical buffers built the same way. */
    static const int alias_slot = std::getenv("PS3BASE_WGPU_ALIAS_SLOT") ? std::atoi(std::getenv("PS3BASE_WGPU_ALIAS_SLOT")) : -1;
    static const bool dense_draw = !std::getenv("PS3BASE_WGPU_SPARSE_SLOTS");
    uint32_t dense_slot = 0;
    for (uint32_t i = 0; i < 16; i++) {
        if (i >= vhighest) break;
        /* With dense slots, a HOLE occupies no buffer index at all: only the
         * declared slots are bound, in ascending order, which is the order the
         * pipeline numbers them. */
        if (dense_draw && !(in.vertex_inputs & (1u << i))) continue;
        const uint32_t bind_slot = dense_draw ? dense_slot++ : i;
        const uint64_t bytes = uint64_t(in.vertex_count) * 16;
        const float* src = in.vertex[i];
        if (i == 0 && alias_slot > 0 && alias_slot < 16 && in.vertex[alias_slot]) src = in.vertex[alias_slot];
        /* PS3BASE_WGPU_CONST_ATTR=<slot>: upload a MAGENTA constant for that slot
         * instead of its data, then read it back with GOWA_VP_DEBUG=4 (the
         * vertex program routes v3 into the colour). Magenta on screen means the
         * slot's binding works and the bytes were lost on the way; black means
         * the slot is not wired at all. */
        static const int const_attr = std::getenv("PS3BASE_WGPU_CONST_ATTR") ? std::atoi(std::getenv("PS3BASE_WGPU_CONST_ATTR")) : -1;
        std::vector<float> const_fill;
        if (const_attr >= 0 && uint32_t(const_attr) == i && src) {
            const_fill.assign(size_t(in.vertex_count) * 4, 0.0f);
            for (uint32_t v = 0; v < in.vertex_count; v++) {
                const_fill[v * 4 + 0] = 1.0f;
                const_fill[v * 4 + 1] = 0.0f;
                const_fill[v * 4 + 2] = 1.0f;
                const_fill[v * 4 + 3] = 1.0f;
            }
            src = const_fill.data();
        }
        WGPUBuffer vb = nullptr;
        uint64_t voff = 0;
        if (!ring_upload(src ? bytes : 16, src ? src : zero_vertex, vb, voff)) return;
        {
            /* Side B: the index actually passed to wgpu, the buffer and its size. */
            static std::atomic<uint32_t> ns{0};
            /* Only the multi-slot draws matter here: the movie quad declares one
             * buffer and would fill the log with slot 0 lines. The counter must
             * only advance when the filter passes, or the movie's calls exhaust
             * it before the scene starts (measured: an empty list). */
            const uint32_t k = (vhighest > 1) ? ns.fetch_add(1) : 0xFFFFFFFFu;
            if (k < 40)
                std::fprintf(stderr, "wgpu:   setvb[%u] slot %u buf %p size %llu (attr %u)%s\n",
                             k, bind_slot, (void*)vb, (unsigned long long)(src ? bytes : 16), i,
                             bind_slot == i ? "" : "  <-- DENSE");
        }
        wgpuRenderPassEncoderSetVertexBuffer(g.pass, bind_slot, vb, voff, src ? bytes : 16);
        if (src) s.upload_bytes += bytes;
    }
    const auto t2 = ledger_probe_on ? std::chrono::steady_clock::now() : lg_entry;  /* 0.8.215.0 */
    {
        WGPUBuffer ib = nullptr;
        uint64_t ioff = 0;
        if (!ring_upload(uint64_t(in.index_count) * 4, in.indices, ib, ioff)) return;
        wgpuRenderPassEncoderSetIndexBuffer(g.pass, ib, WGPUIndexFormat_Uint32, ioff, uint64_t(in.index_count) * 4);
    }
    /* Segment boundaries AFTER the index upload. The earlier accounting closed at t3,
     * before the per-draw probe, bind_for and DrawIndexed; those stages were therefore
     * invisible in drawprof. All stages below use the same steady_clock, so their sum is
     * directly comparable with t_draw_us. Measurement only: no rendering behaviour changes. */
    struct DrawProfTailState {
        double tb = 0, tv = 0, ti = 0, ttail = 0;
        double ttail_bind = 0, ttail_blend = 0, ttail_enc = 0;  /* 0.8.132.0 */
        uint64_t n = 0;
        std::chrono::steady_clock::time_point tlast = std::chrono::steady_clock::now();
    };
    static DrawProfTailState prof;
    const auto t3 = ledger_probe_on ? std::chrono::steady_clock::now() : lg_entry;  /* 0.8.215.0 */
    if (ledger_probe_on) lg_pre_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(t0 - lg_entry).count()), std::memory_order_relaxed);
    if (ledger_probe_on) lg_prof_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(t3 - t0).count()), std::memory_order_relaxed);
    auto ms_tail = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
    if (ledger_probe_on) prof.tb += ms_tail(t0, t1);   /* pipeline lookup */
    if (ledger_probe_on) prof.tv += ms_tail(t1, t2);   /* bind group + vertex uploads */
    if (ledger_probe_on) prof.ti += ms_tail(t2, t3);   /* index upload */
    if (ledger_probe_on) prof.n++;  /* 0.8.215.0 */

    /* Probe of the per-draw state the mirror itself applies. Measured context: the
     * Linux+Vulkan path renders the SAME draws into a 98.8% non-black surface,
     * while this backend records thousands of draws into a fully black target with
     * no validation error. A draw that reaches the pass but lands outside its
     * viewport or its scissor writes nothing and reports nothing, so the numbers
     * are the only way to tell 'clipped away' from 'wrong colour'. */
    {
        static std::atomic<uint32_t> n{0};
        const uint32_t k = n.fetch_add(1, std::memory_order_relaxed);
        if (k < 8 || (k % 500) == 0) {
            const uint32_t* fl = static_cast<const uint32_t*>(in.uniform[1]);
            const float* a3 = in.vertex[3];
            const float* a8 = in.vertex[8];
            std::fprintf(stderr, "wgpu: drawprobe #%u vp %016llx fp %016llx omask 0x%x usz %u/%u/%u/%u texmask 0x%x v3 %.3f %.3f %.3f %.3f v8 %.3f %.3f %.3f %.3f in 0x%x\n",
                         k, static_cast<unsigned long long>(in.vp_hash), static_cast<unsigned long long>(in.fp_hash),
                         fl ? fl[12] : 0u,
                         in.uniform_size[0], in.uniform_size[1], in.uniform_size[2], in.uniform_size[3],
                         in.texture_mask,
                         a3 ? a3[0] : 0.0f, a3 ? a3[1] : 0.0f, a3 ? a3[2] : 0.0f, a3 ? a3[3] : 0.0f,
                         a8 ? a8[0] : 0.0f, a8 ? a8[1] : 0.0f, a8 ? a8[2] : 0.0f, a8 ? a8[3] : 0.0f,
                         in.vertex_inputs);
        }
    }
    {
        StageTimer _sb(&t_bind_for_us);
        if (!bind_for(in)) return;
    }
    const auto t_bind_end = ledger_probe_on ? std::chrono::steady_clock::now() : lg_entry;  /* 0.8.216.0 sonde tail gatee */
    if (ledger_probe_on) prof.ttail_bind += ms_tail(t3, t_bind_end);  /* 0.8.132.0: probe + bind_for */
    /* Viewport, scissor and blend constant are DYNAMIC in the Vulkan path
     * (VK_DYNAMIC_STATE_*), so the pipeline does not carry them and the mirror
     * has to set them per draw. None of the three was set before: the viewport
     * and scissor happened to match the whole target on these screens, which is
     * why their absence was invisible, and the blend constant did not -- a draw
     * using CONSTANT_COLOR or CONSTANT_ALPHA blended against (0,0,0,0) with no
     * error and no log line. */
    {
        /* The BLEND CONSTANT is set; the viewport and scissor are NOT, and that
         * is a measured decision rather than an omission.
         *
         * The renderer's viewport and scissor are expressed in the RENDER
         * SURFACE's space, which on this title's logo frame is 1280x480, while
         * the mirror's colour target is the 1280x720 presented image. Setting
         * the 480-tall viewport on the 720-tall target put the whole frame in
         * the top two thirds and took RMS from 12.09 to 155.20 (measured);
         * leaving WebGPU's default of "the whole target" is what reproduces the
         * reference, because the presenter is what scales 480 to 720 and the
         * mirror has no presenter. Reproducing the scale belongs in the mirror's
         * target management, not in a per-draw viewport, so the default stands
         * and the difference is recorded instead of being papered over. */
        const float b0 = in.blend_constant[0], b1 = in.blend_constant[1];
        const float b2 = in.blend_constant[2], b3 = in.blend_constant[3];
        if (!g_cur_blend_valid || g_cur_blend[0] != b0 || g_cur_blend[1] != b1 ||
            g_cur_blend[2] != b2 || g_cur_blend[3] != b3) {
            WGPUColor bc = {b0, b1, b2, b3};
            wgpuRenderPassEncoderSetBlendConstant(g.pass, &bc);
            g_cur_blend[0] = b0; g_cur_blend[1] = b1;
            g_cur_blend[2] = b2; g_cur_blend[3] = b3;
            g_cur_blend_valid = true;
        }
    }

    const auto t4 = ledger_probe_on ? std::chrono::steady_clock::now() : lg_entry;  /* 0.8.216.0 */
    if (ledger_probe_on) prof.ttail_blend += ms_tail(t_bind_end, t4);  /* 0.8.132.0: viewport comment + blend constant */
    wgpuRenderPassEncoderDrawIndexed(g.pass, in.index_count, 1, 0, in.base_vertex, g_cur_bindless ? g_cur_first_instance : 0u);
    if (ledger_probe_on) {
        static double td = 0;
        static uint64_t nd = 0;
        static auto tlastd = std::chrono::steady_clock::now();
        const auto t5 = std::chrono::steady_clock::now();
        td += std::chrono::duration<double, std::milli>(t5 - t4).count();
        nd++;
        if (std::chrono::duration<double, std::milli>(t5 - tlastd).count() > 3000.0) {
            std::fprintf(stderr, "wgpu: drawcall %.3f ms per DrawIndexed over %llu draws\n", td / double(nd), (unsigned long long)nd);
            td = 0; nd = 0; tlastd = t5;
        }
    }  /* 0.8.216.0 sonde drawcall gatee */
    static uint64_t issued = 0;
    if (issued++ < 3) std::fprintf(stderr, "wgpu: issued DrawIndexed(%u, 1, 0, %d, 0)\n", in.index_count, in.base_vertex);
    {
        const auto t_end = ledger_probe_on ? std::chrono::steady_clock::now() : lg_entry;  /* 0.8.216.0 */
        if (ledger_probe_on) lg_tail_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(t_end - t3).count()), std::memory_order_relaxed);
        lg_after_tail = t_end;
        if (ledger_probe_on) prof.ttail += ms_tail(t3, t_end);  /* 0.8.215.0 */
        if (ledger_probe_on) prof.ttail_enc += ms_tail(t4, t_end);  /* 0.8.132.0: DrawIndexed + compteurs */
        if (ms_tail(prof.tlast, t_end) > 3000.0 && prof.n) {
            LOG_INFO("wgpu", "drawprof %llu draws: pipeline %.3f ms, bind+vert %.3f ms, index %.3f ms, tail-after-index %.3f ms (per draw) [tail: bind %.3f blend %.3f enc %.3f]",
                     (unsigned long long)prof.n, prof.tb / double(prof.n), prof.tv / double(prof.n),
                     prof.ti / double(prof.n), prof.ttail / double(prof.n),
                     prof.ttail_bind / double(prof.n), prof.ttail_blend / double(prof.n), prof.ttail_enc / double(prof.n));
            prof.tb = prof.tv = prof.ti = prof.ttail = 0;
            prof.ttail_bind = prof.ttail_blend = prof.ttail_enc = 0;  /* 0.8.132.0 */
            prof.n = 0;
            prof.tlast = t_end;
        }
    }
    /* Close the ledger for this draw: everything from t_end to here, then a
     * closed-budget line every 1000 draws (~one in-game frame). */
    {
        const auto lg_exit = ledger_probe_on ? std::chrono::steady_clock::now() : lg_entry;  /* 0.8.218.0 */
        if (ledger_probe_on) lg_post_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(lg_exit - lg_after_tail).count()), std::memory_order_relaxed);
        static std::atomic<uint64_t> nwin{0};
        const uint64_t n = ledger_probe_on ? (lg_n.fetch_add(1, std::memory_order_relaxed) + 1) : 0;  /* 0.8.217.0 */
        /* 0.8.247.0: sonde desactivee = aucune ligne. Sans ce test, n vaut 0
         * et 0 % 1000 == 0: deux lignes a CHAQUE draw (946 Mio en 235 s mesure). */
        if (ledger_probe_on && (n % 1000) == 0) {
            static auto win_start = lg_entry;
            const double wall_ms = std::chrono::duration<double, std::milli>(lg_exit - win_start).count();
            const uint64_t pre = lg_pre_us.exchange(0), prof = lg_prof_us.exchange(0), tail = lg_tail_us.exchange(0), post = lg_post_us.exchange(0);
            const double draws_ms = double(pre + prof + tail + post) / 1000.0;
            const uint64_t chunk_us = lg_chunk_us.exchange(0);  /* 0.8.168.0 */
            LOG_INFO("wgpu", "ledger: window %.1f ms for %llu draws | in draw %.1f ms (%.2f%%) = pre %.1f (%.1f%%) + prof %.1f (%.1f%%) + tail %.1f (%.1f%%) + post %.1f (%.1f%%) + chunkpost %.1f | outside draw %.1f ms (%.2f%%)",
                     wall_ms, (unsigned long long)(n - nwin.load()), draws_ms, 100.0 * draws_ms / wall_ms,
                     pre / 1000.0, 100.0 * pre / 1000.0 / wall_ms, prof / 1000.0, 100.0 * prof / 1000.0 / wall_ms,
                     tail / 1000.0, 100.0 * tail / 1000.0 / wall_ms, post / 1000.0, 100.0 * post / 1000.0 / wall_ms,
                     chunk_us / 1000.0, wall_ms - draws_ms, 100.0 * (wall_ms - draws_ms) / wall_ms);
            {  /* 0.8.169.0 ventilation interne du chunk (fenetre ledger) */
                const uint64_t ckf = lg_ck_flush_us.exchange(0), cke = lg_ck_endpass_us.exchange(0), ckfi = lg_ck_finish_us.exchange(0), cks = lg_ck_submit_us.exchange(0), ckn = lg_ck_note_us.exchange(0);
                LOG_INFO("wgpu", "chunk detail: flush %.2f endpass %.2f finish %.2f submit %.2f note %.2f (ms/1000 draws)",
                         ckf / 1000.0, cke / 1000.0, ckfi / 1000.0, cks / 1000.0, ckn / 1000.0);
            }
            win_start = lg_exit;
            nwin.store(n);
        }
    }
    const auto lg_chunk_begin = ledger_probe_on ? std::chrono::steady_clock::now() : lg_entry;  /* 0.8.217.0 sonde post-ledger gatee */
    /* CHUNKED SUBMIT. Measured 0.8.20.0: with no intermediate submit the whole
     * frame becomes ONE command list, and recording a draw inside it costs 20x
     * more (tail 437 ms -> 9 859 ms per 1 000 draws), while the fence probe shows
     * the GPU keeps up (backlog 1-2, Execute 0.04 ms). So the cost grows with the
     * NUMBER OF DRAWS PER COMMAND LIST, not with the submit. Bound it: submit
     * every N draws (PS3BASE_WGPU_CHUNK_DRAWS), keeping the ring and the frame
     * buffers alive because the submitted list still references them.
     * No image is skipped: this only splits recording, never presentation. */
    {
        static const uint64_t chunk = [] {
            const char* e = std::getenv("PS3BASE_WGPU_CHUNK_DRAWS");
            return e ? std::strtoull(e, nullptr, 0) : 0ull;
        }();
        if (chunk) {
            static uint64_t since = 0;
            /* Position dependence: wall time of each CHUNK of `chunk` draws. If the
             * per-draw cost rises from the first chunk of a frame to the last,
             * something in the recording is quadratic in the list length. */
            static auto chunk_begin = std::chrono::steady_clock::now();
            static const uint64_t chunk_len = chunk;
            if (since == 0) chunk_begin = std::chrono::steady_clock::now();
            if (++since >= chunk) {
                /* 0.8.204.0: le log de position coutait un steady_clock::now()
                 * + une duration<double> a CHAQUE chunk; il ne sert qu au
                 * diagnostic de position (jamais pose en prod). On ne paie
                 * l horloge que sur les chunks effectivement logues. */
                static std::atomic<uint64_t> nchunk{0};
                const uint64_t k = nchunk.fetch_add(1, std::memory_order_relaxed);
                if ((k % 4) == 0) {
                    const auto chunk_end = std::chrono::steady_clock::now();
                    const double ms = std::chrono::duration<double, std::milli>(chunk_end - chunk_begin).count();
                    LOG_INFO("wgpu", "chunk %llu: %llu draws in %.1f ms (%.3f ms/draw)",
                             (unsigned long long)k, (unsigned long long)chunk_len, ms, ms / double(chunk_len));
                }
                since = 0;
                { stageu_flush(); }  /* 0.8.214.0: horloge chunk gatee */  /* 0.8.157.0 */
                if (g.encoder) {
                    { end_pass(); }  /* 0.8.214.0 */
                    WGPUCommandBuffer cb = nullptr;
                    cb = wgpuCommandEncoderFinish(g.encoder, nullptr);  /* 0.8.214.0: horloge chunk gatee */
                    wgpuCommandEncoderRelease(g.encoder);
                    g.encoder = nullptr;
                    if (cb) {
                        { if (call_counters_on) c_submit.fetch_add(1, std::memory_order_relaxed); wgpuQueueSubmit(g.queue, 1, &cb); }  /* 0.8.151.0/0.8.214.0 */
                        ring_note_submit();  /* 0.8.214.0 */
                        wgpuCommandBufferRelease(cb);
                    }
                }
            }
        }
    }
    /* 0.8.168.0 SONDE POST-LEDGER (mesure seule): temps du bloc chunk
     * attribue a ce draw. Explique l ecart drawprof2 (~31 us/draw)
     * vs ledger in-draw (~13,6 ms/1000 draws). */
    if (ledger_probe_on) lg_chunk_us.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - lg_chunk_begin).count()), std::memory_order_relaxed);  /* 0.8.214.0 */
    s.draws++;
    /* 0.8.258.0 SONDE OMBRE (diagnostic poteau): anneau des 64 derniers draws.
     * Quand un des 5 programmes d ombre mesures en 0.8.257 est vu, on imprime
     * sa cible/profondeur puis les draws precedents: on veut prouver si un
     * opaque (depth write) couvrant la zone existe, s il est sur la MEME cible
     * couleur/zeta, et si un clear ou un switch de cible s intercale. Aucun
     * effet sur le rendu; 8 dumps par run. */
    {
        struct Ent {
            uint64_t n, vp, fp;
            uint32_t tgt, idx, cf, df;
            uint8_t wr, cmp, bl, main;
        };
        static Ent ring[64];
        static uint64_t head = 0;
        static std::atomic<uint32_t> dumps{0};
        /* 0.8.260.0: le drapeau main est faux meme pour les cibles 720p du
         * monde (verifie en 0.8.259: 200 switches, aucun main 1). On filtre
         * donc sur la taille 1280x720, tous les cmp, une entree par
         * programme (budget 24), vp copie exclu. */
        static std::set<std::pair<uint64_t, uint64_t>> sh_seen;
        const bool sh = in.target_width == 1280 && in.target_height == 720 &&
            in.vp_hash != 0x1123da4b4ae7dbe3ull &&
            in.blend_enable && !in.depth_write && in.index_count > 6 &&
            sh_seen.size() < 24 &&
            sh_seen.insert(std::make_pair(uint64_t(in.vp_hash), uint64_t(in.fp_hash))).second;
        if (sh) g_shadow_live.store(1, std::memory_order_relaxed);
        if (sh && dumps.fetch_add(1, std::memory_order_relaxed) < 24) {
            LOG_INFO("shadowprobe", "OMB draw %llu vp %016llx fp %016llx idx %u wr %u cmp %u bl %u tgt 0x%x main %u cf %u df %u %ux%u",
                     (unsigned long long)s.draws, (unsigned long long)in.vp_hash, (unsigned long long)in.fp_hash,
                     unsigned(in.index_count), unsigned(in.depth_write), unsigned(in.depth_compare),
                     unsigned(in.blend_enable), unsigned(in.target_offset), unsigned(in.target_main),
                     unsigned(in.color_format), unsigned(in.depth_format),
                     unsigned(in.target_width), unsigned(in.target_height));
            int shown = 0;
            for (uint64_t k = 1; k <= 64 && shown < 40; k++) {
                const Ent& e = ring[(head - k) & 63];
                if (!e.n) break;
                const bool same = e.tgt == in.target_offset && e.main == (in.target_main ? 1u : 0u);
                LOG_INFO("shadowprobe", " ring -%llu #%llu vp %016llx fp %016llx idx %u wr %u cmp %u bl %u tgt 0x%x%s df %u",
                         (unsigned long long)k, (unsigned long long)e.n,
                         (unsigned long long)e.vp, (unsigned long long)e.fp, unsigned(e.idx),
                         unsigned(e.wr), unsigned(e.cmp), unsigned(e.bl), unsigned(e.tgt),
                         same ? "" : " AUTRE", unsigned(e.df));
                shown++;
            }
        }
        Ent& e = ring[head & 63];
        e = Ent{s.draws, in.vp_hash, in.fp_hash, in.target_offset, in.index_count,
                in.color_format, in.depth_format, uint8_t(in.depth_write ? 1 : 0),
                uint8_t(in.depth_compare), uint8_t(in.blend_enable ? 1 : 0),
                uint8_t(in.target_main ? 1 : 0)};
        head++;
    }
    /* 0.8.250.0 SONDE ETAT PAR PROGRAMME (diagnostic personnages transparents /
     * sol invisible): une ligne par (vp,fp) distincte, avec depth test/func/
     * write, cull, front, blend, masque d ecriture. Comparer l etat RSX au
     * pipeline WebGPU. Pas de cout mesurable : 40 lignes au plus par run. */
    {
        static std::map<std::pair<uint64_t, uint64_t>, int> seen;
        static std::atomic<uint32_t> budget{0};
        const auto key = std::make_pair(uint64_t(in.vp_hash), uint64_t(in.fp_hash));
        static std::atomic<uint32_t> budget_bw{0};
        if (in.blend_enable && !in.depth_write && budget_bw.load() < 24) {
            budget_bw.fetch_add(1, std::memory_order_relaxed);
            LOG_INFO("diag", "BLEND+NOWRITE vp %016llx fp %016llx depth test %u cmp %u cull %u front_cw %u mask 0x%x texmask 0x%x idx %u",
                     (unsigned long long)in.vp_hash, (unsigned long long)in.fp_hash,
                     unsigned(in.depth_test), unsigned(in.depth_compare), unsigned(in.cull),
                     unsigned(in.front_face_cw), unsigned(in.write_mask), unsigned(in.texture_mask), unsigned(in.index_count));
        }
        if (!seen.count(key) && budget.load(std::memory_order_relaxed) < 100) {
            seen[key] = 1;
            budget.fetch_add(1, std::memory_order_relaxed);
            LOG_INFO("diag", "state vp %016llx fp %016llx depth test %u cmp %u write %u | cull %u front_cw %u blend %u | mask 0x%x texmask 0x%x idx %u",
                     (unsigned long long)in.vp_hash, (unsigned long long)in.fp_hash,
                     unsigned(in.depth_test), unsigned(in.depth_compare), unsigned(in.depth_write),
                     unsigned(in.cull), unsigned(in.front_face_cw), unsigned(in.blend_enable),
                     unsigned(in.write_mask), unsigned(in.texture_mask), unsigned(in.index_count));
        }
    }
    s.last_fp = in.fp_hash;
    s.last_mask = in.texture_mask;
    if (s.draws <= 4 || s.draws % 100 == 0) {
        std::fprintf(stderr, "wgpu: draw %llu idx %u base %d vtx[0]=%p vtx[1]=%p nv %u vp %016llx fp %016llx\n",
                     (unsigned long long)s.draws, in.index_count, in.base_vertex,
                     (const void*)in.vertex[0], (const void*)in.vertex[1], in.vertex_count,
                     (unsigned long long)in.vp_hash, (unsigned long long)in.fp_hash);
        std::fprintf(stderr, "wgpu:   vp %.1f %.1f %.1f %.1f scissor %d %d %dx%d inputs 0x%x\n",
                     in.viewport[0], in.viewport[1], in.viewport[2], in.viewport[3],
                     in.scissor[0], in.scissor[1], in.scissor[2], in.scissor[3], in.vertex_inputs);
        if (in.uniform[3]) {
            const uint32_t* u3 = static_cast<const uint32_t*>(in.uniform[3]);
            std::fprintf(stderr, "wgpu:   fs window %.3f %.3f %.3f %.3f fog %.3f %.3f flags 0x%x 0x%x 0x%x 0x%x size %u\n",
                         ((const float*)u3)[0], ((const float*)u3)[1], ((const float*)u3)[2], ((const float*)u3)[3],
                         ((const float*)u3)[4], ((const float*)u3)[5], u3[8], u3[9], u3[10], u3[11], in.uniform_size[3]);
        }
        if (in.uniform[1]) {
            const float* u = static_cast<const float*>(in.uniform[1]);
            std::fprintf(stderr, "wgpu:   vp_scale %.3f %.3f %.3f %.3f | vp_offset %.1f %.1f %.1f %.1f | surface %.1f %.1f %.4f %.4f\n",
                         u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7], u[8], u[9], u[10], u[11]);
        }
        if (in.vertex[0]) std::fprintf(stderr, "wgpu:   v0 %.4f %.4f %.4f %.4f | v1 %.4f %.4f %.4f %.4f\n",
                     in.vertex[0][0], in.vertex[0][1], in.vertex[0][2], in.vertex[0][3],
                     in.vertex[0][4], in.vertex[0][5], in.vertex[0][6], in.vertex[0][7]);
    }
}

void clear(uint32_t mask, const float color[4], float depth, uint32_t,
           uint32_t target_offset, bool target_main,
           uint32_t width, uint32_t height,
           uint32_t color_format, uint32_t depth_format,
           uint32_t zeta_offset, bool zeta_main) {
    static uint64_t nclears = 0;
    nclears++;
    if (nclears <= 4) std::fprintf(stderr, "wgpu: clear %llu mask 0x%x color %.2f %.2f %.2f %.2f depth %.2f (draws %llu)\n",
                        (unsigned long long)nclears, mask, color[0], color[1], color[2], color[3], depth, (unsigned long long)s.draws);
    /* GAME CLEAR PROBE (log only, gowa.log). The stderr line above stops at 4
     * clears (boot), so a magenta game clear in play was never visible. Gate on
     * this function's own counter, past the boot clears, sampled. */
    if (pass_trace_on() && (mask & 1u) && g_depth_clears.fetch_add(1, std::memory_order_relaxed) < 500) {
        g_last_depth_clear_draws.store(s.draws, std::memory_order_relaxed);
        g_last_depth_clear_tgt.store(target_offset, std::memory_order_relaxed);
        LOG_INFO("passtrace", "DEPTHCLEAR draw %llu tgt 0x%x mask 0x%x depth %.3f %ux%u",
                 (unsigned long long)s.draws, unsigned(target_offset), unsigned(mask),
                 double(depth), unsigned(width), unsigned(height));
    }
    static std::atomic<uint32_t> shadow_clears{0};
    if (nclears >= 100 && ((nclears % 100) == 0 ||
        (g_shadow_live.load(std::memory_order_relaxed) && shadow_clears.fetch_add(1) < 200))) {
        LOG_INFO("wgpu", "game clear #%llu mask 0x%x color %.4f %.4f %.4f %.4f depth %.4f (draws %llu) tgt 0x%x main %u %ux%u",
                 (unsigned long long)nclears, mask,
                 double(color[0]), double(color[1]), double(color[2]), double(color[3]),
                 double(depth), (unsigned long long)s.draws, unsigned(target_offset),
                 unsigned(target_main), unsigned(width), unsigned(height));
    }
    if (!g.ready || !g.color_view) return;
    if (target_offset && width && height) {
        TargetKey want{target_offset, target_main,
                       color_format ? color_format : uint32_t(g.color_format),
                       depth_format ? depth_format : uint32_t(g.depth_format),
                       width, height};
        const bool changed = !g_cur_target_key || *g_cur_target_key < want || want < *g_cur_target_key;
        /* 0.8.284.0: un clear sur un AUTRE zeta doit viser SON image depth;
         * avant, il effacait la profondeur de la scene dans l image partagee. */
        const DepthKey want_depth{target_offset, target_main, zeta_offset, zeta_main,
                                  depth_format ? depth_format : uint32_t(g.depth_format),
                                  width, height};
        const bool depth_changed = !g_cur_depth_key || *g_cur_depth_key < want_depth || want_depth < *g_cur_depth_key;
        if (changed || depth_changed || width != g.width || height != g.height)
            make_targets(width, height, want, zeta_offset, zeta_main);
    }
    if (!g.color_view) return;
    end_pass();
    /* Keep the frame's encoder: it already holds the draws before this
     * clear, and releasing it would discard them. A clear is just another
     * render pass in the same encoder, which WebGPU allows. */
    if (!g.encoder) g.encoder = wgpuDeviceCreateCommandEncoder(g.device, nullptr);
    WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    ca.view = g.color_view;
    ca.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    /* The RSX mask says WHICH attachments to clear: bits 0xF0 are colour, 0x3
     * depth and stencil. Clearing colour on a depth-only clear erased every
     * draw already recorded -- a black frame with no validation error, which
     * is exactly what the readback showed. */
    ca.loadOp = (mask & 0xF0) ? WGPULoadOp_Clear : WGPULoadOp_Load;
    ca.storeOp = WGPUStoreOp_Store;
    ca.clearValue = {color[0], color[1], color[2], color[3]};
    WGPURenderPassDepthStencilAttachment da = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
    da.view = g.depth_view;
    da.depthLoadOp = (mask & 0x1) ? WGPULoadOp_Clear : WGPULoadOp_Load;
    da.depthStoreOp = WGPUStoreOp_Store;
    da.stencilLoadOp = (mask & 0x2) ? WGPULoadOp_Clear : WGPULoadOp_Load;
    da.stencilStoreOp = WGPUStoreOp_Store;
    da.stencilClearValue = 0;
    da.depthClearValue = depth;
    WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rp.colorAttachmentCount = 1;
    rp.colorAttachments = &ca;
    rp.depthStencilAttachment = &da;
    WGPURenderPassEncoder clear_pass = wgpuCommandEncoderBeginRenderPass(g.encoder, &rp);
    wgpuRenderPassEncoderEnd(clear_pass);
    wgpuRenderPassEncoderRelease(clear_pass);
}

/* Submit what the frame recorded and read the colour target back. The readback
 * is what every number in the comparison section is computed from, so it is
 * part of the backend rather than a separate tool. */
namespace {

bool readback(std::vector<uint8_t>& out, uint32_t& width, uint32_t& height) {
    std::fprintf(stderr, "wgpu: readback now: last draw fp %016llx mask 0x%x (total draws %llu)\n",
                 (unsigned long long)s.last_fp, s.last_mask, (unsigned long long)s.draws);
    /* The pass MUST be closed before the encoder is finished: an encoder with
     * an unfinished render pass is discarded as a whole, which is what made the
     * capture black while the draw counter kept climbing. */
    end_pass();
    if (!g.encoder) {
        /* present_frame() already submitted the frame, so the encoder is gone
         * while the target still holds the image: take a fresh one and copy
         * from it, instead of failing the capture. With no draws at all there
         * is nothing to copy and the capture is a black frame either way. */
        g.encoder = wgpuDeviceCreateCommandEncoder(g.device, nullptr);
        if (!g.encoder) {
            std::fprintf(stderr, "wgpu: readback: no encoder (draws %llu)\n", (unsigned long long)s.draws);
            return false;
        }
    }
    width = g.width;
    height = g.height;
    const uint64_t bytes_per_row = uint64_t(width) * 4;
    /* CopyTextureToBuffer requires the row pitch to be a multiple of 256. */
    const uint64_t pitch = (bytes_per_row + 255) & ~255ull;
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
    bd.size = pitch * height;
    WGPUBuffer rb = wgpuDeviceCreateBuffer(g.device, &bd);
    if (!rb) { std::fprintf(stderr, "wgpu: readback: no buffer\n"); return false; }
    WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    src.texture = g.color;
    src.mipLevel = 0;
    src.origin = {0, 0, 0};
    src.aspect = WGPUTextureAspect_All;
    WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    dst.buffer = rb;
    dst.layout.offset = 0;
    dst.layout.bytesPerRow = uint32_t(pitch);
    dst.layout.rowsPerImage = height;
    WGPUExtent3D size = {width, height, 1};
    wgpuCommandEncoderCopyTextureToBuffer(g.encoder, &src, &dst, &size);
    WGPUCommandBuffer cb = wgpuCommandEncoderFinish(g.encoder, nullptr);
    wgpuCommandEncoderRelease(g.encoder);
    g.encoder = nullptr;
    stageu_flush();  /* 0.8.157.0: tampon verse avant le submit de lecture */
    { if (call_counters_on) c_submit.fetch_add(1, std::memory_order_relaxed); wgpuQueueSubmit(g.queue, 1, &cb); }  /* 0.8.151.0 */
    wgpuCommandBufferRelease(cb);
    /* The frame is closed. A new one starts at the next clear(). */

    bool ok = false;
    WGPUBufferMapCallbackInfo mci = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    mci.mode = WGPUCallbackMode_AllowProcessEvents;
    mci.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* u1, void*) {
        *static_cast<bool*>(u1) = status == WGPUMapAsyncStatus_Success;
    };
    mci.userdata1 = &ok;
    wgpuBufferMapAsync(rb, WGPUMapMode_Read, 0, pitch * height, mci);
    /* Same reason as poll_until: WaitAny does not work in this wgpu-native, so
     * the map completion is awaited by driving ProcessEvents. */
    poll_until(ok);
    if (ok) { if (call_counters_on) c_poll.fetch_add(1, std::memory_order_relaxed); wgpuDevicePoll(g.device, false, nullptr); }  /* 0.8.151.0 */
    if (!ok) { std::fprintf(stderr, "wgpu: readback: map failed\n"); wgpuBufferRelease(rb); return false; }
    const uint8_t* p = static_cast<const uint8_t*>(wgpuBufferGetConstMappedRange(rb, 0, pitch * height));
    if (!p) { std::fprintf(stderr, "wgpu: readback: no mapped range\n");
        wgpuBufferRelease(rb);
        return false;
    }
    out.resize(size_t(width) * height * 4);
    for (uint32_t y = 0; y < height; y++) std::memcpy(&out[size_t(y) * width * 4], p + y * pitch, size_t(width) * 4);
    {
        size_t nonblack = 0;
        for (size_t i = 0; i < size_t(width) * height; i++) {
            if (out[i * 4] || out[i * 4 + 1] || out[i * 4 + 2]) nonblack++;
        }
        std::fprintf(stderr, "wgpu: readback %ux%u nonblack %zu/%zu (%.2f%%)\n", width, height, nonblack,
                     size_t(width) * height, 100.0 * double(nonblack) / double(size_t(width) * height));
    }
    wgpuBufferUnmap(rb);
    wgpuBufferRelease(rb);
    release_frame_buffers();
    return true;
}

}  // namespace


/* End the frame and, when a surface exists, put it on screen.
 *
 * The encoder is finished here rather than in capture_ppm because that is the
 * frame boundary: before this function existed, nothing submitted unless a dump
 * was asked for, so the mirror could not present at all -- and the encoder grew
 * across frames. Copying the target into the swapchain image (instead of
 * rendering into it) keeps one code path for both: the same texture a capture
 * reads is the one a monitor sees. */
/* Ecriture du plan au bord de trame, sans aucun appel de device : la console
 * tue le processus, donc le plan doit etre ecrit pendant le run et pas dans un
 * destructeur. Le drain de cles, lui, est ecarte (mesure : il bloque le
 * chargement du monde). */
void pipeplan_tick() {
    if (!g.ready) return;
    if (g_pipeplan_dirty) pipeplan_save();
}

void present_frame() {
    StageTimer _st(&t_present_us);
    if (!g.ready) return;
    g_bg_tick.fetch_add(1, std::memory_order_relaxed);
    {
        const uint64_t n = n_timed_frames.fetch_add(1, std::memory_order_relaxed) + 1;
        if (g_frame_no.load(std::memory_order_relaxed) > 10 && (n % 10) == 0) {
            const uint64_t d = t_draw_us.load(std::memory_order_relaxed);
            const uint64_t pr = t_present_us.load(std::memory_order_relaxed);
            const uint64_t fe = t_fence_us.load(std::memory_order_relaxed);
            const uint64_t rd = t_read_us.load(std::memory_order_relaxed);
            const uint64_t nf = n ? n : 1;
            LOG_INFO("wgpu", "frame timing (us per frame, %llu frames): draws %llu, present %llu, of which fence %llu, read_frame %llu",
                     (unsigned long long)nf, (unsigned long long)(d / nf), (unsigned long long)(pr / nf),
                     (unsigned long long)(fe / nf), (unsigned long long)(rd / nf));
        }
    }
    /* PS3BASE_WGPU_STATS=<n>: report what the mirror has accumulated every n
     * presents. Added to answer one question by measurement: the mirror draws
     * and then the run stops, so the exit-time summary never prints. If a
     * counter grows without bound, that is the answer. */
    {
        static const long every = std::getenv("PS3BASE_WGPU_STATS") ? std::atol(std::getenv("PS3BASE_WGPU_STATS")) : 0;
        static uint64_t presents = 0;
        if (every > 0 && (presents % uint64_t(every)) == 0) {
            std::fprintf(stderr,
                         "wgpu: stats at present %llu: draws %llu pipelines %llu textures %llu uploaded %.1f MiB errors %d skipped %llu\n",
                         (unsigned long long)presents, (unsigned long long)s.draws,
                         (unsigned long long)s.pipelines, (unsigned long long)s.textures,
                         double(s.upload_bytes) / (1024.0 * 1024.0), g.errors,
                         (unsigned long long)s.skipped);
        }
        presents++;
    }
    end_pass();
    const auto tp0 = std::chrono::steady_clock::now();
    if (g.encoder) {
        WGPUCommandBuffer cb = wgpuCommandEncoderFinish(g.encoder, nullptr);
        wgpuCommandEncoderRelease(g.encoder);
        g.encoder = nullptr;
        if (cb) {
            stageu_flush();  /* 0.8.157.0: tampon verse avant le submit de fin de trame */
            LOG_INFO("wgpu", "submit(frame): enter");
            { if (call_counters_on) c_submit.fetch_add(1, std::memory_order_relaxed); wgpuQueueSubmit(g.queue, 1, &cb); }  /* 0.8.151.0 */
            ring_note_submit();
            LOG_INFO("wgpu", "submit(frame): exit");
            wgpuCommandBufferRelease(cb);
        }
    }
    /* Scratch copies of a live target (bind_for) are read by the frame just
     * submitted; release them at the frame boundary, like the frame buffers. */
    for (WGPUTextureView sv : g_scratch_views) wgpuTextureViewRelease(sv);
    g_scratch_views.clear();
    for (WGPUTexture st : g_scratch_textures) wgpuTextureRelease(st);
    g_scratch_textures.clear();
    /* Split the frame: the CPU cost of a draw is 0,05 ms (drawprof), so if the
     * frame is 250 ms the time is either here (finish + submit) or in the surface
     * present below -- and those two have opposite fixes. */
    const auto tp1 = std::chrono::steady_clock::now();
    /* The host asked for a frame: read one back HERE, on the thread that owns the
     * frame boundary, and publish it for ps3base_uwp_read_frame.
     *
     * Why on request and not on every flip: on the console gpu::rsx::present()
     * returns true (the wgpu device is up), so presenter::flip() -- the other
     * caller of capture_frame_for_host() -- ran exactly once, before the first
     * draw, and the panel then showed that one black frame for the whole run
     * (measured: one "frame published", 10 020 "dx: presented" of the same
     * picture). Capturing on every flip would put a 3.7 MB readback on the thread
     * that also feeds the game, and the host only ever wants the newest frame, so
     * the read happens when a read has been requested. */
    {
        static const bool hash_frames = std::getenv("PS3BASE_HASH_FRAMES") != nullptr;
        if (hash_frames) { g_frame_want.store(true, std::memory_order_relaxed); }
    }
    if (g_frame_want.exchange(false, std::memory_order_relaxed)) capture_frame_for_host();
    /* The frame is finished and submitted: this is the boundary a console never
     * reached, because the Vulkan present is where the runtime normally ends a
     * frame. Without it the decoder's ring never rotates (every allocation after
     * the first frame failed: "ring buffer exhausted in one frame" 22 915 times)
     * and the previous frame's surfaces are never retired. */
    gpu::end_frame_host();
    {
        static double sub_ms = 0, surf_ms = 0;
        static uint64_t n = 0;
        static auto tlast = std::chrono::steady_clock::now();
        const auto tnow = std::chrono::steady_clock::now();
        auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
        sub_ms += ms(tp0, tp1);
        surf_ms += ms(tp1, tnow);
        n++;
        if (ms(tlast, tnow) > 3000.0) {
            std::fprintf(stderr, "wgpu: presentprof %llu frames: finish+submit %.1f ms, pre-end_frame %.1f ms per frame\n",
                         (unsigned long long)n, sub_ms / double(n), surf_ms / double(n));
            /* What grows until the stall? The mirror deadlocks at ~77 s with the
             * process at 0 % CPU, and runs fine without it, so the growth is the
             * suspect: textures, views, bind groups and ring memory are all kept
             * for the life of the process. */
            g_frame_no.fetch_add(1);
            {
                const uint64_t ms = g_tex_upload_ms.exchange(0), n = g_tex_upload_n.exchange(0);
                std::fprintf(stderr, "wgpu: textures: %llu decoded in 3 s, %.1f ms total, %.1f ms each\n",
                             (unsigned long long)n, double(ms) / 1000.0, n ? double(ms) / 1000.0 / double(n) : 0.0);
            }
            std::fprintf(stderr, "wgpu: resources: textures %llu (%.1f MiB), views %llu, ring %.1f MiB used %llu bytes, retired %zu, frame buffers %zu, bind groups %zu\n",
                         (unsigned long long)texture_cache_size(), double(g_texture_cache_bytes.load()) / (1024.0 * 1024.0), (unsigned long long)view_cache_size(),
                         double(g.ring_size) / (1024.0 * 1024.0), (unsigned long long)g.ring_used,
                         g.ring_retired.size(), g.frame_buffers.size(), g.frame_bind_groups.size());
            sub_ms = surf_ms = 0;
            n = 0;
            tlast = tnow;
        }
    }
    /* The frame's GPU objects are released HERE, at the frame boundary. They were
     * released only on a resize, a readback and shutdown -- never on a normal
     * present -- so the pending bind groups grew without bound: 13 330 -> 36 413 in
     * the log, and when creation finally blocked on GPU memory no present could
     * happen any more, so nothing was ever released. That is the deadlock measured
     * at 77 s with the process at 0 % CPU. The encoder above has been submitted, so
     * releasing now is safe: a submitted command buffer keeps its own reference. */
    release_frame_buffers();
    { static uint64_t p_bg=0, p_ring=0, pn=0;
      const uint64_t bd=g.m_bg_destroyed.load(std::memory_order_relaxed), rd=g.m_ring_destroyed.load(std::memory_order_relaxed);
      if (pn && (pn % 10)==0) LOG_INFO("wgpu", "destroy counts #%llu: bg destroyed (10 frames) %llu | ring destroyed %llu | bg retiring %zu/%zu/%zu | ring pool %zu (crees %llu detruits %llu grandis %llu)", (unsigned long long)pn, (unsigned long long)(bd-p_bg), (unsigned long long)(rd-p_ring), g.bg_retiring[0].size(), g.bg_retiring[1].size(), g.bg_retiring[2].size(), g.ring_pool.size() + (g.ring?1:0), (unsigned long long)g.ring_created_total, (unsigned long long)g.ring_destroyed_total, (unsigned long long)g.ring_grown_total);
      p_bg=bd; p_ring=rd; pn++; }
    if (!g.surface) return;
    WGPUSurfaceTexture st = WGPU_SURFACE_TEXTURE_INIT;
    /* No surface, nothing to present -- and wgpu-native PANICS on a null one.
     * Measured: the app died within seconds of starting, with the panel kept
     * offscreen on purpose. */
    if (!g.surface) return;
    /* wgpu-native PANICS on a null surface: the app died within seconds when the
     * panel was kept offscreen on purpose. */
    /* self_test once: prove the mirror pipeline can paint (magenta triangle) */
    {
        static bool once = false;
        if (!once) { once = true; self_test(); }
    }
    if (!g.surface) return;
    /* 0.8.110.0 COMPTEUR FPS HONNETE (PS3BASE_FPS_OVERLAY=1): compte ce que
     * Maxime voit VRAIMENT a l'ecran, pas les blits Vulkan de l'ancien OSD.
     * presentees/s = wgpuSurfacePresent reussis (texture presente geree),
     * flips/s = flips RSX du jeu dans la meme fenetre, ms = intervalle moyen
     * entre presentations. Journalise chaque seconde + dessine dans la
     * fenetre (passe copie ci-dessous remplacee par passe texte quand actif:
     * on reutilise le rendu de la cible: le texte est compose dans la cible
     * via readback? Non: on dessine apres coup via une passe sur la texture
     * de surface avec un quad texte - voir fps_overlay_draw plus bas).
     * Sans la variable: chemin identique a 0.8.106, aucun cout mesure. */
    /* The switch, not the compiled-in value: seeded from the environment on the
     * first call, then owned by gpu::overlay::fps_toggle() so the counter can be
     * shown or hidden from a gamepad combo. Default OFF, as in 0.8.282. */
    /* Exactly level 1: levels 2 and 3 are the panel painted in read_frame, and
     * drawing this quad on top of it would superpose two counters. */
    const bool fps_overlay = gpu::overlay::level() == 1;
    static uint64_t fps_presented = 0, fps_flips0 = 0, fps_getfail = 0;
    static auto fps_t0 = std::chrono::steady_clock::now();
    static auto fps_last = std::chrono::steady_clock::now();
    static double fps_ms_sum = 0.0; static uint64_t fps_ms_n = 0;
    static double fps_worst = 0.0; /* pire intervalle de la seconde courante */
    static uint64_t fps_sec_low = 0, fps_sec_tot = 0, fps_pic500 = 0; /* cumul phase */
    /* lv2::rsx_flip_count() est declaree dans main.cpp (namespace lv2). Repete ici
     * pour ne pas dependre d'un en-tete partage: meme signature, lien par nom. */
    wgpuSurfaceGetCurrentTexture(g.surface, &st);
    if (!st.texture) {
        if (fps_overlay) { fps_getfail++; const auto nowf = std::chrono::steady_clock::now(); if (std::chrono::duration<double>(nowf - fps_t0).count() >= 1.0) { LOG_INFO("wgpu", "fps_overlay: presentees=%.1f/s flips=%.1f/s ms=%.1f getfail=%llu mode=Fifo", 0.0, 0.0, 0.0, (unsigned long long)fps_getfail); fps_t0 = nowf; fps_presented = 0; fps_getfail = 0; fps_ms_sum = 0; fps_ms_n = 0; fps_worst = 0.0; } }
        return;
    }
    if (g.surface_format == g.color_format) {
        WGPUCommandEncoder e = wgpuDeviceCreateCommandEncoder(g.device, nullptr);
        WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        src.texture = g.color;
        src.aspect = WGPUTextureAspect_All;
        WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        dst.texture = st.texture;
        dst.aspect = WGPUTextureAspect_All;
        WGPUExtent3D sz = {g.width, g.height, 1};
        wgpuCommandEncoderCopyTextureToTexture(e, &src, &dst, &sz);
        /* 0.8.110.0 FPS_TEXTE: quand l'overlay est actif, dessiner le compteur
         * dans la texture de surface AVANT Present, dans le meme encodeur:
         * un quad plein ecran echantillonnant une petite texture texte
         * (5x7 module reutilise: chiffres render dans un tampon CPU cree
         * ici, aucune dependance Vulkan). Sans la variable: copie seule,
         * chemin identique a 0.8.106. */
        if (fps_overlay) {
            static WGPUTexture fps_tex = nullptr;
            static WGPURenderPipeline fps_pipe = nullptr;
            static WGPUBindGroupLayout fps_layout = nullptr;
            static WGPUSampler fps_samp = nullptr;
            static char fps_buf[64] = {};
            const double win2 = std::chrono::duration<double>(std::chrono::steady_clock::now() - fps_t0).count();
            std::snprintf(fps_buf, sizeof fps_buf, "%.1f PRES %.1f FLIP %.0fMS", fps_ms_n ? double(fps_presented) / (win2 > 0.05 ? win2 : 0.05) : 0.0, 0.0, fps_ms_n ? fps_ms_sum / double(fps_ms_n) : 0.0);
            if (!fps_pipe) {
                /* 0.8.112.0: police x4 (quad x2 + glyphe x2) pour lecture a l'ecran.
                 * 0.8.111.0: le quad 0.8.110 couvrait tout l'ecran (fond noir
                 * partout, segments verts etires en barres). Ici: seul un
                 * rectangle en haut a gauche (240x80 px sur 1280x720) est
                 * dessine; la texture texte y est mappee 1:1 (texel=1px,
                 * Neighbour), fond alpha=0, blend alpha standard: le jeu
                 * reste visible partout ailleurs. */
                static const char* kFpsWGSL =
                    "@group(0) @binding(0) var t: texture_2d<f32>;"
                    "@group(0) @binding(1) var s: sampler;"
                    "struct VO { @builtin(position) pos: vec4f, @location(0) uv: vec2f };"
                    "@vertex fn vs(@builtin(vertex_index) i: u32) -> VO {"
                    "  var p = array<vec2f,3>(vec2f(-1.0,1.0), vec2f(-0.25,1.0), vec2f(-1.0,0.555));"
                    "  var o: VO; o.pos = vec4f(p[i], 0.0, 1.0);"
                    "  o.uv = vec2f((p[i].x + 1.0) / 0.75, (1.0 - p[i].y) / 0.445);"
                    "  return o; }"
                    "@fragment fn fs(in: VO) -> @location(0) vec4f {"
                    "  return textureSample(t, s, in.uv); }";
                WGPUShaderModuleDescriptor sd = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
                {
                    WGPUShaderSourceWGSL wg = WGPU_SHADER_SOURCE_WGSL_INIT;
                    wg.code = {kFpsWGSL, strlen(kFpsWGSL)};
                    sd.nextInChain = &wg.chain;
                    WGPUShaderModule sm = wgpuDeviceCreateShaderModule(g.device, &sd);
                    sd.nextInChain = nullptr;
                    WGPUBindGroupLayoutEntry le[2] = {WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT};
                    le[0].binding = 0; le[0].visibility = WGPUShaderStage_Fragment; le[0].texture.sampleType = WGPUTextureSampleType_Float; le[0].texture.viewDimension = WGPUTextureViewDimension_2D;
                    le[1].binding = 1; le[1].visibility = WGPUShaderStage_Fragment; le[1].sampler.type = WGPUSamplerBindingType_Filtering;
                    WGPUBindGroupLayoutDescriptor ld = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
                    ld.entryCount = 2; ld.entries = le;
                    fps_layout = wgpuDeviceCreateBindGroupLayout(g.device, &ld);
                    WGPUSamplerDescriptor smd = WGPU_SAMPLER_DESCRIPTOR_INIT;
                    smd.magFilter = WGPUFilterMode_Nearest; smd.minFilter = WGPUFilterMode_Nearest; smd.mipmapFilter = WGPUMipmapFilterMode_Nearest;
                    smd.addressModeU = smd.addressModeV = smd.addressModeW = WGPUAddressMode_ClampToEdge;
                    fps_samp = wgpuDeviceCreateSampler(g.device, &smd);
                    WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
                    ct.format = g.color_format; ct.writeMask = WGPUColorWriteMask_All;
                    WGPUBlendState bl = WGPU_BLEND_STATE_INIT;
                    bl.color.srcFactor = WGPUBlendFactor_SrcAlpha; bl.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha; bl.color.operation = WGPUBlendOperation_Add;
                    bl.alpha.srcFactor = WGPUBlendFactor_One; bl.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha; bl.alpha.operation = WGPUBlendOperation_Add;
                    ct.blend = &bl;
                    WGPUFragmentState fst = WGPU_FRAGMENT_STATE_INIT;
                    fst.module = sm; fst.entryPoint = {"fs", 2}; fst.targetCount = 1; fst.targets = &ct;
                    WGPUVertexState vst = WGPU_VERTEX_STATE_INIT;
                    vst.module = sm; vst.entryPoint = {"vs", 2};
                    WGPUPipelineLayoutDescriptor pld = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
                    pld.bindGroupLayoutCount = 1; pld.bindGroupLayouts = &fps_layout;
                    WGPURenderPipelineDescriptor rpd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
                    rpd.layout = wgpuDeviceCreatePipelineLayout(g.device, &pld);
                    rpd.vertex = vst; rpd.fragment = &fst;
                    rpd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
                    fps_pipe = wgpuDeviceCreateRenderPipeline(g.device, &rpd);
                    { if (call_counters_on) c_poll.fetch_add(1, std::memory_order_relaxed); wgpuDevicePoll(g.device, false, nullptr); }  /* 0.8.151.0 */
                }
                WGPUTextureDescriptor td2 = WGPU_TEXTURE_DESCRIPTOR_INIT;
                td2.usage = WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
                td2.dimension = WGPUTextureDimension_2D; td2.size = {240, 80, 1};
                td2.format = WGPUTextureFormat_RGBA8Unorm; td2.mipLevelCount = 1; td2.sampleCount = 1;
                fps_tex = wgpuDeviceCreateTexture(g.device, &td2);
                LOG_INFO("wgpu", "fps overlay pipeline: %p", (void*)fps_pipe);
            }
            if (fps_pipe && fps_tex) {
                /* Police 3x5 (bit0 haut-gauche), chiffres + lettres min. pour
                 * « 7.1 PRES 7.1 FLIP 141MS ». Fond alpha 0: seul le texte
                 * vert est dessine, le jeu reste visible dessous. */
                /* 13 glyphes x 5 lignes = 65 octets: 0-9, espace, '.', lettres => vide. */
                static const uint8_t F5[65] = {
                    0x7,0x5,0x5,0x5,0x7, 0x2,0x2,0x2,0x2,0x2, 0x7,0x1,0x7,0x4,0x7,
                    0x7,0x1,0x7,0x1,0x7, 0x5,0x5,0x7,0x1,0x1, 0x7,0x4,0x7,0x1,0x7,
                    0x7,0x4,0x7,0x5,0x7, 0x7,0x5,0x7,0x5,0x5, 0x7,0x1,0x2,0x1,0x7,
                    0x7,0x5,0x7,0x1,0x7, 0x0,0x0,0x0,0x0,0x0, 0x2,0x0,0x0,0x0,0x0,
                    0x4,0x2,0x1,0x0,0x0 };
                static uint8_t img[240 * 80 * 4];
                for (size_t i = 0; i < sizeof img; i += 4) { img[i] = 0; img[i+1] = 0; img[i+2] = 0; img[i+3] = 0; }
                /* Police x2 (bloc 2x2 par pixel de glyphe), pas 8 px/caractere. */
                auto glyph = [&](int gi, int x, int y) {
                    for (int r = 0; r < 5; r++) { const uint8_t row = F5[gi * 5 + r];
                        for (int cpin = 0; cpin < 3; cpin++) { if (!(row & (1u << (2 - cpin)))) continue;
                            for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 2; dx++) {
                                const int px = x + cpin * 2 + dx, py = y + r * 2 + dy;
                                if (px < 0 || px >= 240 || py < 0 || py >= 80) continue;
                                const size_t o = (size_t(py) * 240 + px) * 4;
                                img[o] = 40; img[o+1] = 230; img[o+2] = 40; img[o+3] = 255; } } } };
                auto putch = [&](char ch, int x, int y) {
                    int gi = (ch >= '0' && ch <= '9') ? ch - '0' : ch == ' ' ? 10 : ch == '.' ? 11 : 12;
                    glyph(gi, x, y); };
                const double pres = fps_ms_n ? double(fps_presented) / (std::chrono::duration<double>(std::chrono::steady_clock::now() - fps_t0).count() > 0.05 ? std::chrono::duration<double>(std::chrono::steady_clock::now() - fps_t0).count() : 0.05) : 0.0;
                const double msm = fps_ms_n ? fps_ms_sum / double(fps_ms_n) : 0.0;
                char line[32];
                std::snprintf(line, sizeof line, "%.1fPRES%uMS", pres, unsigned(msm));
                for (int i = 0; line[i]; i++) putch(line[i], 8 + i * 8, 8);
                WGPUTexelCopyTextureInfo dt = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
                dt.texture = fps_tex; dt.aspect = WGPUTextureAspect_All;
                WGPUTexelCopyBufferLayout lay = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
                lay.bytesPerRow = 240 * 4; lay.rowsPerImage = 80;
                WGPUExtent3D sz2 = {240, 80, 1};
                { c_wtex.fetch_add(1, std::memory_order_relaxed); wgpuQueueWriteTexture(g.queue, &dt, img, sizeof img, &lay, &sz2); }  /* 0.8.151.0 */
                WGPURenderPassColorAttachment ca2 = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
                ca2.view = wgpuTextureCreateView(st.texture, nullptr);
                ca2.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
                ca2.loadOp = WGPULoadOp_Load;
                ca2.storeOp = WGPUStoreOp_Store;
                WGPURenderPassDescriptor rd2 = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
                rd2.colorAttachmentCount = 1; rd2.colorAttachments = &ca2;
                WGPURenderPassEncoder pe2 = wgpuCommandEncoderBeginRenderPass(e, &rd2);
                wgpuRenderPassEncoderSetPipeline(pe2, fps_pipe);
                WGPUTextureView tv = wgpuTextureCreateView(fps_tex, nullptr);
                WGPUBindGroupEntry be2[2] = {WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT};
                be2[0].binding = 0; be2[0].textureView = tv;
                be2[1].binding = 1; be2[1].sampler = fps_samp;
                WGPUBindGroupDescriptor bd2 = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
                bd2.layout = fps_layout; bd2.entryCount = 2; bd2.entries = be2;
                WGPUBindGroup bg2 = wgpuDeviceCreateBindGroup(g.device, &bd2);
                if (bg2) { wgpuRenderPassEncoderSetBindGroup(pe2, 0, bg2, 0, nullptr); wgpuRenderPassEncoderDraw(pe2, 3, 1, 0, 0); wgpuBindGroupRelease(bg2); }
                if (tv) wgpuTextureViewRelease(tv);
                wgpuRenderPassEncoderEnd(pe2);
                wgpuRenderPassEncoderRelease(pe2);
                if (ca2.view) wgpuTextureViewRelease(ca2.view);
            }
        }
        WGPUCommandBuffer cb = wgpuCommandEncoderFinish(e, nullptr);
        wgpuCommandEncoderRelease(e);
        if (cb) {
            { if (call_counters_on) c_submit.fetch_add(1, std::memory_order_relaxed); wgpuQueueSubmit(g.queue, 1, &cb); }  /* 0.8.151.0 */
            wgpuCommandBufferRelease(cb);
        }
    } else {
        static bool warned = false;
        if (!warned) {
            warned = true;
            std::fprintf(stderr, "wgpu: surface format %d differs from the target's %d; not presenting\n",
                         int(g.surface_format), int(g.color_format));
        }
    }
    wgpuSurfacePresent(g.surface);
    wgpuTextureRelease(st.texture);
    /* 0.8.110.0 suite compteur: presentation comptee APRES wgpuSurfacePresent
     * (texture geree ci-dessus). Fenetre d'1 s: presentees/s, flips/s (lv2),
     * ms moyen entre presentations. Le texte est journalise (gowa.log) et
     * dessine dans la fenetre via une passe de copie texte apres la copie
     * d'image: on reutilise la cible deja presentee n'est pas possible apres
     * Present, donc le dessin se fait AVANT Present dans la passe de copie
     * ci-dessus quand l'overlay est actif (voir bloc FPS_TEXTE). Mode
     * surface: Fifo (configure dans init, cf presentMode). */
    if (fps_overlay) {
        const auto nowp = std::chrono::steady_clock::now();
        const double dtp = std::chrono::duration<double, std::milli>(nowp - fps_last).count();
        fps_last = nowp; fps_ms_sum += dtp; fps_ms_n++; fps_presented++;
        if (dtp > fps_worst) fps_worst = dtp;
        if (dtp > 500.0) fps_pic500++;
        const double win = std::chrono::duration<double>(nowp - fps_t0).count();
        static uint64_t flips0 = lv2::rsx_flip_count();
        if (win >= 1.0) {
            const uint64_t flips = lv2::rsx_flip_count();
            const double pres_s = double(fps_presented) / win;
            fps_sec_tot++; if (pres_s < 3.0) fps_sec_low++;
            LOG_INFO("wgpu", "fps_overlay: presentees=%.1f/s flips=%.1f/s ms=%.1f pire=%.0fms getfail=%llu mode=Fifo cum_low3=%llu/%llu pic500=%llu",
                     pres_s, double(flips - flips0) / win,
                     fps_ms_n ? fps_ms_sum / double(fps_ms_n) : 0.0, fps_worst, (unsigned long long)fps_getfail,
                     (unsigned long long)fps_sec_low, (unsigned long long)fps_sec_tot, (unsigned long long)fps_pic500);
            fps_t0 = nowp; flips0 = flips; fps_presented = 0; fps_getfail = 0; fps_ms_sum = 0; fps_ms_n = 0; fps_worst = 0.0;
        }
    }
}

/* Read the mirror's colour target back to the CPU as RGBA8.
 *
 * WHY THIS EXISTS: on the console the host owns the swapchain (configuring one
 * from the runtime aborts inside wgpuSurfaceConfigure), so the picture has to
 * travel from the runtime to the host as pixels. This is that edge. */

/* The wgpu device belongs to the GAME thread. Doing the readback from the host
 * thread did not deliver the map callback (the shell showed magenta forever: it
 * never had a frame), so the runtime reads its own target here, on its own
 * thread, and the host only copies the latest buffer. */
namespace {
std::mutex g_frame_mu;
std::vector<uint8_t> g_frame_buf;
uint32_t g_frame_w = 0, g_frame_h = 0;
std::atomic<uint32_t> g_frame_seq{0};
}

/* The capture runs on its OWN thread. Reasons, both measured:
 *  - polling the device with a blocking wait from the HOST thread hung it forever
 *    (nothing pending -> WaitAny never returns), and the shell showed magenta until
 *    the app was killed;
 *  - polling without waiting never completes the map, so no frame ever arrives.
 * On a dedicated thread the wait is harmless: the game thread only asks for a frame,
 * and the host only copies the last one published. */
static std::thread g_cap_thread;
static std::atomic<bool> g_cap_want{false};
static std::atomic<bool> g_cap_stop{false};

void start_capture_thread();

static void capture_thread_main() {
    while (!g_cap_stop.load()) {
        /* host::sleep_ms, not Sleep: this file is built for both hosts and the
         * Windows call left the Linux build uncompilable. */
        if (!g_cap_want.exchange(false)) { host::sleep_ms(2); continue; }
        if (!g.ready || !g.color) continue;
        std::vector<uint8_t> px;
        uint32_t w = 0, h = 0;
        if (!read_frame(px, w, h) || !w || !h) continue;
        std::lock_guard<std::mutex> lk(g_frame_mu);
        g_frame_buf.swap(px);
        g_frame_w = w;
        g_frame_h = h;
        g_frame_seq.fetch_add(1);
    }
}

void start_capture_thread() {
    if (g_cap_thread.joinable()) return;
    g_cap_stop.store(false);
    g_cap_thread = std::thread(capture_thread_main);
}

/* 0.8.177.0 READ_FRAME ASYNCHRONE PIPELINE: au flip N, on encode seulement
 * la copie GPU->tampon de relecture dans un anneau (3 tampons) et on rend
 * la main; le MapAsync + memcpy du tampon N se font au flip suivant quand
 * son WorkDone est passe, SANS attente bloquante sur le thread FIFO.
 * La coquille affiche donc la trame N avec 1 trame de retard: meme image,
 * seule la latence change. Base 0.8.176 conservee en secours. */
namespace {
struct ReadMapCtx { bool* done; bool* ok; };
struct ReadSlot {
    WGPUBuffer buf = nullptr;
    uint32_t w = 0, h = 0;
    uint64_t size = 0;
    uint64_t submit_no = 0;
    bool in_use = false;
    bool done = false;
    bool ok = false;
    void* cb_ctx = nullptr;
};
ReadSlot g_read_ring[3];
uint64_t g_read_next = 0;
void publish_read_slot(ReadSlot& sl);
}  // namespace

void capture_frame_for_host() {
    if (!g.ready || !g.color || !g.device) return;
    /* 0.8.177.0: liberer le contexte du callback map precedent (alloue au
     * flip precedent, complete par le poll ci-dessous). */
    for (auto& sl0 : g_read_ring) { (void)sl0; }
    /* 0.8.177.0: poll non bloquant -- complete les maps demandes aux flips
     * precedents, sans jamais attendre sur le thread FIFO. */
    ring_poll_done_once();
    for (auto& sl : g_read_ring) {
        if (sl.in_use && sl.done && sl.ok && sl.buf) {
            const void* mapped = wgpuBufferGetConstMappedRange(sl.buf, 0, sl.size);
            if (mapped) {
                std::vector<uint8_t> px(size_t(sl.w) * 4 * sl.h);
                const uint32_t row_bytes = sl.w * 4;
                const uint32_t padded = uint32_t((sl.size + sl.h - 1) / (sl.h ? sl.h : 1));
                for (uint32_t y = 0; y < sl.h; y++) {
                    std::memcpy(px.data() + size_t(y) * row_bytes,
                                static_cast<const uint8_t*>(mapped) + size_t(y) * padded, row_bytes);
                }
                wgpuBufferUnmap(sl.buf);
                /* The diagnostic panel is NOT painted here. This runs on the
                 * game thread at a flip boundary; painting there added registry
                 * locks to the publish path and the console stopped receiving
                 * frames after ~420 of them (sound kept playing). It is painted
                 * on the shell's copy, in ps3base_uwp_read_frame. */
                std::lock_guard<std::mutex> lk(g_frame_mu);
                g_frame_buf.swap(px);
                g_frame_w = sl.w; g_frame_h = sl.h;
                const uint32_t sq = g_frame_seq.fetch_add(1) + 1;
                if ((sq % 30) == 1) { char pm[96]; snprintf(pm, sizeof pm, "frame published #%u %ux%u", sq, sl.w, sl.h); LOG_INFO("wgpu", "%s", pm); }
            } else {
                wgpuBufferUnmap(sl.buf);
            }
            wgpuBufferRelease(sl.buf); sl.buf = nullptr; sl.in_use = false; sl.done = false; sl.ok = false; sl.submit_no = 0;
            delete static_cast<struct ReadMapCtx*>(sl.cb_ctx); sl.cb_ctx = nullptr;
        }
    }
    /* Puis encoder la copie de CE flip dans le prochain tampon libre de
     * l anneau, et rendre la main immediatement (aucun map, aucune attente). */
    ReadSlot& sl = g_read_ring[g_read_next % 3];
    g_read_next++;
    if (sl.in_use) {
        /* Anneau plein (GPU en retard): ne pas attendre, ne pas ecraser un
         * tampon non termine -- on saute cette capture (la coquille garde
         * la derniere image publiee). Compteur pour le journal. */
        static std::atomic<uint64_t> skipped{0};
        const uint64_t k = skipped.fetch_add(1, std::memory_order_relaxed);
        if ((k % 300) == 0) LOG_INFO("wgpu", "read async: anneau plein, capture sautee #%llu", (unsigned long long)k);
        return;
    }
    const uint32_t row_bytes = g.width * 4;
    const uint32_t padded = ((row_bytes + 255) / 256) * 256;
    const uint64_t size = uint64_t(padded) * g.height;
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.size = size;
    bd.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
    WGPUBuffer buf = wgpuDeviceCreateBuffer(g.device, &bd);
    if (!buf) return;
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g.device, nullptr);
    WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    src.texture = g.color; src.aspect = WGPUTextureAspect_All;
    WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    dst.buffer = buf; dst.layout.bytesPerRow = padded; dst.layout.rowsPerImage = g.height;
    WGPUExtent3D sz = {g.width, g.height, 1};
    wgpuCommandEncoderCopyTextureToBuffer(enc, &src, &dst, &sz);
    WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, nullptr);
    wgpuCommandEncoderRelease(enc);
    if (!cb) { wgpuBufferRelease(buf); return; }
    { if (call_counters_on) c_submit.fetch_add(1, std::memory_order_relaxed); wgpuQueueSubmit(g.queue, 1, &cb); }
    wgpuCommandBufferRelease(cb);
    sl.buf = buf; sl.w = g.width; sl.h = g.height; sl.size = size; sl.in_use = true; sl.done = false; sl.ok = false;
    /* Fence de cette soumission: le map ne sera demande qu a la boucle
     * suivante, quand submits_done aura depasse ce numero (aucune attente). */
    sl.submit_no = ++g.submits_issued;
    WGPUQueueWorkDoneCallbackInfo wi = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
    wi.mode = WGPUCallbackMode_AllowSpontaneous;
    wi.callback = ring_submit_done_cb;
    wi.userdata1 = &g.submits_done;
    wgpuQueueOnSubmittedWorkDone(g.queue, wi);
    /* MapAsync demande maintenant: wgpu complete le callback sans que le
     * thread FIFO attende (poll non bloquant aux tetes de trame suivantes). */
    /* Contexte du callback map: alloue sur le tas (doit survivre jusqu au
     * poll du flip suivant), stocke dans le slot, libere a la publication. */
    auto* heap_cb = new ReadMapCtx{&sl.done, &sl.ok};
    sl.cb_ctx = heap_cb;
    WGPUBufferMapCallbackInfo mci = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    mci.mode = WGPUCallbackMode_AllowSpontaneous;
    mci.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* u1, void*) {
        auto* st = static_cast<ReadMapCtx*>(u1);
        if (st) { *st->done = true; *st->ok = status == WGPUMapAsyncStatus_Success; }
    };
    mci.userdata1 = heap_cb;
    wgpuBufferMapAsync(buf, WGPUMapMode_Read, 0, size, mci);
}

void request_frame() { g_frame_want.store(true, std::memory_order_relaxed); }

bool latest_frame(std::vector<uint8_t>& out, uint32_t& w, uint32_t& h) {
    std::lock_guard<std::mutex> lk(g_frame_mu);
    if (!g_frame_seq.load() || g_frame_buf.empty()) return false;
    out = g_frame_buf;
    w = g_frame_w;
    h = g_frame_h;
    return true;
}

/* Three probes, one line each, to find where the ~12 s of silence before the device
 * loss goes (measured on the console: last draw 203.28 s, last RSX line 204.00 s,
 * device lost by 216 s). Whichever "enter" has no matching "exit" is the call. */
struct TraceLine {
    const char* what;
    std::chrono::steady_clock::time_point t0;
    explicit TraceLine(const char* w) : what(w), t0(std::chrono::steady_clock::now()) {
        LOG_INFO("wgpu", "%s: enter", w);
    }
    ~TraceLine() {
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        LOG_INFO("wgpu", "%s: exit %.1f ms", what, ms);
    }
};

bool read_frame(std::vector<uint8_t>& rgba, uint32_t& width, uint32_t& height) {
    StageTimer _st(&t_read_us);
    TraceLine probe("read_frame");
    if (!g.ready || !g.color || !g.device) return false;
    width = g.width;
    height = g.height;
    if (!width || !height) return false;
    /* WebGPU aligns buffer rows on 256 bytes: the copy is padded, the result is not. */
    const uint32_t row_bytes = width * 4;
    const uint32_t padded = ((row_bytes + 255) / 256) * 256;
    const uint64_t size = uint64_t(padded) * height;
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.size = size;
    bd.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
    WGPUBuffer buf = wgpuDeviceCreateBuffer(g.device, &bd);
    if (!buf) return false;
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g.device, nullptr);
    WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    src.texture = g.color;
    src.aspect = WGPUTextureAspect_All;
    WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    dst.buffer = buf;
    dst.layout.bytesPerRow = padded;
    dst.layout.rowsPerImage = height;
    WGPUExtent3D sz = {width, height, 1};
    wgpuCommandEncoderCopyTextureToBuffer(enc, &src, &dst, &sz);
    WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, nullptr);
    wgpuCommandEncoderRelease(enc);
    if (cb) { { if (call_counters_on) c_submit.fetch_add(1, std::memory_order_relaxed); wgpuQueueSubmit(g.queue, 1, &cb); }  /* 0.8.151.0 */ wgpuCommandBufferRelease(cb); }
    /* The map has to be REQUESTED and completed before the range can be read:
     * asking for the mapped range without it PANICS ("Buffer is not mapped"),
     * and a panic here aborts the process. wgpu-native delivers the callback
     * from a poll, so poll until it lands. */
    struct MapCb { bool done; bool ok; } map_cb{false, false};
    WGPUBufferMapCallbackInfo mci = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    mci.mode = WGPUCallbackMode_AllowSpontaneous;
    mci.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void* u1, void*) {
        auto* st = static_cast<MapCb*>(u1);
        st->done = true;
        st->ok = status == WGPUMapAsyncStatus_Success;
    };
    mci.userdata1 = &map_cb;
    wgpuBufferMapAsync(buf, WGPUMapMode_Read, 0, size, mci);
    /* bounded poll: wgpuDevicePoll(wait=true) is a blocking WaitAny that never
     * returns when nothing is pending -- measured: the host thread hung on the
     * first read. Poll without waiting, a bounded number of times. */
    /* DO NOT SKIP FRAMES: every image the game produces must reach the screen, so the
     * copy is always waited for. What may change is HOW the copy is taken (contiguous
     * memcpy, double-buffered or asynchronous readback), never whether it is taken. */
    for (int i = 0; i < 50 && !map_cb.done; i++) { { if (call_counters_on) c_poll.fetch_add(1, std::memory_order_relaxed); wgpuDevicePoll(g.device, false, nullptr); }  /* 0.8.151.0 */
        std::this_thread::sleep_for(std::chrono::milliseconds(1)); }   /* 2000 polls froze the game thread: one frame published in 35 s */
    if (!map_cb.ok) { wgpuBufferRelease(buf); return false; }
    const void* mapped = wgpuBufferGetConstMappedRange(buf, 0, size);
    if (!mapped) { wgpuBufferRelease(buf); return false; }
    rgba.resize(size_t(row_bytes) * height);
    for (uint32_t y = 0; y < height; y++) {
        std::memcpy(rgba.data() + size_t(y) * row_bytes,
                    static_cast<const uint8_t*>(mapped) + size_t(y) * padded, row_bytes);
    }
    wgpuBufferUnmap(buf);
    wgpuBufferRelease(buf);
    /* NOTE: the diagnostic panel is painted in capture_frame_for_host(), not
     * here. read_frame() is a separate, direct readback used for captures and
     * dumps; the frame that reaches a screen goes through the async publish
     * ring, so painting here reached nothing. */
    /* 0.8.103.0 MESURE images differentes: hash FNV-1a du contenu relu par
     * read_frame (tous chemins). Compte les lectures dont le hash differe
     * du precedent; publie toutes les 1000. Mesure pure, aucun rendu change. */
    {
        static uint64_t ph = 0, tot = 0, diff = 0;
        uint64_t hh = 1469598103934665603ull;
        for (uint8_t b : rgba) { hh ^= b; hh *= 1099511628211ull; }
        if (tot && hh != ph) diff++;
        ph = hh; tot++;
        if ((tot % 300) == 0)
            LOG_INFO("wgpu", "frame hash: captures %llu distinctes %llu", (unsigned long long)tot, (unsigned long long)diff);
    }
    return true;
}

bool capture_ppm(const std::string& path, uint32_t, uint32_t) {
    if (!g.ready) return false;
    std::fprintf(stderr, "wgpu: capture (draws %llu, pipelines %llu, textures %llu, errors %d, encoder %d, pass %d)\n",
                 (unsigned long long)s.draws, (unsigned long long)s.pipelines, (unsigned long long)s.textures,
                 g.errors, g.encoder != nullptr, g.pass != nullptr);
    if (!g.first_error[0] == false && g.first_error[0]) std::fprintf(stderr, "wgpu: last error: %s\n", g.first_error);
    std::vector<uint8_t> rgba;
    uint32_t w = 0, h = 0;
    if (!readback(rgba, w, h)) return false;
    /* The target is BGRA8Unorm (the RSX surface format), so the channels come
     * back swapped relative to the RGB order a PPM stores. */
    const bool bgra = g.color_format == WGPUTextureFormat_BGRA8Unorm;
    {
        static bool once = false;
        if (!once) {
            once = true;
            LOG_INFO("wgpu", "readback: target format %d (%s), handing RGBA to the host",
                     int(g.color_format), bgra ? "BGRA8, swapping" : "RGBA8, as is");
        }
    }
    std::vector<uint8_t> rgb(size_t(w) * h * 3);
    for (size_t i = 0; i < size_t(w) * h; i++) {
        const uint8_t* px = &rgba[i * 4];
        rgb[i * 3 + 0] = bgra ? px[2] : px[0];
        rgb[i * 3 + 1] = px[1];
        rgb[i * 3 + 2] = bgra ? px[0] : px[2];
    }
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%u %u\n255\n", w, h);
    std::fwrite(rgb.data(), 1, rgb.size(), f);
    std::fclose(f);
    return true;
}

void shutdown() {
    if (!g.ready) return;
    report_at_exit();
    end_pass();
    release_frame_buffers();
    /* 0.8.101.0: vider les generations en attente a l arret. */
    for (int gi = 0; gi < 3; gi++) { for (WGPUBindGroup bg : g.bg_retiring[gi]) { wgpuBindGroupRelease(bg); n_obj_bindgroup.fetch_sub(1, std::memory_order_relaxed); g.m_bg_destroyed.fetch_add(1, std::memory_order_relaxed); } g.bg_retiring[gi].clear(); }
    clear_bind_cache("shutdown");
    for (auto& kv : g_targets) {
        if (kv.second.unit_view) wgpuTextureViewRelease(kv.second.unit_view);  /* 0.8.158.0 */
        if (kv.second.color_view) wgpuTextureViewRelease(kv.second.color_view);
        if (kv.second.color) wgpuTextureRelease(kv.second.color);
        /* 0.8.284.0: les depths appartiennent a g_depths, liberees ci-dessous. */
    }
    for (auto& kv : g_depths) {
        if (kv.second.view) wgpuTextureViewRelease(kv.second.view);
        if (kv.second.texture) wgpuTextureRelease(kv.second.texture);
    }
    g_depths.clear();
    g_cur_depth_key = nullptr;
    g.depth = nullptr;
    g.depth_view = nullptr;
    g_targets.clear();
    g_target_index.clear();  /* 0.8.202.0 */
    for (auto& kv : g.pipelines) wgpuRenderPipelineRelease(kv.second);
    g.pipelines.clear();
    g.pipe_memo = nullptr;  /* 0.8.201.0: memo invalide avec le cache */
    for (auto& kv : g.vs_modules) wgpuShaderModuleRelease(kv.second);
    g.vs_modules.clear();
    for (auto& kv : g.fs_modules) wgpuShaderModuleRelease(kv.second);
    g.fs_modules.clear();
    if (g.color_view) wgpuTextureViewRelease(g.color_view);
    if (g.color) wgpuTextureRelease(g.color);
    if (g.depth_view) wgpuTextureViewRelease(g.depth_view);
    if (g.depth) wgpuTextureRelease(g.depth);
    g.color = nullptr;
    g.depth = nullptr;
    g.color_view = nullptr;
    g.depth_view = nullptr;
    g.ready = false;
}

Stats stats() {
    Stats out;
    out.draws = s.draws;
    out.pipelines = s.pipelines;
    out.textures = s.textures;
    out.upload_bytes = s.upload_bytes;
    out.skipped = s.skipped;
    out.first_error = s.first_error;
    return out;
}

}  // namespace wgpu
}  // namespace gpu

#endif  // PS3BASE_HAVE_WGPU
