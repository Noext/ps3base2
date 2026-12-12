#include "runtime/placement.h"
#include "runtime/poll_wait.h"
#include "runtime/pgwrite.h"
#include "runtime/host.h"
#include "runtime/session.h"
#if defined(__wasm__)
/* wasm32 has no x86 intrinsics and none are needed: the four uses in this file
 * are a TSC read (for the perf probe only), a spin pause, and two unaligned
 * vector loads. <emmintrin.h> provides the __m128i loads through SIMD128 (the
 * build already passes -msimd128); the other two get small portable shims. */
#include <emmintrin.h>
#include <tmmintrin.h>   /* _mm_shuffle_epi8 (SSSE3, -mssse3) */
#include <smmintrin.h>   /* _mm_cvtepi16_epi32 and the SSE4.1 lane ops */
#define __rdtsc() 0ull
#define _mm_pause() ((void)0)
#else
#include <immintrin.h>
#ifdef _WIN32
#include <intrin.h>
#else
#include <x86intrin.h>
#endif
#endif  /* __wasm__ */
#include "gpu/presenter.h"
#include "motion_vectors.h"
#include "dlssg.h"
#include "dlssnr.h"
#include "gpu/rsx.h"
#include "runtime/log.h"
#include "runtime/trace.h"
#include "rsx_index_bench.h"
#include "runtime/memory.h"
#include "runtime/regions.h"
#include "fp_decompiler.h"
#include "frame_arena.h"
#include "ring.h"
#include "edge_compute.h"
#include "../spu/edge/edge_gpu.h"
#include "shader_compiler.h"
#include "texture_decode.h"
#include "vk_context.h"
#include "gpu/wgpu_backend.h"
#include "gpu/draw_capture.h"
#include "vp_decompiler.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bitset>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <cstdlib>
#include <filesystem>
#include <cstring>
#include <map>
#include <set>
#include <memory>
#include <tuple>
#include <unordered_map>
#include <list>
#include <vector>

namespace lv2 {
uint32_t rsx_address(uint32_t offset, uint32_t loc);
uint32_t rsx_io_to_ea(uint32_t io);
}

namespace gpu::rsx {

namespace {

/* Fused index/attribute kernels: guest big-endian index conversion,
 * primitive expansion and vertex decode in one pass each, no intermediate
 * raw vector. The parity test (tests/index_parity.cpp) pins them bit-for-
 * bit against the pre-fusion code. */
using rsxidx::Topo;
using rsxidx::convert_indices_new;
using rsxidx::convert_raw_new;
using rsxidx::decode_vertices_new;
using rsxidx::bswap_stream_new;

enum : uint32_t {
    SURFACE_CLIP_HORIZONTAL = 0x0200,
    SURFACE_CLIP_VERTICAL = 0x0204,
    SURFACE_FORMAT = 0x0208,
    SURFACE_COLOR_AOFFSET = 0x0210,
    SURFACE_ZETA_OFFSET = 0x0214,
    SURFACE_COLOR_BOFFSET = 0x0218,
    SURFACE_COLOR_TARGET = 0x0220,
    SURFACE_COLOR_COFFSET = 0x0288,
    SURFACE_COLOR_DOFFSET = 0x028C,
    CONTEXT_DMA_COLOR_A = 0x0194,
    CONTEXT_DMA_COLOR_B = 0x018C,
    CONTEXT_DMA_ZETA = 0x0198,
    ALPHA_TEST_ENABLE = 0x0304,
    ALPHA_FUNC = 0x0308,
    ALPHA_REF = 0x030C,
    BLEND_ENABLE = 0x0310,
    BLEND_SFACTOR = 0x0314,
    BLEND_DFACTOR = 0x0318,
    BLEND_COLOR = 0x031C,
    BLEND_EQUATION = 0x0320,
    COLOR_MASK = 0x0324,
    STENCIL_TEST_ENABLE = 0x0328,
    STENCIL_MASK = 0x032C,
    STENCIL_FUNC = 0x0330,
    STENCIL_REF = 0x0334,
    STENCIL_FUNC_MASK = 0x0338,
    STENCIL_OP_FAIL = 0x033C,
    TWO_SIDED_STENCIL = 0x0348,
    BACK_STENCIL_MASK = 0x034C,
    BACK_STENCIL_FUNC = 0x0350,
    BACK_STENCIL_REF = 0x0354,
    BACK_STENCIL_FUNC_MASK = 0x0358,
    BACK_STENCIL_OP_FAIL = 0x035C,
    BLEND_ENABLE_MRT = 0x036C,
    COLOR_MASK_MRT = 0x0370,
    LOGIC_OP_ENABLE = 0x0374,
    LOGIC_OP = 0x0378,
    DEPTH_BOUNDS_ENABLE = 0x0380,
    DEPTH_BOUNDS_MIN = 0x0384,
    DEPTH_BOUNDS_MAX = 0x0388,
    LINE_WIDTH = 0x03B8,
    SCISSOR_HORIZONTAL = 0x08C0,
    SCISSOR_VERTICAL = 0x08C4,
    FOG_MODE = 0x08CC,
    FOG_PARAMS = 0x08D0,
    SHADER_PROGRAM = 0x08E4,
    VIEWPORT_OFFSET = 0x0A20,
    VIEWPORT_SCALE = 0x0A30,
    POLY_OFFSET_FILL = 0x0A68,
    DEPTH_FUNC = 0x0A6C,
    DEPTH_MASK = 0x0A70,
    DEPTH_TEST_ENABLE = 0x0A74,
    POLY_OFFSET_SCALE = 0x0A78,
    POLY_OFFSET_BIAS = 0x0A7C,
    TRANSFORM_PROGRAM = 0x0B80,
    TWO_SIDE_LIGHT = 0x142C,
    VERTEX_ARRAY_OFFSET = 0x1680,
    VERTEX_BASE_OFFSET = 0x1738,
    VERTEX_BASE_INDEX = 0x173C,
    VERTEX_ARRAY_FORMAT = 0x1740,
    BEGIN_END = 0x1808,
    ARRAY_ELEMENT16 = 0x180C,
    ARRAY_ELEMENT32 = 0x1810,
    DRAW_ARRAYS = 0x1814,
    INLINE_ARRAY = 0x1818,
    INDEX_ARRAY_ADDRESS = 0x181C,
    INDEX_ARRAY_DMA = 0x1820,
    DRAW_INDEX_ARRAY = 0x1824,
    FRONT_POLYGON_MODE = 0x1828,
    CULL_FACE = 0x1830,
    FRONT_FACE = 0x1834,
    CULL_FACE_ENABLE = 0x183C,
    TEXTURE_CONTROL3 = 0x1840,
    TEXTURE_BASE = 0x1A00,
    SHADER_CONTROL = 0x1D60,
    SHADER_WINDOW = 0x1D88,
    ZSTENCIL_CLEAR_VALUE = 0x1D8C,
    COLOR_CLEAR_VALUE = 0x1D90,
    CLEAR_SURFACE = 0x1D94,
    RESTART_INDEX_ENABLE = 0x1DAC,
    RESTART_INDEX = 0x1DB0,
    TRANSFORM_PROGRAM_LOAD = 0x1E9C,
    TRANSFORM_PROGRAM_START = 0x1EA0,
    POINT_SIZE = 0x1EE0,
    TRANSFORM_CONSTANT_LOAD = 0x1EFC,
    TRANSFORM_CONSTANT = 0x1F00,
    FREQUENCY_DIVIDER = 0x1FC0,
    SHADER_PACKER = 0x1FEC,
    OUTPUT_MASK = 0x1FF4,
    BRANCH_BITS = 0x1FF8,
};

constexpr uint32_t CELL_GCM_LOCATION_LOCAL = 0xFEED0000;
constexpr uint32_t RESTART = 0xFFFFFFFFu;

/* The glyph atlas the text draws bind. */
constexpr uint32_t kAtlasLo = 0x3d3f200;
constexpr uint32_t kAtlasHi = 0x3d7f200;

inline bool overlaps_atlas(uint32_t off, uint64_t size)
{
    return uint64_t(off) + size > kAtlasLo && off < kAtlasHi;
}

inline bool atlas_trace()
{
    static const bool on = std::getenv("PS3BASE_ATLAS_TRACE") != nullptr;
    return on;
}

struct Surface {
    uint32_t offset = 0;
    /* Host pointer to this surface's pixels inside guest video memory. Present
     * with or without Vulkan, and the only thing a backend with no VkImage can
     * read: the RSX writes here, the wgpu path samples from here. */
    uint8_t* mem = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    std::map<uint64_t, VkImageView> sample_views;
    uint64_t generation = 0;
    bool main = false;
    uint32_t pitch = 0;
    bool dirty = false;
    float scale = 1.0f;
    uint32_t iw = 0;
    uint32_t ih = 0;
    bool depth() const { return aspect != VK_IMAGE_ASPECT_COLOR_BIT; }
};

float res_scale() {
    static const float s = [] {
        const char* e = std::getenv("GOWA_RES_SCALE");
        float v = e ? static_cast<float>(std::atof(e)) : 1.0f;
        return v >= 1.0f && v <= 4.0f ? v : 1.0f;
    }();
    return s;
}

uint32_t up(uint32_t v, float s) { return std::max<uint32_t>(1u, static_cast<uint32_t>(std::lround(double(v) * s))); }

struct Texture {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    TextureLayout layout;
    uint64_t hash = 0;
    uint64_t checked = ~0ull;
    uint64_t last_used = 0;
    uint64_t epoch = 0;
    bool watched = false;
    uint32_t churn = 0;
    uint64_t nowatch_until = 0;
    VkImageLayout img_layout = VK_IMAGE_LAYOUT_UNDEFINED;
    /* Views keyed by component mapping. The remap lives in CONTROL1 of the draw
     * that binds the texture, not in the texture itself, so a single view made at
     * upload time applies whichever remap happened to be in force then. */
    std::map<uint64_t, VkImageView> remap_views;
    std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t> pool_key;
    /* The decoded pixels, kept on the host ONLY for the WebGPU mirror, which
     * has to upload them itself. The Vulkan path copies them out of a staging
     * ring that is recycled every frame, so the ring cannot be referenced at
     * draw time; this copy can. Empty when the mirror is off. */
    std::vector<uint8_t> host_pixels;
    uint32_t host_width = 0;
    uint32_t host_height = 0;
    /* What the mirror needs to read those bytes correctly, all of it copied from
     * the layout the decoder actually used: the byte width, the format and the
     * component mapping of the view THIS draw binds (the remap lives in CONTROL1
     * of the draw, so it is not a property of the texture). */
    uint32_t host_bytes_per_texel = 4;
    int host_vk_format = 0;
};

/* The Texture bind_texture resolved last, so the WebGPU mirror reuses the same
 * decoded pixels instead of resolving the unit a second time. */
Texture* g_last_bound_texture = nullptr;

/* The VkComponentMapping the last bind_texture applied to its VIEW. The remap is
 * draw state (CONTROL1) and not a property of the texture, so the mirror cannot
 * recover it from the Texture object; it has to be carried beside it. */
VkComponentMapping g_last_bound_mapping{};

struct PooledImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
};

VkDeviceSize g_pool_bytes = 0;

struct VpEntry {
    std::atomic<bool> ready{false};
    bool ok = false;
    uint64_t hash = 0;
    /* Generation: 0 until the module exists, then a process-unique stamp.
     * Never changes once set (entries are never erased), so it turns "same
     * module pointer" into "same module, same build" for the pipeline memo. */
    uint64_t generation = 0;
    VkShaderModule module = VK_NULL_HANDLE;
    uint32_t inputs = 0;
    /* The words this module was built from. Kept because the WebGPU mirror
     * replays the SAME SPIR-V: if it recompiled the GLSL itself the two
     * backends would differ by more than the API, and the image difference
     * would stop meaning anything. */
    std::vector<uint32_t> spirv;
    /* The same shader compiled for wgpu-native: SPIR-V 1.5 instead of 1.6.
     * Empty when the backend is off or the compile failed. */
    std::vector<uint32_t> spirv_wgpu;
    /* The same program written for WebGPU (split samplers). Empty when the
     * backend is off. */
    std::string wgpu_glsl;
};

struct FpEntry {
    std::atomic<bool> ready{false};
    bool ok = false;
    uint64_t hash = 0;
    uint64_t generation = 0; /* see VpEntry::generation */
    VkShaderModule module = VK_NULL_HANDLE;
    std::vector<uint32_t> spirv;
    std::vector<uint32_t> spirv_wgpu;
    /* The same program written for WebGPU: split samplers. Empty when the
     * backend is off, or when the two decompiles disagreed. */
    std::string wgpu_glsl;
    std::vector<uint32_t> literal_slots;
    uint32_t start_slot = 0;
    uint32_t textures = 0;
    uint32_t dims = 0;
};

struct Pass {
    bool active = false;
    Surface* colors[4] = {};
    uint32_t color_count = 0;
    Surface* depth = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
};

struct Dummy {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};

uint32_t g_regs[0x4000];
std::map<std::tuple<uint32_t, VkFormat, uint32_t>, std::unique_ptr<Surface>> g_surfaces;
uint64_t g_surfaces_version = 0;
uint64_t g_surface_index_version = ~0ull;
std::unordered_map<uint32_t, std::vector<Surface*>> g_surface_index;

const std::vector<Surface*>& surfaces_at(uint32_t offset) {
    static const std::vector<Surface*> none;
    if (g_surface_index_version != g_surfaces_version) {
        g_surface_index.clear();
        for (auto& [k, sp] : g_surfaces) g_surface_index[sp->offset].push_back(sp.get());
        g_surface_index_version = g_surfaces_version;
    }
    auto it = g_surface_index.find(offset);
    return it == g_surface_index.end() ? none : it->second;
}
std::vector<std::pair<uint64_t, std::unique_ptr<Surface>>> g_retired_surfaces;

struct TempImage {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
    float scale = 1.0f;
    uint32_t iw = 0;
    uint32_t ih = 0;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    std::map<uint64_t, VkImageView> views;
    uint64_t generation = ~0ull;
    uint64_t last_used = 0;
};

std::map<std::tuple<Surface*, uint32_t, uint32_t, bool>, std::unique_ptr<TempImage>> g_temps;
struct TexKeyHash {
    size_t operator()(const std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t>& k) const {
        uint64_t h = (uint64_t(std::get<0>(k)) << 32) ^ std::get<1>(k);
        h = (h ^ (h >> 29)) * 0xBF58476D1CE4E5B9ull;
        h ^= (uint64_t(std::get<2>(k)) << 32) ^ std::get<3>(k);
        h = (h ^ (h >> 31)) * 0x94D049BB133111EBull;
        h ^= (uint64_t(std::get<4>(k)) << 32) ^ std::get<5>(k);
        return size_t(h ^ (h >> 33));
    }
};
std::unordered_map<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t>, std::unique_ptr<Texture>, TexKeyHash> g_textures;
std::map<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t>, std::vector<PooledImage>> g_image_pool;
std::vector<std::pair<uint64_t, std::unique_ptr<Texture>>> g_retired_textures;
std::unordered_map<uint64_t, VkSampler> g_samplers;
std::unordered_map<uint64_t, VkSampler> g_sampler_objects;
struct PipelineEntry {
    std::atomic<bool> ready{false};
    VkPipeline pipeline = VK_NULL_HANDLE;
    /* Generation of the shader modules this pipeline was built against.
     * Modules are never destroyed (no vkDestroyShaderModule on this path, and
     * g_vp_cache/g_fp_cache entries are only ever inserted), so a module
     * pointer cannot be recycled -- but the generation is still stamped here
     * so the direct-mapped memo below never answers with a pipeline built
     * from a different pair of modules than the one the draw is using. */
    uint64_t vp_gen = 0, fp_gen = 0;
};

std::unordered_map<uint64_t, PipelineEntry> g_pipelines;

/* Direct-mapped memo in front of g_pipelines, keyed by the pointeur identity
 * of the LAST draw's state block: the two shader modules plus a fold of the
 * remaining key fields. A run of consecutive draws with the same modules and
 * the same baked state hits here on a handful of integer compares and never
 * hashes the whole key or touches the unordered_map; any change of module,
 * generation or folded state falls through to the map, which stays the
 * authority. The generations come from VpEntry/FpEntry (see below): a
 * recycled module address with a different generation cannot hit. */
struct PipeMemo {
    uint64_t vp = 0, fp = 0;     /* reinterpret_cast<uint64_t>(module) */
    uint64_t vp_gen = 0, fp_gen = 0;
    uint64_t folded = 0;         /* fold of every key field except vp/fp */
    VkPipeline pipe = VK_NULL_HANDLE;
    bool valid = false;
};
PipeMemo g_pipe_memo[2]{};
std::unordered_map<uint64_t, VpEntry> g_vp_cache;
std::unordered_map<uint64_t, FpEntry> g_fp_cache;
uint32_t g_vp_ucode[544 * 4];
uint32_t g_vp_load_word = 0;
float g_vp_constants[468 * 4];
bool g_vp_constants_dirty = true;
RingAlloc g_vp_constants_alloc;
uint64_t g_vp_constants_serial = ~0ull;
float g_imm[16][4];
bool g_imm_set[16];
std::atomic<uint32_t> g_vp_failures{0};
std::atomic<uint32_t> g_fp_failures{0};
uint64_t g_clears = 0;
Pass g_pass;
VkQueryPool g_qpool = VK_NULL_HANDLE;
constexpr uint32_t QMAX = 32768;
uint32_t g_qused = 0;
bool g_qreset_needed = true;
std::vector<uint32_t> g_counter_queries;
struct PendingReport {
    uint32_t ea;
    std::vector<uint32_t> queries;
};
std::vector<PendingReport> g_pending_reports;
std::unordered_map<uint32_t, uint32_t> g_zpass_cache;
Dummy g_dummy[4];
VkDescriptorSetLayout g_set_layout = VK_NULL_HANDLE;
VkPipelineLayout g_pipeline_layout = VK_NULL_HANDLE;
/* How often RSX changes the state WebGPU would bake into a pipeline. Milestone 2
 * needs this number to size the pipeline cache: Vulkan absorbed these calls with
 * vkCmdSet*, WebGPU must look up a pipeline instead, and the prompt's premise --
 * "RSX changes state per draw" -- decides whether the port can hold frame time.
 * Counted per setter so the distribution shows which field drives it. */
static std::atomic<uint64_t> g_state_sets[8];
static const char* const kStateSetNames[8] = {
    "blend", "cull", "depth", "stencil", "viewport", "scissor", "topology", "other" };
static int state_bucket(const char* fn) {
    if (std::strstr(fn, "Blend")) return 0;
    if (std::strstr(fn, "Cull") || std::strstr(fn, "FrontFace")) return 1;
    if (std::strstr(fn, "Depth")) return 2;
    if (std::strstr(fn, "Stencil")) return 3;
    if (std::strstr(fn, "Viewport")) return 4;
    if (std::strstr(fn, "Scissor")) return 5;
    if (std::strstr(fn, "Topology") || std::strstr(fn, "PrimitiveRestart")) return 6;
    return 7;
}
/* Records one state set; the comma operator keeps the call site unchanged. */
static int counted_set(const char* fn) {
    g_state_sets[state_bucket(fn)].fetch_add(1, std::memory_order_relaxed);
    return 0;
}
VkPipelineCache g_pipeline_cache = VK_NULL_HANDLE;
uint64_t g_pipelines_saved = 0;

void save_pipeline_cache() {
    if (!g_pipeline_cache) return;
    size_t size = 0;
    if (vkGetPipelineCacheData(vk().device, g_pipeline_cache, &size, nullptr) != VK_SUCCESS || !size) return;
    std::vector<char> blob(size);
    if (vkGetPipelineCacheData(vk().device, g_pipeline_cache, &size, blob.data()) != VK_SUCCESS) return;
    std::error_code ec;
    std::filesystem::create_directories("shader_cache", ec);
    FILE* f = std::fopen("shader_cache/pipelines.bin.tmp", "wb");
    if (!f) return;
    bool ok = std::fwrite(blob.data(), 1, size, f) == size;
    std::fclose(f);
    if (ok) std::filesystem::rename("shader_cache/pipelines.bin.tmp", "shader_cache/pipelines.bin", ec);
}
bool g_ready = false;
bool g_trace = false;
int g_trace_serial = 0;
uint32_t g_frame_draw = 0;
uint32_t g_frame_no_rsx = 0;   /* 0.8.285.0 sonde zeta: trame courante (g_frame_draw repart a 0) */
struct VbCheck {
    uint32_t draw, attr, ea, size;
    uint64_t hash;
};
std::vector<VbCheck> g_vb_checks;
uint64_t vb_hash(uint32_t ea, uint32_t size) {
    uint64_t h = 1469598103934665603ull;
    const uint8_t* p = vm::ptr(ea);
    for (uint32_t i = 0; i < size; i++) h = (h ^ p[i]) * 1099511628211ull;
    return h;
}
uint32_t g_skip_lo = 0, g_skip_hi = 0;
bool g_skip_init = [] {
    if (const char* e = std::getenv("GOWA_SKIP_DRAWS")) {
        g_skip_lo = static_cast<uint32_t>(std::strtoul(e, nullptr, 0));
        const char* d = std::strchr(e, '-');
        g_skip_hi = d ? static_cast<uint32_t>(std::strtoul(d + 1, nullptr, 0)) : g_skip_lo;
        return true;
    }
    return false;
}();
uint32_t g_trace_draws = 0;
void schedule_dumps();
void schedule_image_snapshot(VkImage image, uint32_t w, uint32_t h, const std::string& name, VkFormat format = VK_FORMAT_R8G8B8A8_UNORM);
uint32_t g_experiment = std::getenv("GOWA_GPU_EXPERIMENT") ? std::atoi(std::getenv("GOWA_GPU_EXPERIMENT")) : 0;

uint32_t g_prim = 0;
bool g_in_begin = false;
std::vector<std::pair<uint32_t, uint32_t>> g_ranges;
bool g_indexed = false;
std::vector<uint32_t> g_inline;
std::vector<uint32_t> g_elements;
/* Immediate-vertex submission (NV4097_SET_VERTEX_DATA{3F,2F,4F,...}_M). Some
 * titles -- R&C 2's movie quads among them -- never issue a draw command: they
 * write the attributes of each vertex between BEGIN and END and let the RSX
 * emit the primitive. A vertex is complete when an attribute register is
 * written a second time since the last one, which is the same boundary the
 * hardware uses. Measured: prim 8 with 4 vertices of SET_VERTEX_DATA3F_M +
 * SET_VERTEX_DATA2F_M and no DRAW_ARRAYS, which drew nothing at all. */
struct ImmVertex {
    /* Unwritten components default to (0,0,0,1), as in RPCS3 fetch_attribute:
     * attribute_size < 4 fills w with the type scale, hence w = 1 after the
     * division. A 2S position therefore reads w = 1 in the vertex program
     * (R&C2's movie VP does o[0].w = v0.w); zero made the quad degenerate. */
    float attr[16][4] = {};
    bool have[16] = {};
    ImmVertex() { for (auto& a : attr) a[3] = 1.0f; }
};
std::vector<ImmVertex> g_imv;
uint32_t g_imv_count[16];
uint32_t g_imv_index[16];

struct CompileFrame {
    std::chrono::steady_clock::duration time{};
    uint32_t vp = 0;
    uint32_t fp = 0;
    uint32_t pipelines = 0;
    uint32_t deferred = 0;
    std::chrono::steady_clock::duration sync{};
};

CompileFrame g_compile_frame;

bool sync_compile_budget() {
    static const auto budget = std::chrono::microseconds(std::getenv("GOWA_COMPILE_BUDGET_US") ? std::atoi(std::getenv("GOWA_COMPILE_BUDGET_US")) : 2000);
    return g_compile_frame.sync < budget;
}

struct SyncTimer {
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    ~SyncTimer() { g_compile_frame.sync += std::chrono::steady_clock::now() - t0; }
};

struct CompileTimer {
    std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    ~CompileTimer() { g_compile_frame.time += std::chrono::steady_clock::now() - t0; }
};

struct Stats {
    uint64_t draws = 0;
    uint64_t skipped = 0;
    uint64_t vertices = 0;
    uint64_t pipelines = 0;
    uint64_t uploads = 0;
    uint64_t draw_ticks = 0;
    uint64_t tex_ticks = 0;
    uint64_t present_ticks = 0;
    uint64_t phase[8] = {};
    uint64_t copies = 0;
    uint64_t copy_bytes = 0;
    uint64_t redirects = 0;
    uint64_t hash_bytes = 0;
    uint64_t hash_count = 0;
    uint64_t hash_ticks = 0;
    uint64_t upload_frame = 0;
    uint64_t upload_bytes = 0;
    uint64_t pool_hits = 0;
    uint64_t image_allocs = 0;
    uint64_t textures_freed = 0;
    uint64_t watch_skips = 0;
    uint64_t blit_fast = 0;
    uint64_t blit_slow = 0;
    uint64_t complete_ticks = 0;
    uint64_t copy_ticks = 0;
    /* perf/vtxcache: decode d attributs (chemin generique uniquement). */
    uint64_t vtx_hits = 0, vtx_miss = 0, vtx_decodes = 0;
    uint64_t vtx_hash_bytes = 0, vtx_hash_ticks = 0, vtx_dec_ticks = 0, vtx_mem_ticks = 0;
    uint64_t vtx_saved_bytes = 0;
} g_stats;
Stats g_slow_prev;

uint64_t ticks() { return __rdtsc(); }

double tick_hz() {
    static const double hz = [] {
        uint64_t q0 = host::qpc(), t0 = __rdtsc();
        while (host::qpc() - q0 < host::qpf() / 200) _mm_pause();
        uint64_t q1 = host::qpc(), t1 = __rdtsc();
        return double(t1 - t0) * double(host::qpf()) / double(q1 - q0);
    }();
    return hz;
}

/* PS3BASE_UBUILD_PROBE: cost in ns of each sub-block of the four uniform
 * blocks draw() builds, plus the counters saying which of them actually
 * changed since the previous draw. Samples are buffered and written as CSV in
 * chunks and at exit, so the draw path itself never opens or writes a file.
 * Off by default: six ticks() per draw when on, nothing when off. */
struct UBuildSample {
    uint32_t ns[9];   /* vp copy, vs build, vs upload, lits build, lits upload, fs build, fs upload, publish, vp ring alloc */
    uint32_t nlits;
    uint32_t flags;   /* 1 vp copied, 2 vs reused, 4 lits reused, 8 fs reused */
    uint32_t dwords;  /* g_vp_constants words the title rewrote before this draw */
    uint32_t frame;   /* frame_serial of the draw */
};
struct UBuildProbe {
    bool on = false;
    double hz = 1.0;
    UBuildSample s[1 << 15];
    uint32_t n = 0;
    uint64_t draws = 0;
    uint64_t sum[9] = {};
    uint64_t vp_copy = 0, vs_reuse = 0, lits_reuse = 0, fs_reuse = 0;
    uint64_t dwords = 0, dlo = 468 * 4, dhi = 0, dspan_max = 0;
    FILE* f = nullptr;
};
bool g_ubuild_on = false;   /* probe enabled; keeps the counters off the hot path otherwise */
UBuildProbe& ubuild_probe();
void ubuild_probe_flush();
void vp_probe_words(uint32_t idx, const void* next, size_t words);
static inline uint32_t ubuild_ns(uint64_t t0, uint64_t t1) {
    return uint32_t(double(t1 - t0) * 1e9 / ubuild_probe().hz);
}
UBuildProbe& ubuild_probe() {
    static UBuildProbe p;
    static bool init = false;
    if (!init) {
        init = true;
        p.on = std::getenv("PS3BASE_UBUILD_PROBE") != nullptr;
        g_ubuild_on = p.on;
        if (p.on) {
            p.hz = tick_hz();
            const char* path = std::getenv("PS3BASE_UBUILD_CSV");
            if (path) p.f = std::fopen(path, "a");
            if (p.f && std::ftell(p.f) == 0)
                std::fprintf(p.f, "vp_ns,vs_build_ns,vs_up_ns,lits_build_ns,lits_up_ns,fs_build_ns,fs_up_ns,pub_ns,vpalloc_ns,nlits,flags,dwords,frame\n");
            std::atexit(ubuild_probe_flush);
        }
    }
    return p;
}
void ubuild_probe_flush() {
    UBuildProbe& p = ubuild_probe();
    if (!p.on || !p.f) return;
    for (uint32_t i = 0; i < p.n; i++) {
        const UBuildSample& s = p.s[i];
        std::fprintf(p.f, "%u,%u,%u,%u,%u,%u,%u,%u,%u,0x%x,%u,%u,%u\n", s.ns[0], s.ns[1], s.ns[2], s.ns[3], s.ns[4], s.ns[5], s.ns[6], s.ns[7], s.ns[8], s.nlits, s.flags, s.dwords, s.frame);
    }
    p.n = 0;
    std::fflush(p.f);
}
/* PS3BASE_UBUILD_VERIFY counters. Only the draw path writes them and only the
 * exit report reads them, so a plain uint64_t is enough (RSX thread only). */
uint64_t g_ubuild_verify_draws = 0;
uint64_t g_ubuild_verify_lits = 0;
uint64_t g_ubuild_verify_lits_bad = 0;
uint64_t g_ubuild_verify_vp_bad = 0;
void ubuild_verify_report() {
    LOG_INFO("rsx", "ubuild verify: %llu vp blocks, %llu literal blocks checked, mismatches %llu and %llu", (unsigned long long)g_ubuild_verify_draws,
             (unsigned long long)g_ubuild_verify_lits, (unsigned long long)g_ubuild_verify_vp_bad, (unsigned long long)g_ubuild_verify_lits_bad);
}

void vp_probe_words(uint32_t idx, const void* next, size_t words) {
    UBuildProbe& p = ubuild_probe();
    if (!p.on) return;
    const uint32_t* a = static_cast<const uint32_t*>(next);
    for (size_t i = 0; i < words; i++) {
        if (g_vp_constants[idx + i] == a[i]) continue;
        p.dwords++;
        if (idx + i < p.dlo) p.dlo = idx + i;
        if (idx + i >= p.dhi) p.dhi = idx + i + 1;
    }
}

uint32_t R(uint32_t method) { return g_regs[(method >> 2) & 0x3FFF]; }
float RF(uint32_t method) {
    float f;
    uint32_t v = R(method);
    std::memcpy(&f, &v, 4);
    return f;
}

uint64_t fnv(const void* data, size_t size, uint64_t h = 1469598103934665603ull) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; i++) {
        h ^= p[i];
        h *= 1099511628211ull;
    }
    return h;
}

#if defined(__wasm__)
/* wasm32 has no AVX2. This is a content hash used to detect change; it only has to
 * be deterministic, not to match the AVX2 lane values, so the portable version
 * below is a correct substitute. Same mixing constants, same tail. */
uint64_t fast_hash(const uint8_t* p, size_t size) {
    uint64_t a = 0x9E3779B97F4A7C15ull ^ size;
    uint64_t b = 0xC2B2AE3D27D4EB4Full;
    size_t i = 0;
    for (; i + 64 <= size; i += 64) {
        uint64_t wa[4], wb[4];
        std::memcpy(wa, p + i, 32);
        std::memcpy(wb, p + i + 32, 32);
        for (int l = 0; l < 4; l++) {
            a ^= wa[l];
            b ^= wb[l];
            a = (a * 0x9E3779B1ull) + (a >> 29);
            b = (b * 0x9E3779B1ull) + (b >> 29);
        }
    }
    uint64_t h = 0x9E3779B97F4A7C15ull;
    for (int l = 0; l < 4; l++) {
        h = (h ^ (a >> (l * 8))) * 0xFF51AFD7ED558CCDull;
        h = (h ^ (b >> (l * 8))) * 0xFF51AFD7ED558CCDull;
        h ^= h >> 29;
    }
    for (; i < size; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}
#else
uint64_t fast_hash(const uint8_t* p, size_t size) {
    const __m256i k = _mm256_set1_epi64x(0x9E3779B1ll);
    __m256i a = _mm256_set1_epi64x(static_cast<long long>(0x9E3779B97F4A7C15ull ^ size));
    __m256i b = _mm256_set1_epi64x(static_cast<long long>(0xC2B2AE3D27D4EB4Full));
    size_t i = 0;
    for (; i + 64 <= size; i += 64) {
        a = _mm256_xor_si256(a, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p + i)));
        b = _mm256_xor_si256(b, _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p + i + 32)));
        a = _mm256_add_epi64(_mm256_mul_epu32(a, k), _mm256_srli_epi64(a, 29));
        b = _mm256_add_epi64(_mm256_mul_epu32(b, k), _mm256_srli_epi64(b, 29));
    }
    alignas(32) uint64_t la[4], lb[4];
    _mm256_store_si256(reinterpret_cast<__m256i*>(la), a);
    _mm256_store_si256(reinterpret_cast<__m256i*>(lb), b);
    uint64_t h = 0x9E3779B97F4A7C15ull;
    for (int l = 0; l < 4; l++) {
        h = (h ^ la[l]) * 0xFF51AFD7ED558CCDull;
        h = (h ^ lb[l]) * 0xFF51AFD7ED558CCDull;
        h ^= h >> 29;
    }
    for (; i < size; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h;
}
#endif  /* __wasm__ */

bool readable(uint32_t ea, uint64_t size) { return vm::range_mapped(ea, size); }

float half_to_float(uint16_t h) {
#if defined(__wasm__)
    /* No _cvtsh_ss in wasm32: expand the half by hand (exact for all halves). */
    const uint32_t sign = uint32_t(h & 0x8000u) << 16;
    uint32_t exp = (h >> 10) & 0x1Fu;
    uint32_t mant = h & 0x3FFu;
    uint32_t bits;
    if (exp == 0) {
        if (mant == 0) {
            bits = sign;
        } else {
            exp = 127 - 15 + 1;
            while (!(mant & 0x400u)) { mant <<= 1; exp--; }
            mant &= 0x3FFu;
            bits = sign | (exp << 23) | (mant << 13);
        }
    } else if (exp == 31) {
        bits = sign | 0x7F800000u | (mant << 13);
    } else {
        bits = sign | ((exp + 112) << 23) | (mant << 13);
    }
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
#else
    return _cvtsh_ss(h);
#endif
}

VkShaderModule make_module(const std::vector<uint32_t>& spirv) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = spirv.size() * 4;
    ci.pCode = spirv.data();
    VkShaderModule m = VK_NULL_HANDLE;
    vkCreateShaderModule(vk().device, &ci, nullptr, &m);
    return m;
}

void dump_failure(const char* prefix, uint64_t h, const std::string& glsl, const std::string& log) {
    char fn[64];
    std::snprintf(fn, sizeof fn, "%s_%016llx.glsl", prefix, static_cast<unsigned long long>(h));
    if (FILE* f = std::fopen(fn, "w")) {
        std::fputs(glsl.c_str(), f);
        std::fputs("\n/*\n", f);
        std::fputs(log.c_str(), f);
        std::fputs("\n*/\n", f);
        std::fclose(f);
    }
}

class CompilePool {
public:
    void submit(std::function<void()> job) {
        std::call_once(started_, [this] {
            for (int i = 0; i < 2; i++) {
                std::thread([this] {
#ifdef _WIN32
                    /* No pthread in the UWP DLL: the std::thread is already a
                     * native thread, and its stack is reserved by the CRT. The
                     * pthread dance below exists only for the Linux shader
                     * compiler and its 32 MiB stack. */
                    run();
#else
                    pthread_attr_t attr;
                    pthread_attr_init(&attr);
                    pthread_attr_setstacksize(&attr, 32 * 1024 * 1024);
                    pthread_t th;
                    pthread_create(&th, &attr, [](void* self) -> void* {
                        static_cast<CompilePool*>(self)->run();
                        return nullptr;
                    }, this);
                    pthread_attr_destroy(&attr);
                    pthread_detach(th);
#endif
                }).detach();
            }
        });
        {
            std::lock_guard<std::mutex> lock(m_);
            q_.push_back(std::move(job));
        }
        cv_.notify_one();
    }

private:
    void run() {
        host::set_thread_name("Shader compiler");
        placement::apply("shader");
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lock(m_);
                runtime::wait_poll(lock, [this] { return !q_.empty(); });
                job = std::move(q_.front());
                q_.pop_front();
            }
            job();
        }
    }

    std::once_flag started_;
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<std::function<void()>> q_;
};

CompilePool g_compile_pool;

bool async_compile() {
    static const bool on = [] {
        const char* e = std::getenv("GOWA_ASYNC_SHADERS");
        return !e || e[0] != '0';
    }();
    return on;
}

/* Build the WebGPU form of a program that already has its Vulkan module.
 * Called from BOTH the cache-hit path and finish_*, because a warm
 * shader_cache/ otherwise produced no wgpu module at all and the mirror
 * skipped every draw that used it.
 */
/* PS3BASE_SHADER_DUMP=<dir>: write the two GLSL variants of the same program side by
 * side (Vulkan target and wgpu target). Why: the Linux+Vulkan build renders the
 * scene and the wgpu mirror of the SAME draws paints nothing, with identical draw
 * inputs, correct viewport, no validation error and no depth/cull/texture cause --
 * so the remaining difference is the shader source itself, and it has to be read,
 * not guessed. */
void dump_shader_source(const char* dir, ShaderStage stage, uint64_t hash, const char* tag, const std::string& src) {
    char path[512];
    std::snprintf(path, sizeof path, "%s/%s_%016llx_%s.glsl", dir, stage == ShaderStage::Vertex ? "vp" : "fp",
                  static_cast<unsigned long long>(hash), tag);
    if (FILE* f = std::fopen(path, "w")) {
        std::fwrite(src.data(), 1, src.size(), f);
        std::fclose(f);
    }
}

template <typename Entry>
void wgpu_variant(ShaderStage stage, const std::string& glsl, Entry& e) {
    if (!wgpu::enabled() || !e.ok) return;
    if (const char* dir = std::getenv("PS3BASE_SHADER_DUMP")) {
        static std::atomic<int> n{0};
        if (n.fetch_add(1) < 240) dump_shader_source(dir, stage, e.hash, "wgpu", glsl);  /* 0.8.281.0: tout dumper pour l'analyse des ombres */
    }
    std::vector<uint32_t> w;
    std::string wlog;
    if (compile_glsl_wgpu(stage, glsl, w, wlog)) {
        e.spirv_wgpu = w;
    } else if (g_vp_failures++ < 20) {
        dump_failure("wgpu_fail", e.hash, glsl, wlog);
    }
}

void finish_vp(VpEntry& e, const std::string& glsl) {
    std::vector<uint32_t> spirv;
    std::string log;
    if (const char* dir = std::getenv("PS3BASE_SHADER_DUMP")) {
        static std::atomic<int> n{0};
        if (n.fetch_add(1) < 240) dump_shader_source(dir, ShaderStage::Vertex, e.hash, "vk", glsl);
    }
    e.ok = compile_glsl(ShaderStage::Vertex, glsl, spirv, log);
    if (e.ok) {
        e.module = make_module(spirv);
        e.spirv = spirv;
        if (!e.generation) { static std::atomic<uint64_t> next{1}; e.generation = next.fetch_add(1, std::memory_order_relaxed); }
        wgpu_variant(ShaderStage::Vertex, e.wgpu_glsl.empty() ? glsl : e.wgpu_glsl, e);
    }
    else if (g_vp_failures++ < 20) dump_failure("vp_fail", e.hash, glsl, log);
    e.ready.store(true, std::memory_order_release);
}

void finish_fp(FpEntry& e, const std::string& glsl) {
    std::vector<uint32_t> spirv;
    if (const char* dir = std::getenv("PS3BASE_SHADER_DUMP")) {
        static std::atomic<int> n{0};
        if (n.fetch_add(1) < 240) dump_shader_source(dir, ShaderStage::Fragment, e.hash, "vk", glsl);
    }
    std::string log;
    e.ok = compile_glsl(ShaderStage::Fragment, glsl, spirv, log);
    if (e.ok) {
        e.module = make_module(spirv);
        e.spirv = spirv;
        if (!e.generation) { static std::atomic<uint64_t> next{1}; e.generation = next.fetch_add(1, std::memory_order_relaxed); }
        wgpu_variant(ShaderStage::Fragment, e.wgpu_glsl.empty() ? glsl : e.wgpu_glsl, e);
    }
    else if (g_fp_failures++ < 20) dump_failure("fp_fail", e.hash, glsl, log);
    e.ready.store(true, std::memory_order_release);
}



template <typename Entry>
void compile_entry(Entry& e, ShaderStage stage, std::string glsl, void (*finish)(Entry&, const std::string&)) {
    if (!async_compile()) {
        finish(e, glsl);
        return;
    }
    if (sync_compile_budget()) {
        SyncTimer st;
        std::vector<uint32_t> spirv;
        if (load_cached_glsl(stage, glsl, spirv)) {
            e.ok = true;
            e.module = make_module(spirv);
            e.spirv = spirv;
            /* A shader_cache/ hit still needs the WebGPU form: the cached file
             * is the Vulkan module, and the wgpu one is keyed separately. Without
             * this a warm cache produced no wgpu module and the mirror skipped
             * every draw -- measured as 'no wgpu module for vp ... fp ...'. */
            wgpu_variant(stage, e.wgpu_glsl.empty() ? glsl : e.wgpu_glsl, e);
            e.ready.store(true, std::memory_order_release);
            return;
        }
    } else {
        g_compile_frame.deferred++;
    }
    g_compile_pool.submit([&e, glsl = std::move(glsl), finish] { finish(e, glsl); });
}

uint64_t g_vp_ucode_serial = 0;

/* The WebGPU form of the vertex program currently being built. Filled just
 * after the Vulkan decompile and read by vertex_program() when it fills the
 * entry, so the two forms always come from the same words. */
std::string g_vp_wgpu_glsl;

uint32_t g_vp_canon[544 * 4];
uint32_t g_vp_canon_start = 0;

bool vp_branch(uint32_t sca) { return sca == 0x09 || sca == 0x0A || sca == 0x11 || sca == 0x12; }

uint32_t vp_target(const uint32_t* w) { return (((w[0] >> 23) & 1) << 9) | ((w[2] & 0x3F) << 3) | ((w[3] >> 29) & 7); }

uint64_t hash_vertex_program(uint32_t start) {
    std::bitset<544> seen;
    uint32_t work[544];
    uint32_t nwork = 0;
    work[nwork++] = start;
    bool relocatable = true;
    while (nwork) {
        uint32_t s = work[--nwork];
        if (s < start) relocatable = false;
        while (s < 544 && !seen[s]) {
            seen[s] = true;
            const uint32_t* w = &g_vp_ucode[s * 4];
            if (vp_branch((w[1] >> 27) & 0x1F) && nwork < 544) work[nwork++] = vp_target(w);
            if (w[3] & 1) break;
            s++;
        }
    }
    uint32_t base = relocatable ? start : 0;
    std::memset(g_vp_canon, 0, sizeof g_vp_canon);
    for (uint32_t s = 0; s < 544; s++) {
        if (!seen[s]) continue;
        uint32_t* d = &g_vp_canon[(s - base) * 4];
        std::memcpy(d, &g_vp_ucode[s * 4], 16);
        if (base && vp_branch((d[1] >> 27) & 0x1F)) {
            uint32_t t = vp_target(d) - base;
            d[0] = (d[0] & ~(1u << 23)) | (((t >> 9) & 1) << 23);
            d[2] = (d[2] & ~0x3Fu) | ((t >> 3) & 0x3F);
            d[3] = (d[3] & ~(7u << 29)) | ((t & 7) << 29);
        }
    }
    g_vp_canon_start = start - base;
    uint64_t h = 1469598103934665603ull ^ g_vp_canon_start;
    for (uint32_t s = 0; s < 544; s++) {
        if (!seen[s]) continue;
        uint32_t r = s - base;
        h = fnv(&r, 4, h);
        h = fnv(&g_vp_canon[r * 4], 16, h);
    }
    return h;
}

VpEntry* vertex_program() {
    uint32_t start = R(TRANSFORM_PROGRAM_START);
    static std::unordered_map<uint32_t, std::pair<uint64_t, VpEntry*>> recent;
    auto rit = recent.find(start);
    if (rit != recent.end() && rit->second.first == g_vp_ucode_serial) return rit->second.second;
    uint64_t h = hash_vertex_program(start);
    auto it = g_vp_cache.find(h);
    if (it != g_vp_cache.end()) {
        recent[start] = {g_vp_ucode_serial, &it->second};
        return &it->second;
    }
    CompileTimer ct;
    g_compile_frame.vp++;
    VpEntry& e = g_vp_cache[h];
    e.hash = h;
    if (async_compile() && !sync_compile_budget()) {
        g_compile_frame.deferred++;
        recent[start] = {g_vp_ucode_serial, &e};
        std::vector<uint32_t> canon(g_vp_canon, g_vp_canon + 544 * 4);
        g_compile_pool.submit([&e, canon = std::move(canon), st = g_vp_canon_start] {
            VertexProgramInfo vp = decompile_vertex_program(canon.data(), st);
            /* 0.8.106.0 FLIP Y PERDU (voie async): le GLSL wgpu (avec -xy.y) etait
             * ecrit dans la globale partagee g_vp_wgpu_glsl mais jamais recopie
             * dans e.wgpu_glsl, donc finish_vp retombait sur le GLSL Vulkan sans
             * flip -> monde retourne quand un programme VP monde est compile en
             * arriere-plan (budget sync depasse), CJ/HUD droits car passes sync
             * ou 2D. Copie directe dans l'entree, comme la voie fragment. */
            if (wgpu::enabled() && vp.valid) e.wgpu_glsl = decompile_vertex_program_wgpu(canon.data(), st).glsl;
            e.inputs = vp.input_mask | 1u;
            if (vp.valid) finish_vp(e, vp.glsl);
            else e.ready.store(true, std::memory_order_release);
        });
        return &e;
    }
    VertexProgramInfo vp;
    {
        SyncTimer st;
        vp = decompile_vertex_program(g_vp_canon, g_vp_canon_start);
        if (wgpu::enabled() && vp.valid) g_vp_wgpu_glsl = decompile_vertex_program_wgpu(g_vp_canon, g_vp_canon_start).glsl;
    }
    e.inputs = vp.input_mask | 1u;
    /* The wgpu form of this program, decompiled in the same call above from the
     * same words. Carried on the entry so the compile worker reaches it without
     * decompiling a second time. */
    e.wgpu_glsl = g_vp_wgpu_glsl;
    g_vp_wgpu_glsl.clear();
    if (vp.valid) {
        compile_entry(e, ShaderStage::Vertex, vp.glsl, finish_vp);
    } else {
        if (g_vp_failures++ < 20) dump_failure("vp_fail", h, vp.glsl, "");
        e.ready.store(true, std::memory_order_release);
    }
    if (std::getenv("GOWA_SHADER_DUMP")) {
        std::string words;
        for (uint32_t k = start; k < 544; k++) {
            char b[64];
            std::snprintf(b, sizeof b, "%u: %08x %08x %08x %08x\n", k, g_vp_ucode[k * 4], g_vp_ucode[k * 4 + 1], g_vp_ucode[k * 4 + 2], g_vp_ucode[k * 4 + 3]);
            words += b;
            if (g_vp_ucode[k * 4 + 3] & 1) break;
        }
        dump_failure("vp", h, vp.glsl, words);
    }
    LOG_INFO("rsx", "vertex program %016llx start %u: %s (%zu seen, %u failures)", static_cast<unsigned long long>(h), start, !e.ready ? "queued" : e.ok ? "ok" : "FAILED", g_vp_cache.size(), g_vp_failures.load());
    return &e;
}

uint32_t texture_dims() {
    uint32_t d = 0;
    for (uint32_t u = 0; u < 16; u++) {
        uint32_t f = R(TEXTURE_BASE + 4 + u * 0x20);
        uint32_t dim = (f >> 4) & 0xF;
        uint32_t v = dim == 1 ? 0 : dim == 3 ? 3 : (f & 4) ? 2 : 1;
        d |= v << (u * 2);
    }
    return d;
}

uint32_t color_mask_bits() {
    switch (R(SURFACE_COLOR_TARGET)) {
    case 0x01: return 1;
    case 0x02: return 2;
    case 0x13: return 3;
    case 0x17: return 7;
    case 0x1F: return 15;
    default: return 0;
    }
}

uint32_t mrt_count() {
    uint32_t m = color_mask_bits();
    uint32_t n = 0;
    for (uint32_t i = 0; i < 4; i++) n += (m >> i) & 1;
    return n ? n : 1;
}

uint32_t fp_address() {
    uint32_t prog = R(SHADER_PROGRAM);
    return lv2::rsx_address(prog & ~3u, (prog & 3) - 1);
}

struct FpFast {
    uint64_t program_hash = 0;
    uint64_t h = 0;
    uint32_t texture_mask = 0;
    uint32_t slots = 0;
    std::vector<uint8_t> skip;
    std::vector<uint8_t> bytes;
    FpEntry* entry = nullptr;
};

std::unordered_map<uint32_t, FpFast> g_fp_fast;

bool fp_fast_valid(const FpFast& f, uint32_t ea) {
    if (!readable(ea, uint64_t(f.slots) * 16)) return false;
    const uint8_t* p = vm::ptr(ea);
    for (uint32_t i = 0; i < f.slots; i++) {
        if (f.skip[i]) continue;
        if (std::memcmp(p + i * 16, f.bytes.data() + i * 16, 16) != 0) return false;
    }
    return true;
}

FragmentProgramKey fp_key(uint32_t texture_mask) {
    FragmentProgramKey key;
    key.control = R(SHADER_CONTROL) & 0xCE;
    uint32_t dims = texture_dims();
    for (uint32_t u = 0; u < 16; u++) {
        if (!(texture_mask & (1u << u))) continue;
        key.texture_dims |= dims & (3u << (u * 2));
        uint32_t tfmt = R(TEXTURE_BASE + 4 + u * 0x20);
        if (tfmt & 0x4000) key.unnormalized |= 1u << u;
        uint32_t tcode = ((tfmt >> 8) & 0xFF) & ~0x60u;
        uint32_t tzf = (R(TEXTURE_BASE + 8 + u * 0x20) >> 28) & 7;
        if (tcode >= 0x90 && tcode <= 0x93 && tzf != 0 && tzf != 7) key.shadow |= 1u << u;
    }
    key.mrt_count = mrt_count();
    return key;
}

uint64_t fp_key_hash(uint64_t program_hash, const FragmentProgramKey& key) {
    return program_hash ^ (uint64_t(key.control) << 1) ^ (uint64_t(key.texture_dims) * 0x9E3779B97F4A7C15ull) ^ (uint64_t(key.mrt_count) << 40) ^ (uint64_t(key.unnormalized) * 0xC2B2AE3D27D4EB4Full) ^
           (uint64_t(key.shadow) << 48);
}

FpEntry* fragment_program(uint32_t ea) {
    if (!ea) return nullptr;
    auto fit = g_fp_fast.find(ea);
    if (fit != g_fp_fast.end() && fp_fast_valid(fit->second, ea)) {
        uint64_t fh = fp_key_hash(fit->second.program_hash, fp_key(fit->second.texture_mask));
        if (fh == fit->second.h) return fit->second.entry;
        auto cit = g_fp_cache.find(fh);
        if (cit != g_fp_cache.end()) {
            fit->second.h = fh;
            fit->second.entry = &cit->second;
            return &cit->second;
        }
    }
    FpWordReader read = [ea](uint32_t i) {
        uint32_t v = vm::read32(ea + i * 4);
        return (v << 16) | (v >> 16);
    };
    FragmentProgramInfo a = analyse_fragment_program(read);
    if (!a.valid) return nullptr;
    FragmentProgramKey key = fp_key(a.texture_mask);
    uint64_t h = fp_key_hash(a.hash, key);
    auto remember = [&](FpEntry* e) {
        uint32_t slots = a.start_slot + a.length_slots;
        if (!slots || slots > 4096 || !readable(ea, uint64_t(slots) * 16)) return;
        FpFast& f = g_fp_fast[ea];
        f.program_hash = a.hash;
        f.h = h;
        f.texture_mask = a.texture_mask;
        f.slots = slots;
        f.skip.assign(slots, 0);
        for (uint32_t ls : a.literal_slots) {
            if (a.start_slot + ls < slots) f.skip[a.start_slot + ls] = 1;
        }
        f.bytes.assign(vm::ptr(ea), vm::ptr(ea) + size_t(slots) * 16);
        f.entry = e;
    };
    auto it = g_fp_cache.find(h);
    if (it != g_fp_cache.end()) {
        remember(&it->second);
        return &it->second;
    }
    CompileTimer ct;
    g_compile_frame.fp++;
    FpEntry& e = g_fp_cache[h];
    e.hash = h;
    if (async_compile() && !sync_compile_budget()) {
        g_compile_frame.deferred++;
        e.textures = a.texture_mask;
        e.dims = key.texture_dims;
        uint32_t words = (a.start_slot + a.length_slots) * 4;
        std::vector<uint32_t> code(words);
        for (uint32_t i = 0; i < words; i++) code[i] = read(i);
        remember(&e);
        /* The async path needs the hash too: without it the decompiler cannot
         * tell which shader it is compiling, and a hash-gated override (or a
         * dump keyed on the hash) silently does nothing on this path. */
        key.hash = h;
        g_compile_pool.submit([&e, code = std::move(code), key] {
            FpWordReader r = [&code](uint32_t i) { return i < code.size() ? code[i] : 0u; };
            FragmentProgramInfo fp = decompile_fragment_program(r, key);
            if (wgpu::enabled() && fp.valid) {
                FragmentProgramInfo w = decompile_fragment_program_wgpu(r, key);
                if (w.valid && w.texture_mask == fp.texture_mask && w.literal_slots.size() == fp.literal_slots.size()) e.wgpu_glsl = w.glsl;
            }
            e.literal_slots = fp.literal_slots;
            e.start_slot = fp.start_slot;
            e.textures = fp.texture_mask;
            if (fp.valid) finish_fp(e, fp.glsl);
            else e.ready.store(true, std::memory_order_release);
        });
        return &e;
    }
    FragmentProgramInfo fp;
    {
        SyncTimer st;
        key.hash = h;
        fp = decompile_fragment_program(read, key);
        /* The WebGPU form of the same program: split samplers, so the SPIR-V has
         * no OpTypeSampledImage for naga to reject. Compiled from the same words
         * and key, so the only difference is the binding form. */
        FragmentProgramInfo fp_wgpu;
        if (wgpu::enabled()) {
            fp_wgpu = decompile_fragment_program_wgpu(read, key);
            /* Compare like with like: the two decompiles must agree on
             * everything except the sampler spelling. A different texture mask
             * or literal list would mean the two programs diverge, and then a
             * pixel difference would no longer be attributable to the API. */
            if (fp_wgpu.valid && (fp_wgpu.texture_mask != fp.texture_mask || fp_wgpu.literal_slots.size() != fp.literal_slots.size())) {
                LOG_WARN("wgpu", "program %016llx: wgpu variant disagrees with vulkan variant (tex 0x%x/0x%x lits %zu/%zu)",
                         (unsigned long long)fp_wgpu.hash, fp_wgpu.texture_mask, fp.texture_mask, fp_wgpu.literal_slots.size(), fp.literal_slots.size());
                fp_wgpu.valid = false;
            }
        }
        if (fp_wgpu.valid) e.wgpu_glsl = fp_wgpu.glsl;
    }
    e.literal_slots = fp.literal_slots;
    e.start_slot = fp.start_slot;
    e.textures = fp.texture_mask;
    e.dims = key.texture_dims;
    if (std::getenv("GOWA_SHADER_DUMP")) dump_failure("fp", h, fp.glsl, "");
    /* PS3BASE_FP_DUMP=<hex>: always write the GLSL of this fragment program, so a
     * shader already in the cache still lands on disk. */
    if (const char* want = std::getenv("PS3BASE_FP_DUMP")) {
        if (std::strtoull(want, nullptr, 16) == h) {
            dump_failure("fpwanted", h, fp.glsl, "");
            /* The WebGPU variant, so the split-sampler form is inspectable. */
            if (!e.wgpu_glsl.empty()) dump_failure("fpgpu", h, e.wgpu_glsl, "");
        }
    }
    if (fp.valid) {
        compile_entry(e, ShaderStage::Fragment, fp.glsl, finish_fp);
    } else {
        if (g_fp_failures++ < 20) dump_failure("fp_fail", h, fp.glsl, "");
        e.ready.store(true, std::memory_order_release);
    }
    LOG_INFO("rsx", "fragment program %016llx at 0x%08x (%u slots, %zu literals): %s (%zu seen, %u failures)", static_cast<unsigned long long>(h), ea, fp.length_slots,
             fp.literal_slots.size(), !e.ready ? "queued" : e.ok ? "ok" : "FAILED", g_fp_cache.size(), g_fp_failures.load());
    return &e;
}

VkFormat color_format(uint32_t fmt) {
    switch (fmt & 0x1F) {
    case 0x1: case 0x2: return VK_FORMAT_A1R5G5B5_UNORM_PACK16;
    case 0x3: return VK_FORMAT_R5G6B5_UNORM_PACK16;
    case 0x9: return VK_FORMAT_R8_UNORM;
    case 0xA: return VK_FORMAT_R8G8_UNORM;
    case 0xB: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case 0xC: return VK_FORMAT_R32G32B32A32_SFLOAT;
    case 0xD: return VK_FORMAT_R32_SFLOAT;
    case 0xE: case 0xF: case 0x10: return VK_FORMAT_R8G8B8A8_UNORM;
    default: return VK_FORMAT_B8G8R8A8_UNORM;
    }
}

VkFormat depth_format(uint32_t fmt) { return ((fmt >> 5) & 7) == 1 ? VK_FORMAT_D16_UNORM : VK_FORMAT_D24_UNORM_S8_UINT; }

VkImageView make_view(VkImage image, VkFormat format, VkImageViewType type, VkImageAspectFlags aspect, VkComponentMapping mapping, uint32_t levels, uint32_t layers) {
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = image;
    vi.viewType = type;
    vi.format = format;
    vi.components = mapping;
    vi.subresourceRange = {aspect, 0, levels, 0, layers};
    VkImageView v = VK_NULL_HANDLE;
    vkCreateImageView(vk().device, &vi, nullptr, &v);
    return v;
}

struct MemBlock {
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint32_t type = 0;
    VkDeviceSize size = 0;
    std::map<VkDeviceSize, VkDeviceSize> free;
};

struct SubAlloc {
    MemBlock* block;
    VkDeviceSize offset;
    VkDeviceSize size;
};

std::vector<std::unique_ptr<MemBlock>> g_mem_blocks;
std::unordered_map<VkImage, SubAlloc> g_suballocs;
constexpr VkDeviceSize kBlockSize = VkDeviceSize(128) << 20;

bool suballocate(MemBlock& b, VkDeviceSize size, VkDeviceSize align, VkDeviceSize& out) {
    for (auto it = b.free.begin(); it != b.free.end(); ++it) {
        VkDeviceSize o = (it->first + align - 1) & ~(align - 1);
        VkDeviceSize end = it->first + it->second;
        if (o + size > end) continue;
        VkDeviceSize start = it->first;
        b.free.erase(it);
        if (o > start) b.free[start] = o - start;
        if (o + size < end) b.free[o + size] = end - (o + size);
        out = o;
        return true;
    }
    return false;
}

void release_range(MemBlock& b, VkDeviceSize offset, VkDeviceSize size) {
    auto it = b.free.emplace(offset, size).first;
    auto next = std::next(it);
    if (next != b.free.end() && it->first + it->second == next->first) {
        it->second += next->second;
        b.free.erase(next);
    }
    if (it != b.free.begin()) {
        auto prev = std::prev(it);
        if (prev->first + prev->second == it->first) {
            prev->second += it->second;
            b.free.erase(it);
        }
    }
}

bool allocate_image(const VkImageCreateInfo& ii, VkImage& image, VkDeviceMemory& memory) {
    const VkCtx& c = vk();
    if (vkCreateImage(c.device, &ii, nullptr, &image) != VK_SUCCESS) return false;
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(c.device, image, &req);
    uint32_t type = find_memory(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (req.size <= kBlockSize / 4) {
        VkDeviceSize align = std::max<VkDeviceSize>(req.alignment, 256);
        for (auto& b : g_mem_blocks) {
            VkDeviceSize off;
            if (b->type != type || !suballocate(*b, req.size, align, off)) continue;
            vkBindImageMemory(c.device, image, b->memory, off);
            memory = b->memory;
            g_suballocs[image] = {b.get(), off, req.size};
            return true;
        }
        auto b = std::make_unique<MemBlock>();
        VkMemoryAllocateInfo bi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        bi.allocationSize = kBlockSize;
        bi.memoryTypeIndex = type;
        if (vkAllocateMemory(c.device, &bi, nullptr, &b->memory) == VK_SUCCESS) {
            b->type = type;
            b->size = kBlockSize;
            b->free[0] = kBlockSize;
            VkDeviceSize off = 0;
            suballocate(*b, req.size, align, off);
            vkBindImageMemory(c.device, image, b->memory, off);
            memory = b->memory;
            g_suballocs[image] = {b.get(), off, req.size};
            g_mem_blocks.push_back(std::move(b));
            return true;
        }
    }
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = type;
    if (vkAllocateMemory(c.device, &ai, nullptr, &memory) != VK_SUCCESS) return false;
    vkBindImageMemory(c.device, image, memory, 0);
    return true;
}

void free_image(VkImage image, VkDeviceMemory memory) {
    const VkCtx& c = vk();
    vkDestroyImage(c.device, image, nullptr);
    auto it = g_suballocs.find(image);
    if (it != g_suballocs.end()) {
        release_range(*it->second.block, it->second.offset, it->second.size);
        g_suballocs.erase(it);
        return;
    }
    vkFreeMemory(c.device, memory, nullptr);
}

void end_pass();
void transition(Surface* s, VkImageLayout to);

VkFormat srgb_variant(VkFormat f) {
    if (f == VK_FORMAT_B8G8R8A8_UNORM) return VK_FORMAT_B8G8R8A8_SRGB;
    if (f == VK_FORMAT_R8G8B8A8_UNORM) return VK_FORMAT_R8G8B8A8_SRGB;
    return f;
}

Surface* surface(uint32_t offset, VkFormat format, uint32_t w, uint32_t h, bool depth, bool main = false, uint32_t pitch = 0) {
    auto key = std::make_tuple(main ? (offset | 0x80000000u) : offset, format, pitch);
    auto it = g_surfaces.find(key);
    Surface* old = it != g_surfaces.end() ? it->second.get() : nullptr;
    if (old && old->width >= w && old->height >= h) return old;
    uint32_t nw = old ? std::max(old->width, w) : w, nh = old ? std::max(old->height, h) : h;
    auto s = std::make_unique<Surface>();
    s->offset = offset;
    s->main = main;
    s->pitch = pitch;
    s->width = nw;
    s->height = nh;
    s->scale = main ? 1.0f : res_scale();
    s->iw = up(nw, s->scale);
    s->ih = up(nh, s->scale);
    s->format = format;
    s->aspect = depth ? (format == VK_FORMAT_D16_UNORM ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT) : VK_IMAGE_ASPECT_COLOR_BIT;
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format;
    ii.extent = {s->iw, s->ih, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
               (depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    if (!depth && srgb_variant(format) != format) ii.flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
    /* A target is a place in guest video memory first and a Vulkan image second.
     * Without a Vulkan device the image cannot exist -- and that used to mean no
     * target at all, so every draw was skipped (measured on a Series X: 1777 of
     * them, 'no target', with perfectly good registers). The memory view is what
     * the decoder and the wgpu backend actually use. */
    const bool vk_ok = gpu::enabled();
    if (vk_ok) {
        if (!allocate_image(ii, s->image, s->memory)) return nullptr;
        s->view = make_view(s->image, format, VK_IMAGE_VIEW_TYPE_2D, s->aspect, {}, 1, 1);
    } else {
        s->mem = vm::ptr(vm::region_bases().video + offset);
    }
    LOG_INFO("rsx", "new %s surface at %s 0x%x %ux%u format %d pitch 0x%x%s", depth ? "depth" : "color", main ? "main" : "local", offset, nw, nh, int(format), pitch, old ? " (grown)" : "");
    Surface* raw = s.get();
    if (old && vk_ok) {
        end_pass();
        transition(old, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        transition(raw, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageCopy c{};
        c.srcSubresource = {old->aspect, 0, 0, 1};
        c.dstSubresource = {raw->aspect, 0, 0, 1};
        c.extent = {std::min(old->iw, raw->iw), std::min(old->ih, raw->ih), 1};
        vkCmdCopyImage(frame_cmd(), old->image, old->layout, raw->image, raw->layout, 1, &c);
        raw->generation = old->generation + 1;
        raw->dirty = old->dirty;
        for (auto t = g_temps.begin(); t != g_temps.end();) {
            if (std::get<0>(t->first) == old) t = g_temps.erase(t);
            else ++t;
        }
        g_retired_surfaces.emplace_back(frame_serial(), std::move(it->second));
        g_surfaces.erase(it);
        g_surfaces_version++;
    }
    if (atlas_trace() && overlaps_atlas(offset, uint64_t(w) * h * 4)) {
        LOG_INFO("atlas", "render target LOCAL off 0x%x %ux%u fmt %d pitch %u depth %d main %d COVERS ATLAS",
                 offset, w, h, int(format), pitch, depth ? 1 : 0, main ? 1 : 0);
    }
    g_surfaces[key] = std::move(s);
    g_surfaces_version++;
    return raw;
}

void destroy_surface(Surface* s) {
    const VkCtx& c = vk();
    for (auto& [k, v] : s->sample_views) vkDestroyImageView(c.device, v, nullptr);
    vkDestroyImageView(c.device, s->view, nullptr);
    free_image(s->image, s->memory);
}

void destroy_temp(TempImage* t) {
    const VkCtx& c = vk();
    for (auto& [k, v] : t->views) vkDestroyImageView(c.device, v, nullptr);
    free_image(t->image, t->memory);
}

void collect_garbage() {
    uint64_t serial = frame_serial();
    const VkCtx& c = vk();
    for (auto it = g_textures.begin(); it != g_textures.end();) {
        if (serial > it->second->last_used + 240) {
            vkDestroyImageView(c.device, it->second->view, nullptr);
            it->second->view = VK_NULL_HANDLE;
            g_retired_textures.emplace_back(serial, std::move(it->second));
            it = g_textures.erase(it);
            g_stats.textures_freed++;
        } else {
            ++it;
        }
    }
    for (auto it = g_retired_textures.begin(); it != g_retired_textures.end();) {
        if (serial > it->first + 4) {
            std::vector<PooledImage>& pool = g_image_pool[it->second->pool_key];
            VkMemoryRequirements req{};
            vkGetImageMemoryRequirements(c.device, it->second->image, &req);
            if (g_pool_bytes + req.size <= (VkDeviceSize(512) << 20)) {
                pool.push_back({it->second->image, it->second->memory, req.size});
                g_pool_bytes += req.size;
            } else {
                free_image(it->second->image, it->second->memory);
            }
            it = g_retired_textures.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = g_retired_surfaces.begin(); it != g_retired_surfaces.end();) {
        if (serial > it->first + 4) {
            destroy_surface(it->second.get());
            it = g_retired_surfaces.erase(it);
        } else {
            ++it;
        }
    }
    uint64_t temp_bytes = 0;
    for (auto it = g_temps.begin(); it != g_temps.end();) {
        if (serial > it->second->last_used + 8) {
            destroy_temp(it->second.get());
            it = g_temps.erase(it);
        } else {
            temp_bytes += uint64_t(it->second->iw) * it->second->ih * 4;
            ++it;
        }
    }
    const uint64_t budget = uint64_t(256ull << 20) * uint64_t(std::ceil(res_scale() * res_scale()));
    while (temp_bytes > budget) {
        auto oldest = g_temps.end();
        for (auto it = g_temps.begin(); it != g_temps.end(); ++it) {
            if (serial <= it->second->last_used + 4) continue;
            if (oldest == g_temps.end() || it->second->last_used < oldest->second->last_used) oldest = it;
        }
        if (oldest == g_temps.end()) break;
        temp_bytes -= uint64_t(oldest->second->iw) * oldest->second->ih * 4;
        destroy_temp(oldest->second.get());
        g_temps.erase(oldest);
    }
}

/* The viewport scale/offset registers are IEEE floats stored in a 32-bit
 * register, not fixed point: shifting them gives nonsense (measured 0.000 for a
 * real scale). */
float as_float(uint32_t bits) { float f; std::memcpy(&f, &bits, sizeof f); return f; }
uint32_t clip_w() { return R(SURFACE_CLIP_HORIZONTAL) >> 16; }
uint32_t clip_h() { return R(SURFACE_CLIP_VERTICAL) >> 16; }

gpu::SmallVector<Surface*, 4> color_targets() {
    gpu::SmallVector<Surface*, 4> out;
    uint32_t w = clip_w(), h = clip_h();
    if (!w || !h) return out;
    VkFormat f = color_format(R(SURFACE_FORMAT));
    struct Slot { uint32_t bit; uint32_t offset_reg; uint32_t dma_reg; uint32_t pitch_reg; };
    const Slot slots[4] = {{1, SURFACE_COLOR_AOFFSET, CONTEXT_DMA_COLOR_A, 0x020C}, {2, SURFACE_COLOR_BOFFSET, CONTEXT_DMA_COLOR_B, 0x021C}, {4, SURFACE_COLOR_COFFSET, 0x01B4, 0x0280}, {8, SURFACE_COLOR_DOFFSET, 0x01B8, 0x0284}};
    uint32_t mask = color_mask_bits();
    for (const Slot& s : slots) {
        if (!(mask & s.bit)) continue;
        uint32_t dma = R(s.dma_reg);
        bool main = dma == CELL_GCM_LOCATION_LOCAL + 1;
        if (dma != CELL_GCM_LOCATION_LOCAL && !main) continue;
        if (Surface* surf = surface(R(s.offset_reg), f, w, h, false, main, R(s.pitch_reg))) out.push_back(surf);
    }
    return out;
}

Surface* depth_target() {
    uint32_t w = clip_w(), h = clip_h();
    uint32_t dma = R(CONTEXT_DMA_ZETA);
    bool main = dma == CELL_GCM_LOCATION_LOCAL + 1;
    if (!w || !h || !((R(SURFACE_FORMAT) >> 5) & 7) || (dma != CELL_GCM_LOCATION_LOCAL && !main)) return nullptr;
    return surface(R(SURFACE_ZETA_OFFSET), depth_format(R(SURFACE_FORMAT)), w, h, true, main, R(0x022C));
}

void end_pass() {
    if (!g_pass.active) return;
    vkCmdEndRendering(frame_cmd());
    g_pass.active = false;
}

void transition(Surface* s, VkImageLayout to) {
    if (s->layout == to) return;
    end_pass();
    image_barrier(frame_cmd(), s->image, s->aspect, s->layout, to);
    s->layout = to;
}

void begin_pass(const gpu::SmallVector<Surface*, 4>& colors, Surface* depth, uint32_t w, uint32_t h);
uint32_t g_draws_since_submit = 0;

struct DynState {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    uint64_t generation = 0;
    bool set = false;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkBuffer vb[16] = {};
    VkDeviceSize vo[16] = {}, vs[16] = {};
    VkBuffer ib = VK_NULL_HANDLE;
    VkDeviceSize ibo = 0;
    VkViewport viewport{};
    VkRect2D scissor{};
    float line = 0.0f;
    uint32_t bias_on = 0;
    uint32_t bias[2] = {};
    uint32_t blend = 0;
    uint32_t stencil[2][7] = {};
    uint32_t fixed[11] = {};
    uint32_t push_textures = 0;
    uint32_t push_images = 0;
    VkDescriptorImageInfo images[20] = {};
    VkDescriptorBufferInfo ubo[4] = {};
} g_dyn;
const bool g_no_state_cache = std::getenv("GOWA_NO_STATE_CACHE") != nullptr;

void clear(uint32_t mask) {
    if (g_trace) LOG_INFO("rsx", "trace clear 0x%x color 0x%x zeta 0x%x clip %ux%u target 0x%x scissor 0x%x 0x%x", mask, R(SURFACE_COLOR_AOFFSET), R(SURFACE_ZETA_OFFSET), clip_w(), clip_h(), R(SURFACE_COLOR_TARGET),
                      R(SCISSOR_HORIZONTAL), R(SCISSOR_VERTICAL));
    g_clears++;
    uint32_t w = clip_w(), h = clip_h();
    gpu::SmallVector<Surface*, 4> colors = color_targets();
    Surface* depth = depth_target();
    if (!w || !h || (colors.empty() && !depth)) return;
    uint32_t sx = R(SCISSOR_HORIZONTAL) & 0xFFFF, sw = R(SCISSOR_HORIZONTAL) >> 16;
    uint32_t sy = R(SCISSOR_VERTICAL) & 0xFFFF, sh = R(SCISSOR_VERTICAL) >> 16;
    uint32_t x0 = std::min(sx, w), y0 = std::min(sy, h), x1 = std::min(sx + sw, w), y1 = std::min(sy + sh, h);
    for (Surface* c : colors) {
        x1 = std::min(x1, c->width);
        y1 = std::min(y1, c->height);
    }
    if (depth) {
        x1 = std::min(x1, depth->width);
        y1 = std::min(y1, depth->height);
    }
    if (x1 <= x0 || y1 <= y0) return;
    gpu::SmallVector<VkClearAttachment, 5> atts; /* <=4 colors + depth */
    if (mask & 0xF0) {
        uint32_t v = R(COLOR_CLEAR_VALUE);
        VkClearColorValue cv{};
        cv.float32[0] = ((v >> 16) & 0xFF) / 255.0f;
        cv.float32[1] = ((v >> 8) & 0xFF) / 255.0f;
        cv.float32[2] = (v & 0xFF) / 255.0f;
        cv.float32[3] = ((v >> 24) & 0xFF) / 255.0f;
        for (uint32_t i = 0; i < colors.size(); i++) {
            VkClearAttachment a{};
            a.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            a.colorAttachment = i;
            a.clearValue.color = cv;
            atts.push_back(a);
            colors[i]->generation++;
            if (colors[i]->main) colors[i]->dirty = true;
        }
    }
    if ((mask & 0x3) && depth) {
        uint32_t v = R(ZSTENCIL_CLEAR_VALUE);
        VkClearAttachment a{};
        if (depth->format == VK_FORMAT_D16_UNORM) {
            a.clearValue.depthStencil.depth = (v & 0xFFFF) / 65535.0f;
            if (mask & 0x1) a.aspectMask |= VK_IMAGE_ASPECT_DEPTH_BIT;
        } else {
            a.clearValue.depthStencil.depth = (v >> 8) / 16777215.0f;
            a.clearValue.depthStencil.stencil = v & 0xFF;
            if (mask & 0x1) a.aspectMask |= VK_IMAGE_ASPECT_DEPTH_BIT;
            if (mask & 0x2) a.aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;
        }
        if (a.aspectMask) {
            atts.push_back(a);
            depth->generation++;
        }
    }
    if (atts.empty()) return;
    if (wgpu::enabled()) {
        const uint32_t v = R(COLOR_CLEAR_VALUE);
        const float cc[4] = {((v >> 16) & 0xFF) / 255.0f, ((v >> 8) & 0xFF) / 255.0f, (v & 0xFF) / 255.0f, ((v >> 24) & 0xFF) / 255.0f};
        const uint32_t z = R(ZSTENCIL_CLEAR_VALUE);
        const float dz = (depth && depth->format == VK_FORMAT_D16_UNORM) ? (z & 0xFFFF) / 65535.0f : (z >> 8) / 16777215.0f;
        if (!colors.empty()) {
            Surface* c0 = colors[0];
            wgpu::clear(mask, cc, dz, z & 0xFF, c0->offset, c0->main,
                        up(w, c0->scale), up(h, c0->scale),
                        uint32_t(wgpu::format_for(int(c0->format))),
                        depth ? uint32_t(wgpu::format_for(int(depth->format))) : 0,
                        depth ? depth->offset : 0xFFFFFFFFu, depth && depth->main);
        } else {
            wgpu::clear(mask, cc, dz, z & 0xFF);
        }
    }
    begin_pass(colors, depth, w, h);
    { static const bool on = std::getenv("PS3BASE_PHASE_LOG") != nullptr; static std::atomic<uint32_t> n{0};
      if (on && (n.fetch_add(1) % 400) == 0) LOG_INFO("rsx", "phase A-after-begin-pass"); }
    VkClearRect rect{};
    float ps = colors.empty() ? depth->scale : colors[0]->scale;
    uint32_t sx0 = x0 ? up(x0, ps) : 0, sy0 = y0 ? up(y0, ps) : 0;
    rect.rect = {{int32_t(sx0), int32_t(sy0)}, {up(x1, ps) - sx0, up(y1, ps) - sy0}};
    rect.baseArrayLayer = 0;
    rect.layerCount = 1;
    vkCmdClearAttachments(frame_cmd(), static_cast<uint32_t>(atts.size()), atts.data(), 1, &rect);
}

bool init_objects() {
    if (g_ready) return true;
    const VkCtx& c = vk();
    std::vector<VkDescriptorSetLayoutBinding> b;
    for (uint32_t i = 0; i < 4; i++) b.push_back({i, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VkShaderStageFlags(i < 2 ? VK_SHADER_STAGE_VERTEX_BIT : VK_SHADER_STAGE_FRAGMENT_BIT), nullptr});
    for (uint32_t i = 0; i < 4; i++) b.push_back({16 + i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr});
    for (uint32_t i = 0; i < 16; i++) b.push_back({32 + i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dl.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    dl.bindingCount = static_cast<uint32_t>(b.size());
    dl.pBindings = b.data();
    if (vkCreateDescriptorSetLayout(c.device, &dl, nullptr, &g_set_layout) != VK_SUCCESS) return false;
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &g_set_layout;
    if (vkCreatePipelineLayout(c.device, &pl, nullptr, &g_pipeline_layout) != VK_SUCCESS) return false;
    {
        std::vector<char> blob;
        if (FILE* f = std::fopen("shader_cache/pipelines.bin", "rb")) {
            std::fseek(f, 0, SEEK_END);
            long size = std::ftell(f);
            std::fseek(f, 0, SEEK_SET);
            if (size > 0) {
                blob.resize(size_t(size));
                if (std::fread(blob.data(), 1, blob.size(), f) != blob.size()) blob.clear();
            }
            std::fclose(f);
        }
        VkPipelineCacheCreateInfo pc{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        pc.initialDataSize = blob.size();
        pc.pInitialData = blob.empty() ? nullptr : blob.data();
        if (vkCreatePipelineCache(c.device, &pc, nullptr, &g_pipeline_cache) != VK_SUCCESS) {
            pc.initialDataSize = 0;
            pc.pInitialData = nullptr;
            vkCreatePipelineCache(c.device, &pc, nullptr, &g_pipeline_cache);
        }
        LOG_INFO("rsx", "pipeline cache: loaded %zu bytes", blob.size());
    }
    const VkImageViewType types[4] = {VK_IMAGE_VIEW_TYPE_1D, VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_VIEW_TYPE_CUBE, VK_IMAGE_VIEW_TYPE_3D};
    VkCommandBuffer cmd = frame_cmd();
    for (uint32_t i = 0; i < 4; i++) {
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = i == 0 ? VK_IMAGE_TYPE_1D : i == 3 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
        ii.flags = i == 2 ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
        ii.format = VK_FORMAT_R8G8B8A8_UNORM;
        ii.extent = {1, 1, 1};
        ii.mipLevels = 1;
        ii.arrayLayers = i == 2 ? 6 : 1;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (!allocate_image(ii, g_dummy[i].image, g_dummy[i].memory)) return false;
        VkImageMemoryBarrier br{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        br.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        br.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        br.srcQueueFamilyIndex = br.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        br.image = g_dummy[i].image;
        br.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, ii.arrayLayers};
        br.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &br);
        VkClearColorValue zero{};
        VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, ii.arrayLayers};
        vkCmdClearColorImage(cmd, g_dummy[i].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);
        br.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        br.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        br.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        br.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, 0, 0, nullptr, 0, nullptr, 1, &br);
        g_dummy[i].view = make_view(g_dummy[i].image, VK_FORMAT_R8G8B8A8_UNORM, types[i], VK_IMAGE_ASPECT_COLOR_BIT, {}, 1, ii.arrayLayers);
    }
    for (auto& a : g_imm) {
        a[0] = a[1] = a[2] = 0.0f;
        a[3] = 1.0f;
    }
    g_ready = true;
    /* Bring the WebGPU mirror up now, beside the Vulkan device. A failure is
     * logged and does NOT fail the init: the Vulkan path is the reference and
     * has to keep running when the second device cannot be created. */
    if (wgpu::enabled() && !wgpu::init(1280, 720)) LOG_WARN("wgpu", "backend init failed; Vulkan-only run");
    return true;
}

VkSamplerAddressMode wrap_mode(uint32_t v) {
    switch (v) {
    case 1: return VK_SAMPLER_ADDRESS_MODE_REPEAT;
    case 2: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
    case 4: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    case 6: case 7: case 8: return VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE;
    default: return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    }
}

VkCompareOp compare_op(uint32_t v) { return static_cast<VkCompareOp>(v & 7); }

VkCompareOp reversed_compare(uint32_t v) {
    switch (v & 7) {
    case 1: return VK_COMPARE_OP_GREATER;
    case 3: return VK_COMPARE_OP_GREATER_OR_EQUAL;
    case 4: return VK_COMPARE_OP_LESS;
    case 6: return VK_COMPARE_OP_LESS_OR_EQUAL;
    default: return static_cast<VkCompareOp>(v & 7);
    }
}

VkSampler sampler_slow(const TextureRegs& t, uint32_t levels, bool shadow);

VkSampler sampler(const TextureRegs& t, uint32_t levels, bool shadow) {
    struct Memo {
        uint32_t k[5];
        VkSampler s;
    };
    static Memo memo[256];
    uint32_t extra = levels | (shadow ? 0x100 : 0);
    uint32_t h = (t.address * 0x9E3779B1u) ^ (t.control0 * 0x85EBCA77u) ^ (t.filter * 0xC2B2AE3Du) ^ (t.border * 0x27D4EB2Fu) ^ (extra * 0x165667B1u);
    Memo& m = memo[(h ^ (h >> 16)) & 255];
    if (m.s && m.k[0] == t.address && m.k[1] == t.control0 && m.k[2] == t.filter && m.k[3] == t.border && m.k[4] == extra) return m.s;
    VkSampler s = sampler_slow(t, levels, shadow);
    if (s) m = {{t.address, t.control0, t.filter, t.border, extra}, s};
    return s;
}

VkSampler sampler_slow(const TextureRegs& t, uint32_t levels, bool shadow) {
    uint64_t key = fnv(&t.address, 4);
    key = fnv(&t.control0, 4, key);
    key = fnv(&t.filter, 4, key);
    key = fnv(&t.border, 4, key);
    uint32_t extra = levels | (shadow ? 0x100 : 0);
    key = fnv(&extra, 4, key);
    auto it = g_samplers.find(key);
    if (it != g_samplers.end()) return it->second;
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    uint32_t minf = (t.filter >> 16) & 7, magf = (t.filter >> 24) & 7;
    si.magFilter = magf == 1 ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    bool mips = minf >= 3 && minf <= 6 && levels > 1;
    si.minFilter = (minf == 1 || minf == 3 || minf == 5) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    si.mipmapMode = (minf == 5 || minf == 6) ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = wrap_mode(t.address & 0xF);
    si.addressModeV = wrap_mode((t.address >> 8) & 0xF);
    si.addressModeW = wrap_mode((t.address >> 16) & 0xF);
    int32_t bias = static_cast<int32_t>(t.filter << 19) >> 19;
    si.mipLodBias = float((bias + 16) >> 5) / 8.0f;
    float min_lod = float(((t.control0 >> 19) & 0xFFF) >> 6) / 4.0f;
    float max_lod = float((((t.control0 >> 7) & 0xFFF) + 63) >> 6) / 4.0f;
    si.minLod = mips ? std::min(min_lod, float(levels - 1)) : 0.0f;
    si.maxLod = mips ? std::min(max_lod, float(levels - 1)) : 0.0f;
    uint32_t aniso = (t.control0 >> 4) & 7;
    static const float aniso_levels[8] = {1, 2, 4, 6, 8, 10, 12, 16};
    if (aniso && vk().features.samplerAnisotropy) {
        si.anisotropyEnable = VK_TRUE;
        si.maxAnisotropy = aniso_levels[aniso];
    }
    if (shadow) {
        si.compareEnable = VK_TRUE;
        si.compareOp = (g_experiment & 256) ? VK_COMPARE_OP_NEVER : reversed_compare(t.address >> 28);
    }
    {
        uint32_t bc = t.border;
        bool white = ((bc >> 16) & 0xFF) >= 0x80 && ((bc >> 8) & 0xFF) >= 0x80 && (bc & 0xFF) >= 0x80;
        bool opaque = (bc >> 24) >= 0x80;
        si.borderColor = white ? VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE : opaque ? VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK : VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
    }
    uint64_t ikey = fnv(&si.magFilter, offsetof(VkSamplerCreateInfo, unnormalizedCoordinates) + sizeof si.unnormalizedCoordinates - offsetof(VkSamplerCreateInfo, magFilter));
    auto oit = g_sampler_objects.find(ikey);
    if (oit != g_sampler_objects.end()) {
        g_samplers[key] = oit->second;
        return oit->second;
    }
    {
        /* Ground truth for the WebGPU mirror: the Vulkan sampler fields this
         * exact register set produces. The mirror derives its own from the same
         * registers; printing both lets the two be compared field by field
         * instead of inferred from the picture. */
        static uint64_t logged = 0;
        if (logged++ < 32) {
            LOG_INFO("vksampler",
                     "addr 0x%x c0 0x%x filt 0x%x levels %u shadow %d -> mag %d min %d mip %d wrap %d/%d/%d lod %.3f..%.3f bias %.3f aniso %u",
                     t.address, t.control0, t.filter, levels, int(shadow), int(si.magFilter), int(si.minFilter), int(si.mipmapMode), int(si.addressModeU), int(si.addressModeV),
                     int(si.addressModeW), double(si.minLod), double(si.maxLod), double(si.mipLodBias), unsigned(si.maxAnisotropy));
        }
    }
    VkSampler s = VK_NULL_HANDLE;
    if (vkCreateSampler(vk().device, &si, nullptr, &s) != VK_SUCCESS || !s) {
        static bool warned = false;
        if (!warned) LOG_WARN("rsx", "vkCreateSampler failed after %zu samplers, reusing an existing one", g_sampler_objects.size());
        warned = true;
        if (g_sampler_objects.empty()) return VK_NULL_HANDLE;
        s = g_sampler_objects.begin()->second;
    } else {
        g_sampler_objects[ikey] = s;
        if (g_sampler_objects.size() % 250 == 0) LOG_INFO("rsx", "%zu distinct samplers", g_sampler_objects.size());
    }
    g_samplers[key] = s;
    return s;
}

TextureRegs texture_regs(uint32_t unit) {
    uint32_t b = TEXTURE_BASE + unit * 0x20;
    TextureRegs t;
    t.offset = R(b) & 0x7FFFFFFF;
    t.format = R(b + 0x04);
    t.address = R(b + 0x08);
    t.control0 = R(b + 0x0C);
    t.control1 = R(b + 0x10);
    t.filter = R(b + 0x14);
    t.rect = R(b + 0x18);
    t.border = R(b + 0x1C);
    t.control3 = R(TEXTURE_CONTROL3 + unit * 4);
    return t;
}

class TextureDecodePool {
public:
    void start(int n) {
        for (int k = 0; k < n; k++) {
            std::thread([this, k] {
                host::set_thread_name("RSX texture " + std::to_string(k));
                for (;;) {
                    std::function<void()> job;
                    {
                        std::unique_lock lk(m_);
                        runtime::wait_poll(lk, [this] { return !q_.empty(); });
                        job = std::move(q_.front());
                        q_.pop_front();
                    }
                    job();
                    pending_.fetch_sub(1, std::memory_order_release);
                }
            }).detach();
        }
        threads_ = n;
    }
    int threads() const { return threads_; }
    void submit(std::function<void()> job) {
        pending_.fetch_add(1, std::memory_order_relaxed);
        {
            std::lock_guard lk(m_);
            q_.push_back(std::move(job));
        }
        cv_.notify_one();
    }
    void sync() {
        /* 0.8.206.0: sortie rapide si aucun travail en attente. sync() est
         * appele depuis execute() sur les registres de release, les copies
         * et la presentation; sans cette garde, chaque appel payait une
         * charge atomique acquire. En regime stable (plus aucun decode en
         * vol), c est un test sur un compteur deja a zero. Meme semantique:
         * on ne sort que si pending_ est nul, donc aucun job n est saute. */
        if (!pending_.load(std::memory_order_relaxed)) return;
        while (pending_.load(std::memory_order_acquire)) {
            std::function<void()> job;
            {
                std::lock_guard lk(m_);
                if (!q_.empty()) {
                    job = std::move(q_.back());
                    q_.pop_back();
                }
            }
            if (job) {
                job();
                pending_.fetch_sub(1, std::memory_order_release);
            } else {
                _mm_pause();
            }
        }
    }

private:
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<std::function<void()>> q_;
    std::atomic<uint32_t> pending_{0};
    int threads_ = 0;
};

TextureDecodePool g_texture_pool;

TextureDecodePool& texture_pool() {
    static std::once_flag once;
    std::call_once(once, [] {
        const char* e = std::getenv("GOWA_TEXTURE_THREADS");
        int n = e ? std::atoi(e) : 3;
        if (n > 0) g_texture_pool.start(std::min(n, 8));
    });
    return g_texture_pool;
}

Texture* memory_texture(const TextureRegs& t, uint32_t ea) {
    auto key = std::make_tuple(ea, t.format, t.rect, t.control1, t.control3, t.address & 0x00F00000);
    auto it = g_textures.find(key);
    Texture* tex = it != g_textures.end() ? it->second.get() : nullptr;
    if (!tex) {
        auto n = std::make_unique<Texture>();
        if (!describe_texture(t, n->layout)) return nullptr;
        TextureLayout& l = n->layout;
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = l.view_type == VK_IMAGE_VIEW_TYPE_1D ? VK_IMAGE_TYPE_1D : l.view_type == VK_IMAGE_VIEW_TYPE_3D ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
        ii.flags = l.layers == 6 ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
        ii.format = l.format;
        ii.extent = {l.width, l.height, l.depth};
        ii.mipLevels = l.levels;
        ii.arrayLayers = l.layers;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        n->pool_key = std::make_tuple(uint32_t(ii.imageType), uint32_t(ii.flags), uint32_t(ii.format), ii.extent.width, ii.extent.height, ii.extent.depth, ii.mipLevels, ii.arrayLayers);
        /* NO VULKAN DEVICE = THE CONSOLE. gta-sa has no Vulkan there, only
         * D3D12 through wgpu, and the wgpu mirror needs the DECODED pixels.
         * Allocating a VkImage on a device-less runtime made memory_texture
         * return null, so the mirror had no texture at all and painted
         * black. Keep the object, drop the image. */
        if (!vk().device) {
            tex = n.get();
            g_textures[key] = std::move(n);
        } else {
        auto pit = g_image_pool.find(n->pool_key);
        if (pit != g_image_pool.end() && !pit->second.empty()) {
            n->image = pit->second.back().image;
            n->memory = pit->second.back().memory;
            g_pool_bytes -= pit->second.back().size;
            pit->second.pop_back();
            g_stats.pool_hits++;
        } else {
            if (!allocate_image(ii, n->image, n->memory)) return nullptr;
            g_stats.image_allocs++;
        }
        n->view = make_view(n->image, l.format, l.view_type, VK_IMAGE_ASPECT_COLOR_BIT, l.mapping, l.levels, l.layers);
        tex = n.get();
        g_textures[key] = std::move(n);
        }
    }
    uint64_t serial = frame_serial();
    tex->last_used = serial;
    if (tex->checked == serial) return tex;
    tex->checked = serial;
    if (!readable(ea, tex->layout.source_size)) {
        /* An unmapped texture address means the bind silently produced nothing
         * and whatever was bound before stays in the sampler. Name it. */
        static std::atomic<uint32_t> miss{0};
        if (miss.fetch_add(1) < 200) {
            LOG_WARN("texbind", "unreadable tex ea 0x%08x off 0x%x fmt 0x%02x %ux%u size 0x%x",
                     ea, tex->layout.base, (t.format >> 8) & 0xFF, tex->layout.width,
                     tex->layout.height, tex->layout.source_size);
        }
        return nullptr;
    }
    if (tex->watched) {
        if (tex->img_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && vm::range_epoch(ea, tex->layout.source_size) == tex->epoch) {
            tex->churn = 0;
            g_stats.watch_skips++;
            return tex;
        }
        if (++tex->churn >= 3) tex->nowatch_until = serial + 600;
    }
    bool watch_ok = false;
    uint64_t epoch = vm::watch_enabled() && serial >= tex->nowatch_until ? vm::watch_range(ea, tex->layout.source_size, watch_ok) : 0;
    tex->watched = false;
    {
        /* Location is bits 0..1 of the format register: 1 = local, 2 = main for
         * the PS3's encoding. Log it with the EA actually used and the other
         * candidate, for the text textures. */
        static std::atomic<uint32_t> seen{0};
        const uint32_t code = (t.format >> 8) & 0xFF;
        if ((code == 0x81 || code == 0xA5) && seen.fetch_add(1) < 40) {
            /* Reported explicitly: the RAW low two bits, the DECODED location
             * ((raw & 3) - 1, as RPCS3 RSXTexture.cpp:31 does it), and the value
             * this file's own `loc` variable holds. CELL_GCM_LOCATION_LOCAL is 0,
             * MAIN is 1, so raw 1 -> local and raw 2 -> main. */
            const uint32_t raw = t.format & 3;
            const int decoded = int(raw) - 1;
            const uint32_t loc_var = (t.format & 3) - 1;
            LOG_INFO("texloc",
                     "off 0x%x fmt 0x%08x raw %u decoded %d (0=local,1=main) our_loc %u "
                     "-> ea video+off=0x%08x(ea_used 0x%08x) io_to_ea=0x%08x",
                     t.offset, t.format, raw, decoded, loc_var,
                     vm::region_bases().video + t.offset, ea, lv2::rsx_io_to_ea(t.offset));
        }
    }
    const uint8_t* src = vm::ptr(ea);
    uint64_t ht = ticks();
    uint64_t h = fast_hash(src, tex->layout.source_size);
    g_stats.hash_ticks += ticks() - ht;
    g_stats.hash_bytes += tex->layout.source_size;
    g_stats.hash_count++;
    /* Diagnostic: force a re-upload of the listed offsets every frame. If the
     * picture becomes correct with this on and wrong with it off, the bug is the
     * invalidation, not the decode or the upload. */
    static const std::string force_list = [] {
        const char* e = std::getenv("PS3BASE_TEX_REUPLOAD");
        return std::string(e ? e : "");
    }();
    static const bool force_all = std::getenv("PS3BASE_TEX_REUPLOAD_ALL") != nullptr;
    bool force_upload = false;
    if (force_all) {
        force_upload = true;
    } else if (!force_list.empty()) {
        char key[24];
        std::snprintf(key, sizeof key, "%x", ea);
        force_upload = ("," + force_list + ",").find("," + std::string(key) + ",") != std::string::npos;
    }
    if (!force_upload && h == tex->hash && tex->img_layout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        tex->epoch = epoch;
        tex->watched = watch_ok;
        return tex;
    }
    RingAlloc staging;
    if (!ring_alloc(tex->layout.decoded_size, 16, staging)) return nullptr;
    const bool async_decode = texture_pool().threads() && tex->layout.decoded_size >= 65536 && !g_trace;
    if (async_decode) {
        texture_pool().submit([src, t, layout = tex->layout, dst = staging.ptr] { decode_texture(src, t, layout, dst); });
        /* The copy into the VkImage is recorded immediately below, on the FIFO
         * thread. Without waiting for the decode job, it uploads whatever was in
         * the ring buffer: the raw swizzled bytes, or stale data. That is exactly
         * the pattern seen on screen -- swizzle displayed linearly. */
        texture_pool().sync();
    } else {
        decode_texture(src, t, tex->layout, staging.ptr);
    }
    if (wgpu::enabled()) {
        /* A copy for the mirror, taken from the same staging data the Vulkan
         * path uploads. Sharing one decode is what keeps a texture difference
         * out of the image comparison. */
        tex->host_pixels.assign(staging.ptr, staging.ptr + tex->layout.decoded_size);
        tex->host_width = tex->layout.width;
        tex->host_height = tex->layout.height;
        /* The decoder writes the format's REAL width per texel (1 for R8, 8/16
         * for the block ones). The mirror assumed four and read past the end of
         * this vector -- a SIGSEGV, not a colour error. */
        tex->host_bytes_per_texel = tex->layout.out_bytes;
        tex->host_vk_format = int(tex->layout.format);
    }
    end_pass();
    VkCommandBuffer cmd = frame_cmd();
    VkImageMemoryBarrier br{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    br.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    br.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    br.srcQueueFamilyIndex = br.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    br.image = tex->image;
    br.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, tex->layout.levels, 0, tex->layout.layers};
    br.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    br.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &br);
    std::vector<VkBufferImageCopy> copies;
    for (const TextureRegion& r : tex->layout.regions) {
        VkBufferImageCopy c{};
        c.bufferOffset = staging.offset + r.offset;
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, r.level, r.layer, 1};
        c.imageExtent = {r.width, r.height, r.depth};
        copies.push_back(c);
    }
    vkCmdCopyBufferToImage(cmd, staging.buffer, tex->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(copies.size()), copies.data());
    br.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    br.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    br.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    br.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, 0, 0, nullptr, 0, nullptr, 1, &br);
    tex->img_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    tex->hash = h;
    tex->epoch = epoch;
    tex->watched = watch_ok;
    g_stats.uploads++;
    g_stats.upload_frame++;
    g_stats.upload_bytes += tex->layout.source_size;
    return tex;
}

bool is_target(Surface* s) {
    for (uint32_t i = 0; i < g_pass.color_count; i++) {
        if (g_pass.colors[i] == s) return true;
    }
    return g_pass.depth == s;
}

struct Binding {
    VkImageView view = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    float scale = 1.0f;
};

const char* g_bind_kind = "";



bool is_depth_format(VkFormat f) { return f == VK_FORMAT_D24_UNORM_S8_UINT || f == VK_FORMAT_D16_UNORM || f == VK_FORMAT_D32_SFLOAT || f == VK_FORMAT_D32_SFLOAT_S8_UINT; }

VkImageAspectFlags full_aspect(VkFormat f) {
    if (f == VK_FORMAT_D16_UNORM || f == VK_FORMAT_D32_SFLOAT) return VK_IMAGE_ASPECT_DEPTH_BIT;
    if (is_depth_format(f)) return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT;
    return VK_IMAGE_ASPECT_COLOR_BIT;
}

TempImage* temp_image(Surface* src, VkFormat format, uint32_t w, uint32_t h, bool redirect) {
    auto key = std::make_tuple(src, w, h, redirect);
    auto it = g_temps.find(key);
    if (it != g_temps.end()) {
        it->second->last_used = frame_serial();
        return it->second.get();
    }
    auto t = std::make_unique<TempImage>();
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format;
    ii.extent = {up(w, src->scale), up(h, src->scale), 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
               (is_depth_format(format) ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    if (srgb_variant(format) != format) ii.flags |= VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
    if (!allocate_image(ii, t->image, t->memory)) return nullptr;
    t->format = format;
    t->width = w;
    t->height = h;
    t->scale = src->scale;
    t->iw = ii.extent.width;
    t->ih = ii.extent.height;
    t->last_used = frame_serial();
    TempImage* raw = t.get();
    g_temps[key] = std::move(t);
    return raw;
}

bool texture_srgb(const TextureRegs& t) { return (((t.address >> 20) & 0xF) & 7) == 7; }

VkImageView temp_view(TempImage* t, VkComponentMapping m, bool srgb = false) {
    uint64_t k = fnv(&m, sizeof m) ^ (srgb ? 0x5A5A5A5A5A5A5A5Aull : 0);
    auto it = t->views.find(k);
    if (it != t->views.end()) return it->second;
    VkImageView v = make_view(t->image, srgb ? srgb_variant(t->format) : t->format, VK_IMAGE_VIEW_TYPE_2D, is_depth_format(t->format) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, m, 1, 1);
    t->views[k] = v;
    return v;
}

VkDescriptorSetLayout g_redirect_set = VK_NULL_HANDLE;
VkPipelineLayout g_redirect_layout = VK_NULL_HANDLE;
VkPipeline g_redirect_pipeline = VK_NULL_HANDLE;
VkSampler g_point_sampler = VK_NULL_HANDLE;

bool redirect_pipeline() {
    if (g_redirect_pipeline) return true;
    const VkCtx& c = vk();
    const char* vs_src =
        "#version 450\n"
        "void main() { vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2); gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }\n";
    const char* fs_src =
        "#version 450\n"
        "layout(set = 0, binding = 0) uniform sampler2D depth_tex;\n"
        "layout(location = 0) out vec4 color;\n"
        "void main() {\n"
        "    uint d = uint(clamp(texelFetch(depth_tex, ivec2(gl_FragCoord.xy), 0).r, 0.0, 1.0) * 16777215.0 + 0.5);\n"
        "    color = vec4(float(d & 255u), float((d >> 8) & 255u), float((d >> 16) & 255u), 0.0) / 255.0;\n"
        "}\n";
    std::vector<uint32_t> vs, fs;
    std::string log;
    if (!compile_glsl(ShaderStage::Vertex, vs_src, vs, log) || !compile_glsl(ShaderStage::Fragment, fs_src, fs, log)) {
        LOG_WARN("rsx", "redirect shader failed: %s", log.c_str());
        return false;
    }
    VkDescriptorSetLayoutBinding b{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dl.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    dl.bindingCount = 1;
    dl.pBindings = &b;
    vkCreateDescriptorSetLayout(c.device, &dl, nullptr, &g_redirect_set);
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &g_redirect_set;
    vkCreatePipelineLayout(c.device, &pl, nullptr, &g_redirect_layout);
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vkCreateSampler(c.device, &si, nullptr, &g_point_sampler);
    VkShaderModule vm_ = make_module(vs), fm = make_module(fs);
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vm_, "main", nullptr};
    stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fm, "main", nullptr};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState att{};
    att.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &att;
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2;
    dy.pDynamicStates = dyn;
    VkFormat fmt = VK_FORMAT_R8G8B8A8_UNORM;
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = 1;
    ri.pColorAttachmentFormats = &fmt;
    VkGraphicsPipelineCreateInfo gi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gi.pNext = &ri;
    gi.stageCount = 2;
    gi.pStages = stages;
    gi.pVertexInputState = &vi;
    gi.pInputAssemblyState = &ia;
    gi.pViewportState = &vp;
    gi.pRasterizationState = &rs;
    gi.pMultisampleState = &ms;
    gi.pDepthStencilState = &ds;
    gi.pColorBlendState = &cb;
    gi.pDynamicState = &dy;
    gi.layout = g_redirect_layout;
    return vkCreateGraphicsPipelines(c.device, g_pipeline_cache, 1, &gi, nullptr, &g_redirect_pipeline) == VK_SUCCESS;
}

VkImageView depth_view(Surface* s) {
    VkComponentMapping m{};
    uint64_t mk = fnv(&m, sizeof m);
    auto it = s->sample_views.find(mk);
    if (it != s->sample_views.end()) return it->second;
    VkImageView v = make_view(s->image, s->format, VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_DEPTH_BIT, m, 1, 1);
    s->sample_views[mk] = v;
    return v;
}

void redirect_pass(Surface* s, TempImage* t, uint32_t w, uint32_t h) {
    transition(s, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    VkCommandBuffer cmd = frame_cmd();
    image_barrier(cmd, t->image, VK_IMAGE_ASPECT_COLOR_BIT, t->layout, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkImageView target = temp_view(t, VkComponentMapping{});
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = target;
    ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {t->iw, t->ih}};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &ca;
    vkCmdBeginRendering(cmd, &ri);
    g_dyn = DynState{};
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g_redirect_pipeline);
    VkDescriptorImageInfo ii{g_point_sampler, depth_view(s), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, VK_NULL_HANDLE, 0, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &ii, nullptr, nullptr};
    vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g_redirect_layout, 0, 1, &wr);
    VkViewport viewport{0, 0, float(t->iw), float(t->ih), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, {t->iw, t->ih}};
    counted_set("Viewport"), vkCmdSetViewport(cmd, 0, 1, &viewport);
    counted_set("Scissor"), vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    image_barrier(cmd, t->image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    t->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
}

TempImage* copy_to_temp(Surface* s, uint32_t w, uint32_t h, bool redirect) {
    if (g_experiment & 2) return nullptr;
    if ((g_experiment & 4) && redirect) return nullptr;
    if ((g_experiment & 8) && !redirect) return nullptr;
    TempImage* t = temp_image(s, redirect ? VK_FORMAT_R8G8B8A8_UNORM : s->format, w, h, redirect);
    if (!t) return nullptr;
    if (t->generation == s->generation) return t;
    t->generation = s->generation;
    g_stats.copies++;
    g_stats.copy_bytes += uint64_t(w) * h * 4;
    if (redirect) g_stats.redirects++;
    if (redirect) {
        if (!redirect_pipeline()) return nullptr;
        redirect_pass(s, t, w, h);
        return t;
    }
    transition(s, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkCommandBuffer cmd = frame_cmd();
    VkImageAspectFlags taspect = full_aspect(t->format);
    image_barrier(cmd, t->image, taspect, t->layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    if (redirect) {
        RingAlloc staging;
        if (!ring_alloc(uint64_t(t->iw) * t->ih * 4, 16, staging)) return nullptr;
        VkBufferImageCopy c{};
        c.bufferOffset = staging.offset;
        c.imageSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
        c.imageExtent = {std::min(t->iw, s->iw), std::min(t->ih, s->ih), 1};
        vkCmdCopyImageToBuffer(cmd, s->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, staging.buffer, 1, &c);
        VkBufferMemoryBarrier bb{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        bb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        bb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        bb.srcQueueFamilyIndex = bb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        bb.buffer = staging.buffer;
        bb.offset = staging.offset;
        bb.size = uint64_t(t->iw) * t->ih * 4;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 1, &bb, 0, nullptr);
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        vkCmdCopyBufferToImage(cmd, staging.buffer, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    } else {
        VkImageCopy c{};
        c.srcSubresource = {s->aspect, 0, 0, 1};
        c.dstSubresource = {taspect, 0, 0, 1};
        c.extent = {std::min(t->iw, s->iw), std::min(t->ih, s->ih), 1};
        vkCmdCopyImage(cmd, s->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    }
    image_barrier(cmd, t->image, taspect, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    t->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    return t;
}

Binding bind_texture_impl(uint32_t unit, uint32_t dim, const gpu::SmallVector<Surface*, 4>& colors, Surface* depth);

void dump_texture(const TextureRegs& t, uint32_t ea) {
    static std::set<uint64_t> done;
    static int pass_id = 0;
    static uint64_t last_presents = 0;
    pass_id = g_trace_serial;
    uint64_t key = (uint64_t(ea) << 32) ^ t.format ^ (uint64_t(t.rect) << 8) ^ (uint64_t(pass_id) << 60);
    if (!done.insert(key).second) return;
    (void)last_presents;
    TextureLayout l;
    if (!describe_texture(t, l) || !readable(ea, l.source_size)) return;
    std::vector<uint8_t> buf(l.decoded_size);
    decode_texture(vm::ptr(ea), t, l, buf.data());
    const TextureRegion& r = l.regions[0];
    char fn[96];
    bool bc = l.format == VK_FORMAT_BC1_RGBA_UNORM_BLOCK || l.format == VK_FORMAT_BC1_RGBA_SRGB_BLOCK || l.format == VK_FORMAT_BC2_UNORM_BLOCK || l.format == VK_FORMAT_BC2_SRGB_BLOCK ||
              l.format == VK_FORMAT_BC3_UNORM_BLOCK || l.format == VK_FORMAT_BC3_SRGB_BLOCK;
    if (bc) {
        uint32_t fourcc = (l.format == VK_FORMAT_BC1_RGBA_UNORM_BLOCK || l.format == VK_FORMAT_BC1_RGBA_SRGB_BLOCK) ? 0x31545844u
                          : (l.format == VK_FORMAT_BC2_UNORM_BLOCK || l.format == VK_FORMAT_BC2_SRGB_BLOCK)     ? 0x33545844u
                                                                                                                 : 0x35545844u;
        uint32_t bsize = fourcc == 0x31545844u ? 8 : 16;
        uint32_t bytes = ((r.width + 3) / 4) * ((r.height + 3) / 4) * bsize;
        std::snprintf(fn, sizeof fn, "tex_%08x_%ux%u_%02x_t%d.dds", ea, r.width, r.height, (t.format >> 8) & 0xFF, int(std::time(nullptr) % 100000));
        if (FILE* f = std::fopen(fn, "wb")) {
            uint32_t h[32] = {};
            h[0] = 0x20534444u;
            h[1] = 124;
            h[2] = 0x1 | 0x2 | 0x4 | 0x1000 | 0x80000;
            h[3] = r.height;
            h[4] = r.width;
            h[5] = bytes;
            h[19] = 32;
            h[20] = 0x4;
            h[21] = fourcc;
            h[27] = 0x1000;
            std::fwrite(h, 4, 32, f);
            std::fwrite(buf.data() + r.offset, 1, bytes, f);
            std::fclose(f);
        }
    } else if (l.format == VK_FORMAT_B8G8R8A8_UNORM || l.format == VK_FORMAT_B8G8R8A8_SRGB) {
        std::snprintf(fn, sizeof fn, "tex_%08x_%ux%u_%02x.ppm", ea, r.width, r.height, (t.format >> 8) & 0xFF);
        if (FILE* f = std::fopen(fn, "wb")) {
            std::fprintf(f, "P6\n%u %u\n255\n", r.width, r.height);
            for (uint32_t i = 0; i < r.width * r.height; i++) {
                const uint8_t* px = buf.data() + r.offset + i * 4;
                uint8_t rgb[3] = {px[2], px[1], px[0]};
                std::fwrite(rgb, 1, 3, f);
            }
            std::fclose(f);
        }
    }
}

Binding bind_texture(uint32_t unit, uint32_t dim, const gpu::SmallVector<Surface*, 4>& colors, Surface* depth) {
    g_bind_kind = "dummy";
    Binding b = bind_texture_impl(unit, dim, colors, depth);
    /* NDC PATH PROBE (log only, AFTER the bind). Which branch served this
     * draw's unit 0: surface-feedback, color-surface, or memory? */
    if (unit == 0) {
        TextureRegs tt = texture_regs(0);
        if (tt.offset == 0xdc8000) {
            static std::atomic<uint64_t> npath{0};
            const uint64_t occ5 = npath.fetch_add(1, std::memory_order_relaxed);
            if (occ5 >= 5 && occ5 < 10) LOG_INFO("rsx", "ndc path occ %llu dim %u ctrl31 %u kind %s bound %s view %p",
                                             (unsigned long long)occ5, dim, (tt.control0 >> 31) & 1, g_bind_kind,
                                             g_last_bound_texture ? "texture" : "null", (void*)b.view);
        }
    }
    if (!b.sampler) b.sampler = sampler(texture_regs(unit), 1, false);
    {
        static const char* kinds[] = {"dummy", "memory", "depth redirect", "feedback copy", "surface region", "depth surface", "color surface"};
        uint32_t k = 0;
        for (uint32_t i = 0; i < 7; i++) if (std::strcmp(g_bind_kind, kinds[i]) == 0) k = i;
        {
            static std::atomic<uint64_t> counts[7];
            static std::atomic<uint32_t> tick{0};
            counts[k].fetch_add(1, std::memory_order_relaxed);
            if (tick.fetch_add(1) % 20000 == 0) {
                LOG_INFO("bindkind", "dummy %llu memory %llu depthredir %llu feedback %llu region %llu depth %llu color %llu",
                         (unsigned long long)counts[0].load(), (unsigned long long)counts[1].load(),
                         (unsigned long long)counts[2].load(), (unsigned long long)counts[3].load(),
                         (unsigned long long)counts[4].load(), (unsigned long long)counts[5].load(),
                         (unsigned long long)counts[6].load());
            }
        }
    }
    if (trace::on(trace::TEX)) {
        TextureRegs t = texture_regs(unit);
        static const char* kinds[] = {"dummy", "memory", "depth redirect", "feedback copy", "surface region", "depth surface", "color surface"};
        uint32_t k = 0;
        for (uint32_t i = 0; i < 7; i++) if (std::strcmp(g_bind_kind, kinds[i]) == 0) k = i;
        trace::emit(trace::T_TEX, unit | (k << 8), lv2::rsx_address(t.offset, (t.format & 3) - 1), t.format, t.rect, t.control0);
    }
    if (g_trace) {
        TextureRegs t = texture_regs(unit);
        uint32_t tea = lv2::rsx_address(t.offset, (t.format & 3) - 1);
        if (std::getenv("GOWA_TEX_DUMP") && tea && std::string(g_bind_kind) == "memory") dump_texture(t, tea);
        uint32_t w0 = tea && readable(tea, 64) ? vm::read32(tea) : 0, w1 = tea && readable(tea, 64) ? vm::read32(tea + 4) : 0, w8 = tea && readable(tea, 64) ? vm::read32(tea + 32) : 0;
        LOG_INFO("rsx", "  tex%u off 0x%x fmt 0x%x rect %ux%u c0 0x%x dim %u -> %s data %08x %08x %08x addr 0x%x c1 0x%x c3 0x%x filter 0x%x border 0x%x", unit, t.offset, t.format, t.rect >> 16, t.rect & 0xFFFF, t.control0, dim, g_bind_kind, w0, w1, w8, t.address, t.control1, t.control3, t.filter, t.border);
    }
    return b;
}

Binding bind_texture_impl(uint32_t unit, uint32_t dim, const gpu::SmallVector<Surface*, 4>& colors, Surface* depth) {
    Binding b{g_dummy[dim].view, VK_NULL_HANDLE};
    /* Always describe the mapping of THIS bind: identity (all IDENTITY) means
     * "the view applies no swizzle", which is what a dummy or a binding that
     * bails out early really has. Without this reset a unit inherited the remap
     * of whatever was bound before it. */
    g_last_bound_mapping = VkComponentMapping{};
    TextureRegs t = texture_regs(unit);
    if (!(t.control0 >> 31)) return b;
    uint32_t loc = (t.format & 3) - 1;
    uint32_t code = ((t.format >> 8) & 0xFF) & ~0x60u;
    bool depth_fmt = code >= 0x90 && code <= 0x93;
    if (std::getenv("PS3BASE_BIND_DEBUG") && t.offset == 0x800000u) {
        static std::atomic<uint32_t> dbg0{0};
        if (dbg0.fetch_add(1) < 4000)
            LOG_INFO("binddbg", "enter unit %u off 0x%x rect %ux%u dim %u loc %u c0en %d ncand %zu", unit, t.offset, t.rect >> 16, t.rect & 0xFFFF, dim, loc, (t.control0 >> 31) ? 1 : 0, surfaces_at(t.offset).size());
    }
    if ((loc == 0 || loc == 1) && dim == 1) {
        uint32_t w = t.rect >> 16, h = t.rect & 0xFFFF;
        Surface* exact = nullptr;
        Surface* larger = nullptr;
        Surface* redirect = nullptr;
        for (Surface* s : surfaces_at(t.offset)) {
            /* Location is (format & 3) - 1 (RPCS3 RSXTexture.cpp): 0 = local,
             * 1 = main. A local surface has main == false, so the old test
             * "s->main != (loc == 1)" required main to be TRUE for a LOCAL
             * texture and could never match one. That is why a texture whose
             * data is produced by rendering into a local surface was read from
             * guest memory instead -- which holds nothing, and sampled as noise.
             * RSX horizontal 2x AA (centred/quincunx): the surface lives in
             * memory at twice the clip width (pitch 0x2800 for a 1280 clip in
             * R&C2), and the fullscreen composition quad re-reads it as a
             * 2560-wide texture to downsample. The clip-sized surface must
             * still match: the texture IS the surface at AA width. Accept a
             * surface whose pitch-derived memory width is an integer
             * multiple (2 or 4) of the clip width and equals the rect width
             * (or a multiple of it), at the same height. */
            if (s->offset != t.offset) continue;
            {
                uint32_t memw = s->width;
                if (s->pitch && s->format) {
                    /* bytes per pixel from the Vulkan format is overkill here:
                     * pitch/width gives the AA factor directly when the clip
                     * width is the pitch-implied width at 1x. Derive factor
                     * from pitch vs the 5120-byte display pitch class by
                     * comparing pitch/4 to width for 4-byte formats only:
                     * memw = pitch/4 when that is a small multiple of width. */
                    uint32_t pw = s->pitch / 4;
                    if (s->width && pw > s->width && pw % s->width == 0 && pw / s->width <= 4) memw = pw;
                }
                bool aa_match = !s->depth() && memw >= w && memw > s->width && h == s->height && w % s->width == 0 && memw == w;
                if (std::getenv("PS3BASE_BIND_DEBUG")) {
                    static std::atomic<uint32_t> dbg_seen{0};
                    if (dbg_seen.fetch_add(1) < 4000)
                        LOG_INFO("binddbg", "unit %u off 0x%x rect %ux%u dim %u fmt 0x%x -> cand pitch 0x%x w %ux%u memw %u aa %d depth %d", unit, t.offset, w, h, dim, t.format, s->pitch, s->width, s->height, memw, aa_match ? 1 : 0, s->depth() ? 1 : 0);
                }
                if (!aa_match && (s->width < w || s->height < h)) continue;
                if (aa_match && !exact && !larger) larger = s;
            }
            if (s->depth() == depth_fmt) {
                if (s->width == w && s->height == h) exact = s;
                else if (!larger) larger = s;
            } else if (s->depth() && !depth_fmt && s->format == VK_FORMAT_D24_UNORM_S8_UINT) {
                redirect = s;
            }
        }
        Surface* src = exact ? exact : larger ? larger : redirect;
        bool target = src && (std::find(colors.begin(), colors.end(), src) != colors.end() || src == depth);
        if (src && (src != exact || target || src == redirect)) {
            /* AA case: rect (2560) wider than the clip surface (1280). Copy
             * at surface size; sampling the copied region with the quad's
             * 0..1 UVs then shows the whole frame, the hardware filter
             * doing the AA downsample the PS3 quad performed. */
            uint32_t cw = std::min(w, src->width), ch = std::min(h, src->height);
            TempImage* tmp = copy_to_temp(src, cw, ch, src == redirect);
            if (!tmp) return b;
            VkComponentMapping m;
            if (src == redirect) {
                static const VkComponentSwizzle base[4] = {VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_ZERO};
                m = remap_mapping(base, true, t.control1);
            } else {
                m = texture_mapping(0x85, t.control1);
            }
            g_bind_kind = src == redirect ? "depth redirect" : target ? "feedback copy" : "surface region";
            {
                static std::atomic<uint32_t> seen{0};
                if (seen.fetch_add(1) < 300) {
                    LOG_INFO("bind", "off 0x%x fmt 0x%02x %ux%u -> %s (src %ux%u fmt %d)",
                             t.offset, (t.format >> 8) & 0xFF, t.rect >> 16, t.rect & 0xFFFF,
                             g_bind_kind, src->width, src->height, int(src->format));
                }
            }
            bool depth_copy = src != redirect && src->depth();
            if (depth_copy) m = VkComponentMapping{};
            if (std::getenv("PS3BASE_TEMPDUMP") && !redirect) {
                static std::atomic<uint32_t> td_seen{0};
                uint32_t tn = td_seen.fetch_add(1);
                static const double td_from = [] { const char* e = std::getenv("PS3BASE_TEMPDUMP_FROM"); return e ? std::atof(e) : 0.0; }();
                static std::atomic<double> td_next{0.0};
                double now_td = logging::uptime();
                bool td_due = now_td >= td_from && now_td >= td_next.load(std::memory_order_relaxed);
                if (tn < 6 || td_due) {
                    if (td_due) td_next.store(now_td + 10.0, std::memory_order_relaxed);
                    char tname[128];
                    std::snprintf(tname, sizeof tname, "/tmp/tempdump_%04u_%08x_%ux%u_g%llu.ppm", tn, src->offset, cw, ch, (unsigned long long)src->generation);
                    LOG_INFO("tempdump", "n %u off 0x%x cw %ux%u srcgen %llu tmpgen %llu tmp %ux%u scale %f -> %s", tn, src->offset, cw, ch, (unsigned long long)src->generation, (unsigned long long)tmp->generation, tmp->iw, tmp->ih, tmp->scale, tname);
                    schedule_image_snapshot(tmp->image, tmp->iw, tmp->ih, tname, tmp->format);
                }
            }
            b.view = temp_view(tmp, m, !depth_copy && src != redirect && texture_srgb(t));
            g_last_bound_mapping = m;
            b.scale = tmp->scale;
            uint32_t tzf = (t.address >> 28) & 7;
            b.sampler = sampler(t, 1, depth_copy && tzf != 0 && tzf != 7);
            return b;
        }
        Surface* best = exact;
        if (best) {
            g_bind_kind = best->depth() ? "depth surface" : "color surface";
            transition(best, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            VkComponentMapping m = best->depth() ? VkComponentMapping{} : texture_mapping(0x85, t.control1);
            bool srgb = !best->depth() && texture_srgb(t) && srgb_variant(best->format) != best->format;
            uint64_t mk = fnv(&m, sizeof m) ^ (srgb ? 0x5A5A5A5A5A5A5A5Aull : 0);
            auto it = best->sample_views.find(mk);
            VkImageView v;
            if (it != best->sample_views.end()) {
                v = it->second;
            } else {
                v = make_view(best->image, srgb ? srgb_variant(best->format) : best->format, VK_IMAGE_VIEW_TYPE_2D, best->depth() ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, m, 1, 1);
                best->sample_views[mk] = v;
            }
            uint32_t zf = (t.address >> 28) & 7;
            b.view = v;
            b.scale = best->scale;
            b.sampler = sampler(t, 1, best->depth() && zf != 0 && zf != 7);
            return b;
        }
    }
    uint32_t ea = lv2::rsx_address(t.offset, loc);
    if (!ea) return b;
    uint64_t tt = ticks();
    Texture* tex = memory_texture(t, ea);
    g_last_bound_texture = tex;
    g_stats.tex_ticks += ticks() - tt;
    if (!tex) return b;
    VkImageViewType want = dim == 0 ? VK_IMAGE_VIEW_TYPE_1D : dim == 2 ? VK_IMAGE_VIEW_TYPE_CUBE : dim == 3 ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D;
    if (tex->layout.view_type != want) return b;
    /* The component remap is part of the draw state. Take the base mapping from
     * the format decode, apply this draw's CONTROL1, and reuse a cached view for
     * that exact mapping. */
    const VkComponentMapping want_map = texture_mapping(((t.format >> 8) & 0xFF) & ~0x60u, t.control1);
    {
        static std::atomic<uint32_t> vn{0};
        static const bool texdbg = std::getenv("PS3BASE_TEXDBG") != nullptr;  /* 0.8.200.0: hoiste */
        if (texdbg && vn.fetch_add(1) < 30) {
            LOG_INFO("vmap", "off 0x%x fmt 0x%02x c1 0x%08x -> r=%d g=%d b=%d a=%d (tex->layout.format %d)",
                     t.offset, (t.format >> 8) & 0xFF, t.control1,
                     int(want_map.r), int(want_map.g), int(want_map.b), int(want_map.a),
                     int(tex->layout.format));
        }
    }
    g_last_bound_mapping = want_map;
    uint64_t mk = fnv(&want_map, sizeof want_map);
    auto vit = tex->remap_views.find(mk);
    if (vit != tex->remap_views.end()) {
        b.view = vit->second;
    } else {
        b.view = make_view(tex->image, tex->layout.format, tex->layout.view_type,
                           VK_IMAGE_ASPECT_COLOR_BIT, want_map, tex->layout.levels, tex->layout.layers);
        tex->remap_views[mk] = b.view;
    }
    g_bind_kind = "memory";
    b.sampler = sampler(t, tex->layout.levels, false);
    {
        static const bool snap = std::getenv("PS3BASE_TEXIMG") != nullptr;
        static std::atomic<uint32_t> sn{0};
        const uint32_t code = (t.format >> 8) & 0xFF;
        /* Glyph atlases: mono B8 (0x81) and BC3 font shapes (0xc8/0x88). */
        if (snap && (code == 0x81 || code == 0xC8 || code == 0x88) && sn.fetch_add(1) < 6) {
            char nm[128];
            std::snprintf(nm, sizeof nm, "teximg_f%02x_%ux%u_%llx_off%x.ppm",
                          code, tex->layout.width, tex->layout.height,
                          (unsigned long long)tex->image, t.offset);
            LOG_INFO("teximg", "snapshot %s vkImage %llx format %d levels %u off 0x%x",
                     nm, (unsigned long long)tex->image, int(tex->layout.format),
                     tex->layout.levels, t.offset);
            VkImageMemoryBarrier tb{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            tb.oldLayout = tex->img_layout;
            tb.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            tb.srcQueueFamilyIndex = tb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            tb.image = tex->image;
            tb.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, tex->layout.levels, 0, tex->layout.layers};
            tb.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            tb.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(frame_cmd(), VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT,
                                 VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &tb);
            schedule_image_snapshot(tex->image, tex->layout.width, tex->layout.height, nm, tex->layout.format);
            tb.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            tb.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            tb.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            tb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(frame_cmd(), VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, 0, 0, nullptr, 0, nullptr, 1, &tb);
            tex->img_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
    }
    return b;
}

/* PS3BASE_VTX_LOG=1: one line per draw describing its attributes, plus the first
 * four decoded vertices. */
static void log_attributes(const char* tag, const uint32_t* regs)
{
    static const bool on = std::getenv("PS3BASE_VTX_LOG") != nullptr;
    if (!on) return;
    auto R = [&](uint32_t r) { return regs[r >> 2]; };
    LOG_INFO("vtx", "%s begin 0x%x vtxfmt 0x%x", tag, R(0x1808), R(0x1740));
    for (uint32_t i = 0; i < 16; i++) {
        const uint32_t a = 0x1740 + i * 4;
        const uint32_t fmt = R(a);
        /* The enable is the size field being non-zero: size 0 means the
         * attribute is constant, not that it is disabled. */
        const uint32_t type = fmt & 7, size = (fmt >> 4) & 0xF, stride = (fmt >> 8) & 0xFF;
        if (!size) continue;
        LOG_INFO("vtx", "%s attr %u fmt 0x%08x type %u size %u stride %u off 0x%x",
                 tag, i, fmt, type, size, stride, R(0x1680 + i * 4) & 0x7FFFFFFF);
    }
}

void decode_attribute(uint32_t type, uint32_t size, const uint8_t* p, float* out) {
    out[0] = out[1] = out[2] = 0.0f;
    out[3] = 1.0f;
    switch (type) {
    case 1:
        for (uint32_t i = 0; i < size; i++) out[i] = (int16_t((p[i * 2] << 8) | p[i * 2 + 1]) + 0.5f) / 32767.5f;
        break;
    case 2:
        for (uint32_t i = 0; i < size; i++) {
            uint32_t v = (uint32_t(p[i * 4]) << 24) | (uint32_t(p[i * 4 + 1]) << 16) | (uint32_t(p[i * 4 + 2]) << 8) | p[i * 4 + 3];
            std::memcpy(&out[i], &v, 4);
        }
        break;
    case 3:
        for (uint32_t i = 0; i < size; i++) out[i] = half_to_float(uint16_t((p[i * 2] << 8) | p[i * 2 + 1]));
        break;
    case 4:
        for (uint32_t i = 0; i < size; i++) out[i] = p[i] / 255.0f;
        break;
    case 5:
        for (uint32_t i = 0; i < size; i++) out[i] = float(int16_t((p[i * 2] << 8) | p[i * 2 + 1]));
        break;
    case 6: {
        uint32_t v = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
        int32_t x = int32_t(v << 21) >> 21, y = int32_t(v << 10) >> 21, z = int32_t(v) >> 22;
        out[0] = (x * 32) / 32767.0f;
        out[1] = (y * 32) / 32767.0f;
        out[2] = (z * 64) / 32767.0f;
        break;
    }
    default:
        for (uint32_t i = 0; i < size; i++) out[i] = float(p[i]);
        break;
    }
}

/* Kept as the decode_vertices entry point: now delegates to the fused
 * kernel, which adds the type-5 vector form the old SSE run lacked
 * (type 5 fell back to scalar decode_attribute per vertex). Parity-pinned
 * against the old two-level dispatch in tests/index_parity.cpp. */
void decode_vertices(uint32_t type, uint32_t size, const uint8_t* p, uint32_t stride, uint32_t count, float* out) {
    decode_vertices_new(type, size, p, stride, count, out);
}
/* ---------------------------------------------------------------------------
 * Cache de decode d attributs (perf/vtxcache).
 *
 * decode_vertices() re-decode vers le ring a chaque draw. Sur une scene
 * statique la meme geometrie revient chaque frame: on memorise le resultat
 * decode de la plage complete [0..count) par (EA source, type, size,
 * stride, count) et on le recopie (memcpy) a l offset vmin tant que le
 * contenu source n a pas change.
 *
 * Preuve de non-changement, dans l ordre de preference (miroir du cache de
 * textures, bind_texture):
 *   1. epoch de write-watch: vm::range_epoch() somme les compteurs par page
 *      (memory.cpp: g_page_epoch, incremente par watch_fault, host_write et
 *      watch_reset). Les pages sont armees apres insertion par
 *      vm::watch_range() (PROT_READ): toute ecriture guest dans la source
 *      fait defaut, libere la page et incremente l epoch. Meme epoch =
 *      contenu identique, sans relire la source.
 *   2. hash: si le watch est desactive, ou desarme apres churn (3
 *      invalidations consecutives sur la meme EA: arret d armer, comme
 *      nowatch_until des textures), on compare fast_hash(source).
 *
 * Le hit copie le decode memorise dans le ring (alloue par draw comme
 * aujourd hui): offsets Vulkan et consommateurs vdata[] inchanges. Aucun
 * draw supprime ni fusionne. Le miss decode la plage complete une fois,
 * recopie la tranche [vmin..vmax] et memorise.
 *
 * Bornes: 4096 entrees, 64 Mio de decodes memorises, eligibilite <= 256 Kio
 * de source et <= 262144 sommets. PS3BASE_VTXCACHE=0 desactive (chemin
 * historique exact); PS3BASE_VTX_WATCH=0 force le hash seul.
 * ------------------------------------------------------------------------- */
uint32_t attribute_bytes(uint32_t type, uint32_t size);  /* defini juste apres */

struct VtxCacheEntry {
    uint32_t ea = 0, type = 0, size = 0, stride = 0, count = 0;
    uint64_t hash = 0, epoch = 0;
    bool watched = false;
    std::vector<float> decoded;  /* count*4 floats */
};
struct VtxKey {
    uint32_t ea = 0, type = 0, size = 0, stride = 0, count = 0;
    bool operator==(const VtxKey& o) const {
        return ea == o.ea && type == o.type && size == o.size && stride == o.stride && count == o.count;
    }
};
struct VtxKeyHash {
    size_t operator()(const VtxKey& k) const noexcept {
        uint64_t h = k.ea + (uint64_t(k.type) << 40) + (uint64_t(k.size) << 44) + (uint64_t(k.stride) << 48) + (uint64_t(k.count) << 8);
        h ^= h >> 29; h *= 0xbf58476d1ce4e5b9ull; h ^= h >> 32;
        return size_t(h);
    }
};
std::list<VtxCacheEntry> g_vtx_lru;  /* front = plus recemment utilise */
std::unordered_map<VtxKey, std::list<VtxCacheEntry>::iterator, VtxKeyHash> g_vtx_cache;
std::unordered_map<uint32_t, uint32_t> g_vtx_churn;  /* invalidations par EA */
uint64_t g_vtx_bytes = 0;

bool vtxcache_enabled() {
    static const bool on = [] {
        const char* e = std::getenv("PS3BASE_VTXCACHE");
        return !e || std::string(e) != "0";
    }();
    return on;
}
bool vtxcache_watch_on() {
    static const bool on = [] {
        const char* e = std::getenv("PS3BASE_VTX_WATCH");
        return !e || std::string(e) != "0";
    }();
    return on;
}
bool vtxcache_eligible(uint32_t type, uint32_t size, uint32_t stride, uint32_t count) {
    if (!count || count > (1u << 18)) return false;
    const uint64_t src = uint64_t(count - 1) * stride + attribute_bytes(type, size);
    return src <= (256ull << 10);
}
/* Arme le write-watch sur la source, sauf churn (>=3 invalidations sur l EA:
 * ne pas laisser les pages en PROT_READ sous un buffer dynamique). */
bool vtx_arm(uint32_t ea, uint32_t src_bytes, uint64_t& epoch_out) {
    epoch_out = 0;
    if (!vtxcache_watch_on() || !vm::watch_enabled()) return false;
    const auto it = g_vtx_churn.find(ea);
    if (it != g_vtx_churn.end() && it->second >= 3) return false;
    bool ok = false;
    epoch_out = vm::watch_range(ea, src_bytes, ok);
    return ok;
}
void vtx_touch(const VtxKey& key) {
    const auto it = g_vtx_cache.find(key);
    if (it == g_vtx_cache.end()) return;
    VtxCacheEntry tmp = std::move(*it->second);
    g_vtx_lru.erase(it->second);
    g_vtx_lru.push_front(std::move(tmp));
    it->second = g_vtx_lru.begin();
}
void vtx_invalidate(uint32_t ea) {
    if (g_vtx_churn.size() > 8192) g_vtx_churn.clear();
    g_vtx_churn[ea]++;
}

/* Hit prouve: copie la tranche [vmin, vmin+vcount) du decode memorise. */
bool vtxcache_hit(uint32_t ea, uint32_t type, uint32_t size, uint32_t stride,
                  uint32_t count, uint32_t vmin, uint32_t vcount, float* out) {
    const VtxKey key{ea, type, size, stride, count};
    const auto it = g_vtx_cache.find(key);
    if (it == g_vtx_cache.end()) { g_stats.vtx_miss++; return false; }
    VtxCacheEntry& e = *it->second;
    const uint32_t src_bytes = uint32_t(uint64_t(count - 1) * stride + attribute_bytes(type, size));
    bool ok = false;
    bool via_hash = false;
    if (e.watched) ok = (vm::range_epoch(ea, src_bytes) == e.epoch);
    if (!ok) {
        const uint64_t ht = ticks();
        const uint64_t h = fast_hash(vm::ptr(ea), src_bytes);
        g_stats.vtx_hash_ticks += ticks() - ht;
        g_stats.vtx_hash_bytes += src_bytes;
        ok = (h == e.hash);
        via_hash = ok;
    }
    if (!ok) {
        g_stats.vtx_miss++;
        vtx_invalidate(ea);
        return false;
    }
    g_vtx_churn.erase(ea);
    if (via_hash) {
        uint64_t ep = 0;
        const bool armed = vtx_arm(ea, src_bytes, ep);
        e.watched = armed;
        if (armed) e.epoch = ep;
    }
    const uint64_t mt = ticks();
    std::memcpy(out, e.decoded.data() + size_t(vmin) * 4, size_t(vcount) * 16);
    g_stats.vtx_mem_ticks += ticks() - mt;
    g_stats.vtx_hits++;
    g_stats.vtx_saved_bytes += size_t(vcount) * 16;
    vtx_touch(key);
    return true;
}

/* Memorise le decode de la plage complete (apres un miss + decode). */
void vtxcache_store(uint32_t ea, uint32_t type, uint32_t size, uint32_t stride,
                    uint32_t count, const float* decoded) {
    const uint32_t src_bytes = uint32_t(uint64_t(count - 1) * stride + attribute_bytes(type, size));
    const uint64_t h = fast_hash(vm::ptr(ea), src_bytes);
    uint64_t ep = 0;
    const bool watched = vtx_arm(ea, src_bytes, ep);
    const VtxKey key{ea, type, size, stride, count};
    const auto it = g_vtx_cache.find(key);
    if (it != g_vtx_cache.end()) {
        VtxCacheEntry& e = *it->second;
        g_vtx_bytes -= e.decoded.size() * 4;
        e.decoded.assign(decoded, decoded + size_t(count) * 4);
        e.hash = h; e.epoch = ep; e.watched = watched;
        g_vtx_bytes += e.decoded.size() * 4;
        vtx_touch(key);
        return;
    }
    const uint64_t need = uint64_t(count) * 16;
    while (g_vtx_cache.size() >= 4096 || g_vtx_bytes + need > (64ull << 20)) {
        if (g_vtx_lru.empty()) break;
        VtxCacheEntry& old = g_vtx_lru.back();
        const VtxKey old_key{old.ea, old.type, old.size, old.stride, old.count};
        g_vtx_bytes -= old.decoded.size() * 4;
        g_vtx_cache.erase(old_key);
        g_vtx_lru.pop_back();
    }
    VtxCacheEntry e;
    e.ea = ea; e.type = type; e.size = size; e.stride = stride; e.count = count;
    e.hash = h; e.epoch = ep; e.watched = watched;
    e.decoded.assign(decoded, decoded + size_t(count) * 4);
    g_vtx_lru.push_front(std::move(e));
    g_vtx_cache.emplace(key, g_vtx_lru.begin());
    g_vtx_bytes += need;
}

uint32_t attribute_bytes(uint32_t type, uint32_t size) {
    switch (type) {
    case 2: return 4 * size;
    case 1: case 3: case 5: return 2 * size;
    case 6: return 4;
    default: return size;
    }
}

uint32_t inline_host_bytes(uint32_t type, uint32_t size) {
    switch (type) {
    case 2: return 4 * size;
    case 1: case 3: case 5: return size == 3 ? 8 : 2 * size;
    case 6: return 4;
    default: return size == 3 ? 4 : size;
    }
}

VkBlendFactor blend_factor(uint32_t v) {
    switch (v) {
    case 0: return VK_BLEND_FACTOR_ZERO;
    case 1: return VK_BLEND_FACTOR_ONE;
    case 0x300: return VK_BLEND_FACTOR_SRC_COLOR;
    case 0x301: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case 0x302: return VK_BLEND_FACTOR_SRC_ALPHA;
    case 0x303: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case 0x304: return VK_BLEND_FACTOR_DST_ALPHA;
    case 0x305: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case 0x306: return VK_BLEND_FACTOR_DST_COLOR;
    case 0x307: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case 0x308: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    case 0x8001: return VK_BLEND_FACTOR_CONSTANT_COLOR;
    case 0x8002: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
    case 0x8003: return VK_BLEND_FACTOR_CONSTANT_ALPHA;
    case 0x8004: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
    default: return VK_BLEND_FACTOR_ONE;
    }
}

VkBlendOp blend_op(uint32_t v) {
    switch (v) {
    case 0x8007: return VK_BLEND_OP_MIN;
    case 0x8008: return VK_BLEND_OP_MAX;
    case 0x800A: return VK_BLEND_OP_SUBTRACT;
    case 0x800B: case 0xF005: return VK_BLEND_OP_REVERSE_SUBTRACT;
    default: return VK_BLEND_OP_ADD;
    }
}

VkStencilOp stencil_op(uint32_t v) {
    switch (v) {
    case 0: return VK_STENCIL_OP_ZERO;
    case 0x1E01: return VK_STENCIL_OP_REPLACE;
    case 0x1E02: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
    case 0x1E03: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
    case 0x150A: return VK_STENCIL_OP_INVERT;
    case 0x8507: return VK_STENCIL_OP_INCREMENT_AND_WRAP;
    case 0x8508: return VK_STENCIL_OP_DECREMENT_AND_WRAP;
    default: return VK_STENCIL_OP_KEEP;
    }
}

uint32_t color_write_mask(uint32_t target) {
    uint32_t m = 0;
    if (target == 0) {
        uint32_t v = R(COLOR_MASK);
        if (v & 0x00FF0000) m |= VK_COLOR_COMPONENT_R_BIT;
        if (v & 0x0000FF00) m |= VK_COLOR_COMPONENT_G_BIT;
        if (v & 0x000000FF) m |= VK_COLOR_COMPONENT_B_BIT;
        if (v & 0xFF000000) m |= VK_COLOR_COMPONENT_A_BIT;
    } else {
        uint32_t n = (R(COLOR_MASK_MRT) >> (4 * target)) & 0xF;
        if (n & 2) m |= VK_COLOR_COMPONENT_R_BIT;
        if (n & 4) m |= VK_COLOR_COMPONENT_G_BIT;
        if (n & 8) m |= VK_COLOR_COMPONENT_B_BIT;
        if (n & 1) m |= VK_COLOR_COMPONENT_A_BIT;
    }
    return m;
}

struct PipelineKey {
    uint64_t vp;
    uint64_t fp;
    uint32_t inputs;
    uint32_t color_formats[4];
    uint32_t color_count;
    uint32_t depth_format;
    uint32_t blend_mask;
    uint32_t sfactor;
    uint32_t dfactor;
    uint32_t equation;
    uint32_t write_masks;
    uint32_t logic;
    uint32_t polygon_mode;
    uint32_t topology_class;
};

/* The full keys behind the memo entries (declared at the top of the file):
 * kept for the byte-identical check that runs BEFORE the fold on every draw.
 * A repeat state is recognised by pointer identity + generation + memcmp,
 * and the fold is only paid on a state change. Written only together with
 * g_pipe_memo, read only with it. */
PipelineKey g_pipe_memo_key[2]{};

VkResult create_pipeline(const PipelineKey& k, VkShaderModule vs, VkShaderModule fs, VkPipelineCreateFlags flags, VkPipeline& p) {
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main", nullptr};
    stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main", nullptr};
    std::vector<VkVertexInputBindingDescription> binds;
    std::vector<VkVertexInputAttributeDescription> attrs;
    for (uint32_t i = 0; i < 16; i++) {
        if (!(k.inputs & (1u << i))) continue;
        binds.push_back({i, 16, VK_VERTEX_INPUT_RATE_VERTEX});
        attrs.push_back({i, i, VK_FORMAT_R32G32B32A32_SFLOAT, 0});
    }
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = static_cast<uint32_t>(binds.size());
    vi.pVertexBindingDescriptions = binds.data();
    vi.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrs.size());
    vi.pVertexAttributeDescriptions = attrs.data();
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = k.topology_class == 0 ? VK_PRIMITIVE_TOPOLOGY_POINT_LIST : k.topology_class == 1 ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = vk().features.fillModeNonSolid ? static_cast<VkPolygonMode>(k.polygon_mode) : VK_POLYGON_MODE_FILL;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState att[4]{};
    for (uint32_t i = 0; i < k.color_count; i++) {
        att[i].blendEnable = (k.blend_mask >> i) & 1;
        att[i].srcColorBlendFactor = blend_factor(k.sfactor & 0xFFFF);
        att[i].srcAlphaBlendFactor = blend_factor(k.sfactor >> 16);
        att[i].dstColorBlendFactor = blend_factor(k.dfactor & 0xFFFF);
        att[i].dstAlphaBlendFactor = blend_factor(k.dfactor >> 16);
        att[i].colorBlendOp = blend_op(k.equation & 0xFFFF);
        att[i].alphaBlendOp = blend_op(k.equation >> 16);
        att[i].colorWriteMask = (k.write_masks >> (4 * i)) & 0xF;
    }
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = k.color_count;
    cb.pAttachments = att;
    if (k.logic && vk().features.logicOp) {
        cb.logicOpEnable = VK_TRUE;
        cb.logicOp = static_cast<VkLogicOp>(k.logic & 0xF);
        for (uint32_t i = 0; i < k.color_count; i++) att[i].blendEnable = VK_FALSE;
    }
    std::vector<VkDynamicState> dyn = {VK_DYNAMIC_STATE_VIEWPORT,
                                       VK_DYNAMIC_STATE_SCISSOR,
                                       VK_DYNAMIC_STATE_LINE_WIDTH,
                                       VK_DYNAMIC_STATE_DEPTH_BIAS,
                                       VK_DYNAMIC_STATE_BLEND_CONSTANTS,
                                       VK_DYNAMIC_STATE_STENCIL_COMPARE_MASK,
                                       VK_DYNAMIC_STATE_STENCIL_WRITE_MASK,
                                       VK_DYNAMIC_STATE_STENCIL_REFERENCE,
                                       VK_DYNAMIC_STATE_CULL_MODE,
                                       VK_DYNAMIC_STATE_FRONT_FACE,
                                       VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY,
                                       VK_DYNAMIC_STATE_VERTEX_INPUT_BINDING_STRIDE,
                                       VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,
                                       VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE,
                                       VK_DYNAMIC_STATE_DEPTH_COMPARE_OP,
                                       VK_DYNAMIC_STATE_STENCIL_TEST_ENABLE,
                                       VK_DYNAMIC_STATE_STENCIL_OP,
                                       VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE,
                                       VK_DYNAMIC_STATE_PRIMITIVE_RESTART_ENABLE};
    if (vk().features.depthBounds) {
        dyn.push_back(VK_DYNAMIC_STATE_DEPTH_BOUNDS);
        dyn.push_back(VK_DYNAMIC_STATE_DEPTH_BOUNDS_TEST_ENABLE);
    }
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = static_cast<uint32_t>(dyn.size());
    dy.pDynamicStates = dyn.data();
    VkFormat formats[4];
    for (uint32_t i = 0; i < k.color_count; i++) formats[i] = static_cast<VkFormat>(k.color_formats[i]);
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = k.color_count;
    ri.pColorAttachmentFormats = formats;
    ri.depthAttachmentFormat = static_cast<VkFormat>(k.depth_format);
    ri.stencilAttachmentFormat = k.depth_format == VK_FORMAT_D24_UNORM_S8_UINT ? VK_FORMAT_D24_UNORM_S8_UINT : VK_FORMAT_UNDEFINED;
    VkGraphicsPipelineCreateInfo gi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gi.pNext = &ri;
    gi.stageCount = 2;
    gi.pStages = stages;
    gi.pVertexInputState = &vi;
    gi.pInputAssemblyState = &ia;
    gi.pViewportState = &vp;
    gi.pRasterizationState = &rs;
    gi.pMultisampleState = &ms;
    gi.pDepthStencilState = &ds;
    gi.pColorBlendState = &cb;
    gi.pDynamicState = &dy;
    gi.layout = g_pipeline_layout;
    gi.flags = flags;
    p = VK_NULL_HANDLE;
    VkResult r = vkCreateGraphicsPipelines(vk().device, g_pipeline_cache, 1, &gi, nullptr, &p);
    if (r != VK_SUCCESS) p = VK_NULL_HANDLE;
    if (r != VK_SUCCESS && r != VK_PIPELINE_COMPILE_REQUIRED) LOG_WARN("rsx", "pipeline creation failed (%d)", static_cast<int>(r));
    return r;
}

/* Fingerprint of every key field except the two module pointers, folded the
 * way the fields are gathered. This is the incremental hash the memo compares:
 * the gather loop below writes each field once and folds it here, so the memo
 * never re-reads the whole key. The fold is only a CHECKSUM -- the unordered_map
 * keyed by the full FNV remains the authority on every memo miss. */
uint64_t fold_pipeline_state(const PipelineKey& k) {
    /* Parallel lanes, same rule as fold_key in pipeline_key.h: a serial
     * splitmix chain over the fields costs ~127 ns measured, more than the
     * FNV it replaces. Slots fold through their numeric value, so an unused
     * slot (color_count < 4) contributes its zero-initialised format. */
    auto mix64 = [](uint64_t x) {
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
        return x ^ (x >> 31);
    };
    uint64_t a = 0x243F6A8885A308D3ull ^ uint64_t(k.inputs) ^
                 (uint64_t(k.color_formats[0]) << 32) ^ (uint64_t(k.color_formats[1]) << 8);
    uint64_t b = 0x13198A2E03707344ull ^ (uint64_t(k.color_formats[2]) << 16) ^
                 (uint64_t(k.color_formats[3]) << 40) ^ (uint64_t(k.color_count) << 56);
    uint64_t c = 0xA4093822299F31D0ull ^ (uint64_t(k.depth_format) << 8) ^
                 (uint64_t(k.blend_mask) << 24) ^ (uint64_t(k.sfactor) << 40);
    uint64_t d = 0x082EFA98EC4E6C89ull ^ (uint64_t(k.dfactor) << 16) ^
                 (uint64_t(k.equation) << 32) ^ (uint64_t(k.write_masks) << 48);
    uint64_t e = 0x452821E638D01377ull ^ (uint64_t(k.logic) << 8) ^
                 (uint64_t(k.polygon_mode) << 24) ^ (uint64_t(k.topology_class) << 40);
    return mix64(mix64(a + 0x9E3779B97F4A7C15ull) ^ mix64(b + 0x9E3779B97F4A7C15ull) ^
                 mix64(c + 0x9E3779B97F4A7C15ull) ^ mix64(d + 0x9E3779B97F4A7C15ull) ^
                 mix64(e + 0x9E3779B97F4A7C15ull));
}

VkPipeline pipeline(const PipelineKey& k, VkShaderModule vs, VkShaderModule fs,
                    uint64_t vp_gen = 0, uint64_t fp_gen = 0) {
    /* Direct memo: same modules, same generations, and -- checked before any
     * fold -- the same full key bytes as the last one or two draws. The fold
     * is computed only when the byte compare fails, i.e. on a state change,
     * which is the rare case; the common repeat pays two integer compares
     * and one 96-byte memcmp instead of a fold plus a map probe. A generation
     * of 0 means the caller could not name one (module not built yet) and the
     * memo is skipped entirely. */
    if (vp_gen && fp_gen && g_pipe_memo[0].valid &&
        g_pipe_memo[0].vp == k.vp && g_pipe_memo[0].fp == k.fp &&
        g_pipe_memo[0].vp_gen == vp_gen && g_pipe_memo[0].fp_gen == fp_gen &&
        std::memcmp(&g_pipe_memo_key[0], &k, sizeof k) == 0) {
        return g_pipe_memo[0].pipe;
    }
    if (vp_gen && fp_gen && g_pipe_memo[1].valid &&
        g_pipe_memo[1].vp == k.vp && g_pipe_memo[1].fp == k.fp &&
        g_pipe_memo[1].vp_gen == vp_gen && g_pipe_memo[1].fp_gen == fp_gen &&
        std::memcmp(&g_pipe_memo_key[1], &k, sizeof k) == 0) {
        PipeMemo hit = g_pipe_memo[1];
        PipelineKey hk = g_pipe_memo_key[1];
        g_pipe_memo[1] = g_pipe_memo[0];
        g_pipe_memo_key[1] = g_pipe_memo_key[0];
        g_pipe_memo[0] = hit;
        g_pipe_memo_key[0] = hk;
        return hit.pipe;
    }
    const uint64_t folded = fold_pipeline_state(k);
    uint64_t h = fnv(&k, sizeof k);
    auto it = g_pipelines.find(h);
    if (it != g_pipelines.end()) {
        VkPipeline p = it->second.ready.load(std::memory_order_acquire) ? it->second.pipeline : VK_NULL_HANDLE;
        if (p && vp_gen && fp_gen) {
            it->second.vp_gen = vp_gen;
            it->second.fp_gen = fp_gen;
            g_pipe_memo[1] = g_pipe_memo[0];
            g_pipe_memo_key[1] = g_pipe_memo_key[0];
            g_pipe_memo[0] = PipeMemo{k.vp, k.fp, vp_gen, fp_gen, folded, p, true};
            g_pipe_memo_key[0] = k;
        }
        return p;
    }
    PipelineEntry& e = g_pipelines[h];
    e.vp_gen = vp_gen;
    e.fp_gen = fp_gen;
    CompileTimer ct;
    g_compile_frame.pipelines++;
    g_stats.pipelines++;
    if (async_compile()) {
        if (vk().cache_control && sync_compile_budget()) {
            SyncTimer st;
            if (create_pipeline(k, vs, fs, VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT, e.pipeline) == VK_SUCCESS) {
                e.ready.store(true, std::memory_order_release);
                if (vp_gen && fp_gen) {
                    g_pipe_memo[1] = g_pipe_memo[0];
                    g_pipe_memo_key[1] = g_pipe_memo_key[0];
                    g_pipe_memo[0] = PipeMemo{k.vp, k.fp, vp_gen, fp_gen, folded, e.pipeline, true};
                    g_pipe_memo_key[0] = k;
                }
                return e.pipeline;
            }
        } else if (vk().cache_control) {
            g_compile_frame.deferred++;
        }
        g_compile_pool.submit([&e, k, vs, fs] {
            create_pipeline(k, vs, fs, 0, e.pipeline);
            e.ready.store(true, std::memory_order_release);
        });
        return VK_NULL_HANDLE;
    }
    create_pipeline(k, vs, fs, 0, e.pipeline);
    e.ready.store(true, std::memory_order_release);
    if (e.pipeline && vp_gen && fp_gen) {
        g_pipe_memo[1] = g_pipe_memo[0];
        g_pipe_memo_key[1] = g_pipe_memo_key[0];
        g_pipe_memo[0] = PipeMemo{k.vp, k.fp, vp_gen, fp_gen, folded, e.pipeline, true};
        g_pipe_memo_key[0] = k;
    }
    return e.pipeline;
}

/* Fused index build: guest memory -> expanded output indices in one pass,
 * no raw intermediate vector. Replaces build_indices + expand + the scalar
 * min/max pass + the ring memcpy (four memory passes) with one write per
 * index. Returns false when the draw yields no primitive (empty input,
 * unknown primitive, or a primitive family that cannot cover the range);
 * the old pipeline skipped in exactly the same cases.
 *
 * Multi-range draws keep the old semantics: build_indices inserted a
 * RESTART sentinel between ranges and expand() split on it, so the fused
 * pass converts each range as one segment and joins strip/fan/loop
 * segments with a restart sentinel -- the same splitter sees both the
 * per-range sentinels and decoded restart values. */
void build_nonindexed_ranges(std::vector<uint32_t>& raw);
bool build_indices_fused(uint32_t prim, uint32_t* dst, uint32_t dst_cap,
                         uint32_t& count_out, uint32_t& vmin, uint32_t& vmax,
                         bool& restart_out, VkPrimitiveTopology& topo,
                         bool& inline_draw, uint32_t& inline_stride) {
    inline_draw = false;
    inline_stride = 0;
    restart_out = false;
    vmin = ~0u;
    vmax = 0;
    topo = VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
    auto to_vk = [](Topo t) -> VkPrimitiveTopology {
        switch (t) {
        case Topo::Points: return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
        case Topo::LineList: return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
        case Topo::LineStrip: return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
        case Topo::LineLoop: return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
        case Topo::TriList: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        case Topo::TriStrip: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
        case Topo::TriFan: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN;
        default: return VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
        }
    };
    if (!g_inline.empty()) {
        for (uint32_t i = 0; i < 16; i++) {
            uint32_t f = R(VERTEX_ARRAY_FORMAT + i * 4);
            uint32_t size = (f >> 4) & 0xF;
            if (size) inline_stride += inline_host_bytes(f & 7, size);
        }
        if (!inline_stride) return false;
        uint32_t count = static_cast<uint32_t>(g_inline.size() * 4 / inline_stride);
        /* identity raw buffer, generated on the fly by the raw converter */
        static thread_local std::vector<uint32_t> ident;
        ident.resize(count);
        for (uint32_t i = 0; i < count; i++) ident[i] = i;
        rsxidx::Topo t;
        uint32_t n = convert_raw_new(ident.data(), count, prim, dst, dst_cap, vmin, vmax, restart_out, t);
        topo = to_vk(t);
        count_out = n;
        inline_draw = true;
        return n != 0;
    }
    uint32_t base_index = R(VERTEX_BASE_INDEX);
    if (g_indexed && !g_ranges.empty()) {
        uint32_t dma = R(INDEX_ARRAY_DMA);
        bool u16 = ((dma >> 4) & 0xF) == 1;
        uint32_t ea = lv2::rsx_address(R(INDEX_ARRAY_ADDRESS), dma & 0xF);
        if (!ea) return false;
        ea &= u16 ? ~1u : ~3u;
        uint32_t span = 0;
        for (auto [first, count] : g_ranges) span = std::max(span, first + count);
        if (!readable(ea, uint64_t(span) * (u16 ? 2 : 4))) return false;
        bool restart = R(RESTART_INDEX_ENABLE) != 0;
        uint32_t restart_value = R(RESTART_INDEX);
        if (u16 && restart_value > 0xFFFF) restart = false;
        uint32_t written = 0;
        uint32_t lo = ~0u, hi = 0;
        rsxidx::Topo t = Topo::Unknown;
        bool seg_restart_pending = false;
        for (size_t ri = 0; ri < g_ranges.size(); ri++) {
            auto [first, count] = g_ranges[ri];
            uint32_t rlo = ~0u, rhi = 0;
            bool rrst = false;
            rsxidx::Topo rt;
            /* Reserve the join sentinel BEFORE converting this range:
             * convert_indices_new writes at dst+written, so writing the
             * sentinel afterwards would overwrite its first index. The
             * sentinel mirrors expand()'s append() for the boundary
             * between build_indices ranges (strip/fan/loop families). */
            uint32_t join = (written && seg_restart_pending) ? 1 : 0;
            if (join) { dst[written] = RESTART; restart_out = true; }
            uint32_t n = convert_indices_new(vm::ptr(ea + first * (u16 ? 2 : 4)), count, u16,
                                             restart, restart_value, base_index, prim,
                                             dst + written + join, dst_cap - written - join, rlo, rhi, rrst, rt);
            if (!n) continue;
            written += join + n;
            if (n && (rt == Topo::TriStrip || rt == Topo::TriFan || rt == Topo::LineStrip || rt == Topo::LineLoop))
                seg_restart_pending = true;
            else
                seg_restart_pending = false;
            if (rrst) restart_out = true;
            t = rt;
            uint32_t vlo = rlo, vhi = rhi;
            if (vlo < lo) lo = vlo;
            if (vhi > hi) hi = vhi;
            (void)seg_restart_pending;
        }
        vmin = lo;
        vmax = hi;
        count_out = written;
        topo = to_vk(t);
        return written != 0 && topo != VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
    }
    if (!g_elements.empty()) {
        static thread_local std::vector<uint32_t> raw;
        raw.clear();
        raw.reserve(g_elements.size());
        for (uint32_t v : g_elements) raw.push_back((v + base_index) & 0xFFFFF);
        rsxidx::Topo t;
        uint32_t n = convert_raw_new(raw.data(), uint32_t(raw.size()), prim, dst, dst_cap, vmin, vmax, restart_out, t);
        topo = to_vk(t);
        count_out = n;
        return n != 0;
    }
    if (!g_ranges.empty()) {
        static thread_local std::vector<uint32_t> raw;
        raw.clear();
        uint32_t total = 0;
        for (auto [first, count] : g_ranges) total += count;
        raw.reserve(total + g_ranges.size());
        build_nonindexed_ranges(raw);
        rsxidx::Topo t;
        uint32_t n = convert_raw_new(raw.data(), uint32_t(raw.size()), prim, dst, dst_cap, vmin, vmax, restart_out, t);
        topo = to_vk(t);
        count_out = n;
        return n != 0;
    }
    return false;
}

void build_nonindexed_ranges(std::vector<uint32_t>& raw) {
    for (auto [first, count] : g_ranges) {
        if (!raw.empty()) raw.push_back(RESTART);
        size_t at = raw.size();
        raw.resize(at + count);
        uint32_t* dst = raw.data() + at;
        for (uint32_t n = 0; n < count; n++) dst[n] = first + n;
    }
}

uint32_t topology_class(VkPrimitiveTopology t) {
    if (t == VK_PRIMITIVE_TOPOLOGY_POINT_LIST) return 0;
    if (t == VK_PRIMITIVE_TOPOLOGY_LINE_LIST || t == VK_PRIMITIVE_TOPOLOGY_LINE_STRIP) return 1;
    return 2;
}

bool upload_uniform(const void* data, size_t size, VkDescriptorBufferInfo& out) {
    RingAlloc a;
    if (!ring_alloc((size + 15) & ~size_t(15), 256, a)) return false;
    std::memcpy(a.ptr, data, size);
    out = {a.buffer, a.offset, (size + 15) & ~size_t(15)};
    return true;
}

uint64_t g_ubuild_upload_hits[4];
uint64_t g_ubuild_upload_calls[4];
bool upload_uniform_cached(uint32_t slot, const void* data, size_t size, VkDescriptorBufferInfo& out) {
    struct Cached {
        uint64_t serial = ~0ull;
        uint32_t size = 0;
        uint8_t data[8192];   /* the largest block here is 512 literal vec4 */
        VkDescriptorBufferInfo info{};
    };
    static Cached cache[4];
    Cached& c = cache[slot];
    if (g_ubuild_on) g_ubuild_upload_calls[slot]++;
    uint64_t serial = frame_serial();
    if (c.serial == serial && c.size == size && std::memcmp(c.data, data, size) == 0) {
        if (g_ubuild_on) g_ubuild_upload_hits[slot]++;
        out = c.info;
        return true;
    }
    if (size > sizeof c.data) return upload_uniform(data, size, out);
    if (!upload_uniform(data, size, out)) return false;
    c.serial = serial;
    c.size = uint32_t(size);
    std::memcpy(c.data, data, size);
    c.info = out;
    return true;
}

/* 7 488 bytes of vertex constants into ring memory that is host-visible but
 * NOT cached. Streaming stores skip the read-for-ownership and the cache; the
 * destination is never read back by the CPU, only by the GPU. Measured on a
 * 2 224-draw replay (RADV, 5 reps): 754 ns/draw with memcpy, 630 with
 * _mm_stream_si128, same bytes. */
void copy_vp_constants(uint8_t* dst, const float* src) {
#if defined(__wasm__)
    std::memcpy(dst, src, sizeof g_vp_constants);
#else
    const __m128i* s = reinterpret_cast<const __m128i*>(src);
    __m128i* d = reinterpret_cast<__m128i*>(dst);
    for (uint32_t i = 0; i < sizeof g_vp_constants / 16; i++) _mm_stream_si128(d + i, _mm_loadu_si128(s + i));
    _mm_sfence();
#endif
}

void begin_pass(const gpu::SmallVector<Surface*, 4>& colors, Surface* depth, uint32_t w, uint32_t h) {
    bool same = g_pass.active && g_pass.color_count == colors.size() && g_pass.depth == depth && g_pass.width == w && g_pass.height == h;
    for (uint32_t i = 0; same && i < colors.size(); i++) same = g_pass.colors[i] == colors[i];
    if (same) return;
    end_pass();
    static const uint32_t submit_draws = std::getenv("GOWA_SUBMIT_DRAWS") ? static_cast<uint32_t>(std::atoi(std::getenv("GOWA_SUBMIT_DRAWS"))) : 150;
    if (submit_draws && g_draws_since_submit >= submit_draws) {
        g_draws_since_submit = 0;
        submit_partial();
    }
    for (Surface* s : colors) {
        transition(s, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        s->generation++;
        if (s->main) s->dirty = true;
    }
    if (depth) {
        transition(depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
        depth->generation++;
    }
    VkRenderingAttachmentInfo ca[4]{};
    for (size_t i = 0; i < colors.size(); i++) {
        ca[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        ca[i].imageView = colors[i]->view;
        ca[i].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ca[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        ca[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        g_pass.colors[i] = colors[i];
    }
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    if (depth) {
        da.imageView = depth->view;
        da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    float ps = colors.empty() ? (depth ? depth->scale : 1.0f) : colors[0]->scale;
    ri.renderArea = {{0, 0}, {up(w, ps), up(h, ps)}};
    ri.layerCount = 1;
    ri.colorAttachmentCount = static_cast<uint32_t>(colors.size());
    ri.pColorAttachments = ca;
    ri.pDepthAttachment = depth ? &da : nullptr;
    ri.pStencilAttachment = depth && depth->format == VK_FORMAT_D24_UNORM_S8_UINT ? &da : nullptr;
    vkCmdBeginRendering(frame_cmd(), &ri);
    g_pass.active = true;
    g_pass.color_count = static_cast<uint32_t>(colors.size());
    g_pass.depth = depth;
    g_pass.width = w;
    g_pass.height = h;
}

std::map<int, uint64_t> g_skip_lines;


bool skip(int line) {
    g_skip_lines[line]++;
    static const bool log_all = std::getenv("PS3BASE_SKIP_LOG") != nullptr;
    if (g_trace || log_all) LOG_INFO("rsx", "  draw skipped at line %d", line);
    return false;
}

bool g_mv_done = false;
std::string g_mv_hudless;
void mv_draw(const gpu::SmallVector<Surface*, 4>& colors, uint32_t w, uint32_t h, uint64_t fp_hash, uint64_t vp_hash, uint32_t verts);

/* Where do the seconds go? slowframe counts ~7.9 ms per draw and the mirror's own
 * marks explain at most 2 ms, so time the RENDERER side of a draw and the mirror call
 * separately: "before" is everything this function does up to the call, "mirror" is
 * wgpu::draw() itself. Printed every 1200 draws, in the readable log. */
static std::atomic<uint64_t> t_rdraw_before_us{0}, t_rdraw_mirror_us{0}, n_rdraw{0};

/* PS3BASE_DRAW_REGS histogram: what was written between BEGIN and END.
 * Diagnostic only -- it feeds draw_begin_dump(), nothing else. The reset used
 * to memset the whole 32 KiB histogram on every BEGIN even with the knob off
 * (measured by LD_PRELOAD probe on GTA: 11 180 x 32 KiB on the RSX FIFO thread,
 * ~1.9 us/draw, 92 % of the >=512 B memset bytes and the 14.2 % `rep stos`
 * sample of docs/perf/profil-draws.md). Reset now only when the knob is on, and
 * then only the slots that were touched: a begin writes a few dozen distinct
 * method registers, not 8 192. */
namespace {
uint32_t g_begin_reg_hist[0x2000] = {};
uint32_t g_begin_touched[0x2000];
uint32_t g_begin_ntouched = 0;
uint64_t g_begin_reg_total = 0;
bool g_begin_counting = false;
const bool g_begin_regs_on = std::getenv("PS3BASE_DRAW_REGS") != nullptr;
void begin_count_reset() {
    if (!g_begin_regs_on) {
        g_begin_counting = false;
        return;
    }
    for (uint32_t i = 0; i < g_begin_ntouched; i++) g_begin_reg_hist[g_begin_touched[i]] = 0;
    g_begin_ntouched = 0;
    g_begin_reg_total = 0;
    g_begin_counting = true;
}
void begin_count(uint32_t reg) {
    if (!g_begin_counting) return;
    const uint32_t slot = (reg >> 2) & 0x1FFF;
    if (g_begin_reg_hist[slot]++ == 0) g_begin_touched[g_begin_ntouched++] = slot;
    g_begin_reg_total++;
}
void draw_begin_dump() {
    static std::atomic<uint64_t> n{0};
    const uint64_t i = n.fetch_add(1);
    if (i >= 6) return;
    char buf[512];
    size_t o = 0;
    o += static_cast<size_t>(std::snprintf(buf + o, sizeof buf - o, "prim %u methods %llu regs:", g_prim,
                                           static_cast<unsigned long long>(g_begin_reg_total)));
    for (uint32_t k = 0; k < 6; k++) {
        uint32_t best = 0, bestc = 0;
        for (uint32_t r = 0; r < 0x2000; r++) {
            if (g_begin_reg_hist[r] > bestc) { bestc = g_begin_reg_hist[r]; best = r; }
        }
        if (!bestc || o + 32 >= sizeof buf) break;
        o += static_cast<size_t>(std::snprintf(buf + o, sizeof buf - o, " 0x%04x x%u", best << 2, bestc));
        g_begin_reg_hist[best] = 0;
    }
    LOG_INFO("rsx", "begin dump: %s", buf);
}
}  // namespace

bool draw() {
    /* Per-draw temporaries (inline vertex stream below, and nested scopes in
     * the wgpu mirror) carve from the thread-local arena instead of the heap;
     * this scope rewinds on every exit path, including the skip() returns. */
    gpu::FrameArenaScope arena_scope(gpu::frame_arena());
    const auto _rd_t0 = std::chrono::steady_clock::now();
    /* PS3BASE_DRAW_LOG: is draw() reached at all? "skipped at line" answers
     * where the decode gives up, but a run where nothing is logged needs the
     * other question answered first. */
    {
        static const bool log_in = std::getenv("PS3BASE_DRAW_LOG") != nullptr;
        static std::atomic<uint32_t> seen{0};
        if (log_in) {
            const uint32_t n = seen.fetch_add(1, std::memory_order_relaxed);
            if ((n % 200) == 0) LOG_INFO("rsx", "draw entered #%u", n);
        }
    }
    /* PS3BASE_DRAW_REGS: which methods the title actually wrote between BEGIN
     * and END. A quad that arrives with every vertex source empty is either a
     * title that filled its vertex list through a method this runtime does not
     * route to g_inline/g_ranges, or one that submitted nothing at all -- and
     * only the register histogram tells those apart. Counted only while the
     * knob is on, so the hot path is untouched. */
    static const bool regs_on = std::getenv("PS3BASE_DRAW_REGS") != nullptr;
    if (regs_on) draw_begin_dump();
    {
        static std::atomic<uint32_t> dn{0};
        static const bool on = std::getenv("PS3BASE_VTX_LOG") != nullptr;
        if (on) {
            const uint32_t n2 = dn.fetch_add(1);
            /* Log late draws only: the text appears after ~8 s and the early
             * ones have no attributes enabled yet. */
            if ((n2 % 400) == 0) log_attributes("draw", g_regs);
        }
    }
    /* Without Vulkan there is no command buffer and no objects to create, but
     * the decode below still has to run: it is what feeds the wgpu backend,
     * which is the only renderer an app container has. */
    const bool vk_ok = gpu::enabled();
    VkCommandBuffer cmd = vk_ok ? frame_cmd() : VK_NULL_HANDLE;
    if (vk_ok && !init_objects()) return skip(__LINE__);
    uint64_t ph = ticks();
    VpEntry* vp = vertex_program();
    if (!vp || !vp->ready.load(std::memory_order_acquire) || !vp->ok) return skip(__LINE__);
    uint32_t fp_ea = fp_address();
    FpEntry* fp = fragment_program(fp_ea);
    if (!fp || !fp->ready.load(std::memory_order_acquire) || !fp->ok) return skip(__LINE__);
    uint32_t w = clip_w(), h = clip_h();
    if (!w || !h) return skip(__LINE__);
    bool imv_draw = false;
    gpu::SmallVector<Surface*, 4> colors = color_targets();
    Surface* depth = depth_target();
    if (g_prim == 8) {
        /* PS3BASE_DRAW_TEX: the surface this draw actually renders into, as
         * color_targets() resolved it -- not a reconstruction from the offset
         * register, which reads 0 for this title's surfaces. */
        static const bool tlog2 = std::getenv("PS3BASE_DRAW_TEX") != nullptr;
        if (tlog2) {
            static std::atomic<uint64_t> cn{0};
            if (cn.fetch_add(1) < 40)
                LOG_INFO("rsx", "imv draw targets %zu: c0 off 0x%x %ux%u fmt %d depth off 0x%x %ux%u",
                         colors.size(), colors.empty() ? 0u : colors[0]->offset,
                         colors.empty() ? 0u : colors[0]->width, colors.empty() ? 0u : colors[0]->height,
                         colors.empty() ? 0 : int(colors[0]->format), depth ? depth->offset : 0u,
                         depth ? depth->width : 0u, depth ? depth->height : 0u);
        }
    }
    if (colors.empty() && !depth) {
        static int logged = 0;
        if (logged++ < 10) LOG_INFO("rsx", "no target: color target 0x%x dmaA 0x%x dmaB 0x%x zeta dma 0x%x fmt 0x%x offA 0x%x offZ 0x%x pitchA 0x%x clip %ux%u", R(SURFACE_COLOR_TARGET), R(CONTEXT_DMA_COLOR_A),
                                    R(CONTEXT_DMA_COLOR_B), R(CONTEXT_DMA_ZETA), R(SURFACE_FORMAT), R(SURFACE_COLOR_AOFFSET), R(SURFACE_ZETA_OFFSET), R(0x020C), w, h);
        return skip(__LINE__);
    }
    bool inline_draw = false;
    uint32_t inline_stride = 0;
    g_stats.phase[0] += ticks() - ph;
    ph = ticks();
    /* Fused index build straight into the ring: one write per index, no raw
     * intermediate, no expand pass, no min/max rescan, no memcpy. Capacity
     * is the worst case of the old pipeline: quads expand 4->6 (+50%),
     * line strips add one closing vertex per segment, multi-range joins
     * add one sentinel per boundary. */
    uint32_t index_cap = 64;
    {
        uint32_t span = 0;
        for (auto [first, count] : g_ranges) span = std::max(span, first + count);
        uint64_t cap = uint64_t(span) * 3 / 2 + g_ranges.size() * 2 + 64;
        if (!g_elements.empty()) cap = std::max<uint64_t>(cap, uint64_t(g_elements.size()) * 3 / 2 + 64);
        if (!g_inline.empty()) cap = std::max<uint64_t>(cap, uint64_t(g_inline.size()) * 4);
        if (!g_imv.empty()) cap = std::max<uint64_t>(cap, uint64_t(g_imv.size()) * 3 / 2 + 64);
        index_cap = cap > 0xFFFFFFFFull ? 0xFFFFFFFFu : uint32_t(cap);
    }
    RingAlloc ib;
    if (!ring_alloc(uint64_t(index_cap) * 4, 16, ib)) return skip(__LINE__);
    bool restart = false;
    VkPrimitiveTopology topo = VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
    uint32_t vmin = ~0u, vmax = 0, index_count = 0;
    bool have_indices = build_indices_fused(g_prim, reinterpret_cast<uint32_t*>(ib.ptr), index_cap,
                                            index_count, vmin, vmax, restart, topo,
                                            inline_draw, inline_stride);
    /* Immediate vertices: no draw command was issued, so the vertex list is
     * the one collected between BEGIN and END. Synthesise its indices and
     * let the attribute loop below take each value from g_imv. The old path
     * synthesised identity indices into raw and ran them through expand();
     * the fused converter does the same in one pass over the identity. */
    if (!have_indices && !g_imv.empty() && g_ranges.empty() && g_elements.empty() && g_inline.empty()) {
        static thread_local std::vector<uint32_t> ident;
        ident.resize(g_imv.size());
        for (size_t v = 0; v < g_imv.size(); v++) ident[v] = static_cast<uint32_t>(v);
        rsxidx::Topo t;
        index_count = convert_raw_new(ident.data(), uint32_t(ident.size()), g_prim,
                                      reinterpret_cast<uint32_t*>(ib.ptr), index_cap,
                                      vmin, vmax, restart, t);
        topo = t == rsxidx::Topo::Points ? VK_PRIMITIVE_TOPOLOGY_POINT_LIST
               : t == rsxidx::Topo::LineList ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST
               : t == rsxidx::Topo::LineStrip || t == rsxidx::Topo::LineLoop ? VK_PRIMITIVE_TOPOLOGY_LINE_STRIP
               : t == rsxidx::Topo::TriList ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST
               : t == rsxidx::Topo::TriStrip ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP
               : t == rsxidx::Topo::TriFan ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN
               : VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
        inline_draw = true;
        inline_stride = 16;
        imv_draw = true;
        have_indices = index_count != 0 && topo != VK_PRIMITIVE_TOPOLOGY_MAX_ENUM;
    }
    if (!have_indices) {
        /* PS3BASE_DRAW_SKIP_LOG: name what was empty. A skipped draw that
         * only increments a counter says nothing about whether the title
         * submitted no primitives, submitted them without a draw command,
         * or used a primitive this expander does not know. The fields below
         * separate those cases: g_prim names the primitive, the
         * range/element/inline counts say how the vertex list was built,
         * and topo says whether the fused converter recognised it. */
        static const bool skip_log = std::getenv("PS3BASE_DRAW_SKIP_LOG") != nullptr;
        size_t raw_hint = 0;
        for (auto [first, count] : g_ranges) raw_hint += count;
        if (skip_log) {
            static std::atomic<uint64_t> n{0};
            const uint64_t i = n.fetch_add(1);
            if (i < 40 || (i % 200) == 0)
                LOG_INFO("rsx", "draw skip: prim %u topo %d ranges %zu elements %zu inline %zu indexed %d raw %zu imv %zu vtxfmt0 0x%x stride0 %u",
                         g_prim, static_cast<int>(topo), g_ranges.size(), g_elements.size(), g_inline.size(),
                         g_indexed ? 1 : 0, raw_hint, g_imv.size(), R(VERTEX_ARRAY_FORMAT), inline_stride);
        }
        return skip(__LINE__);
    }
    if (vmin > vmax || vmax - vmin > (1u << 20)) return skip(__LINE__);
    uint32_t vcount = vmax - vmin + 1;

    uint32_t sx = R(SCISSOR_HORIZONTAL) & 0xFFFF, sw = R(SCISSOR_HORIZONTAL) >> 16;
    uint32_t sy = R(SCISSOR_VERTICAL) & 0xFFFF, sh = R(SCISSOR_VERTICAL) >> 16;
    uint32_t x0 = std::min(sx, w), y0 = std::min(sy, h), x1 = std::min(sx + sw, w), y1 = std::min(sy + sh, h);
    if (x1 <= x0 || y1 <= y0) return skip(__LINE__);

    g_stats.phase[1] += ticks() - ph;
    ph = ticks();
    VkWriteDescriptorSet writes[24]{};
    VkDescriptorImageInfo images[20]{};
    uint32_t nw = 0, ni = 0;
    float tex_scales[16];
    Texture* texture_units[16] = {};
    /* Per-unit component mappings. A single global held whichever unit was
     * bound last, so every unit of a multi-texture draw got the LAST unit's
     * remap -- the logo's white background was sampled through the glyph
     * atlas's mapping. */
    VkComponentMapping texture_mappings[16]{};
    for (float& v : tex_scales) v = 1.0f;
    uint64_t bind_start = ticks();
    for (uint32_t u = 0; u < 16; u++) {
        if (!(fp->textures & (1u << u))) continue;
        /* PS3BASE_DRAW_TEX: which texture the draw actually samples, at what EA,
         * and what that memory holds right now. "The film never reaches its
         * texture" needs the sampled address on the record, not an inference
         * from the bind list. Read-only. */
        {
            static const bool tlog = std::getenv("PS3BASE_DRAW_TEX") != nullptr;
            if (tlog) {
                static std::atomic<uint64_t> tn{0};
                const uint64_t k = tn.fetch_add(1);
                if (k < 60 || (k % 500) == 0) {
                    const TextureRegs t = texture_regs(u);
                    const uint32_t tea = lv2::rsx_address(t.offset, (t.format & 3) - 1);
                    const uint32_t w0 = (tea && readable(tea, 8)) ? vm::read32(tea) : 0;
                    const uint32_t w1 = (tea && readable(tea, 8)) ? vm::read32(tea + 4) : 0;
                    const uint32_t cto = R(SURFACE_COLOR_AOFFSET);
                    const uint32_t cea = lv2::rsx_address(cto, (R(SURFACE_FORMAT) & 3) - 1);
                    const uint32_t cw0 = (cea && readable(cea, 8)) ? vm::read32(cea) : 0;
                    LOG_INFO("rsx", "draw tex unit %u off 0x%x fmt 0x%x ea 0x%08x words %08x %08x imv %d prim %u | ctarget off 0x%x ea 0x%08x w0 %08x",
                             u, t.offset, t.format, tea, w0, w1, imv_draw ? 1 : 0, g_prim, cto, cea, cw0);
                }
            }
        }
        g_last_bound_texture = nullptr;
        Binding b = bind_texture(u, (fp->dims >> (u * 2)) & 3, colors, depth);
        texture_units[u] = g_last_bound_texture;
        texture_mappings[u] = g_last_bound_mapping;
        tex_scales[u] = b.scale;
        images[ni] = {b.sampler, b.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        writes[nw] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, VK_NULL_HANDLE, 32 + u, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &images[ni], nullptr, nullptr};
        nw++;
        ni++;
    }
    g_stats.phase[7] += ticks() - bind_start;
    /* WHY does the fullscreen composite program come with NO texture? Measured
     * 0.8.28.0: skipping draws with an empty texture mask removes the magenta and
     * restores the HUD colours, so that draw paints the frame -- yet fp->textures
     * says it samples nothing. Print what the GAME left in the texture registers
     * and what this renderer resolved, for that exact program, so "the registers
     * are empty" and "the registers hold a texture we failed to resolve" are told
     * apart. Log only. */
    if (fp->hash == 0xd962a5a2efcab5cduLL) {
        /* Skip the first 200 occurrences (boot/menu draws): the in-game quad at
         * t=64s is hundreds of occurrences in, and every clock-based gate so far
         * (frame_draw, frame_serial, steady_clock) was already past its
         * threshold at boot. Counted on THIS program, nothing else can drift. */
        static std::atomic<uint32_t> nprobe{0};
        const uint32_t occ = nprobe.fetch_add(1, std::memory_order_relaxed);
        if (occ >= 5000 && occ < 5006) {
            std::string regs;
            std::string resolved;
            for (uint32_t u = 0; u < 4; ++u) {
                const uint32_t b = 0x1A00 + u * 0x20;
                char m[128];
                std::snprintf(m, sizeof m, " u%u[off 0x%x fmt 0x%x addr 0x%x c0 0x%x]",
                              u, R(b) & 0x7FFFFFFF, R(b + 4), R(b + 8), R(b + 0xC));
                regs += m;
                std::snprintf(m, sizeof m, " u%u:%s", u, texture_units[u] ? "texture" : "none");
                resolved += m;
            }
            LOG_INFO("rsx", "composite probe fp d962a5a2: fp->textures 0x%x, dims 0x%x, colors %zu, depth %d, surface %ux%u |%s |%s",
                     fp->textures, fp->dims, colors.size(), depth ? 1 : 0, w, h,
                     regs.c_str(), resolved.c_str());
        }
    }
    static const VkSampler dummy_sampler = sampler(TextureRegs{}, 1, false);
    for (uint32_t t = 0; t < 4; t++) {
        images[ni] = {dummy_sampler, g_dummy[1].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        writes[nw] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, VK_NULL_HANDLE, 16 + t, 0, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &images[ni], nullptr, nullptr};
        nw++;
        ni++;
    }

    {
        static const bool dbg = std::getenv("PS3BASE_TEXDBG") != nullptr;
        static std::atomic<uint32_t> shown{0};
        /* Only count draws that actually bind the atlas: the early ones trip the
         * budget and the text draws happen much later. */
        if (dbg) {
            /* Identify the text draw by the atlas offset in any bound unit. */
            bool is_text = false;
            for (uint32_t u = 0; u < 16; u++) {
                if (!(fp->textures & (1u << u))) continue;
                const uint32_t off = R(0x1A00 + u * 0x20) & 0x7FFFFFFF;
                if (off == 0x3d3f200 || off == 0x3dbfc00) is_text = true;
            }
            if (is_text && shown.fetch_add(1) < 4) {
                LOG_INFO("texdbg", "===== TEXT DRAW fp %016llx textures_mask 0x%x",
                         (unsigned long long)fp->hash, fp->textures);
                for (uint32_t u = 0; u < 16; u++) {
                    if (!(fp->textures & (1u << u))) continue;
                    const uint32_t b = 0x1A00 + u * 0x20;
                    const uint32_t off = R(b) & 0x7FFFFFFF;
                    const uint32_t fmt = R(b + 4);
                    const uint32_t c0 = R(b + 0xC);
                    const uint32_t c1 = R(b + 0x10);
                    const uint32_t addr = R(b + 0x8);
                    const uint32_t filt = R(b + 0x14);
                    const uint32_t rect = R(b + 0x18);
                    const uint32_t code = (fmt >> 8) & 0xFF;
                    VkComponentMapping m = texture_mapping(code & ~0x60u, c1);
                    LOG_INFO("texdbg",
                             "unit %u off 0x%x fmt 0x%02x rect %ux%u c0 0x%08x c1 0x%08x "
                             "addr 0x%08x filt 0x%08x dim %u",
                             u, off, code, rect >> 16, rect & 0xFFFF, c0, c1, addr, filt,
                             (fp->dims >> (u * 2)) & 3);
                    LOG_INFO("texdbg",
                             "  vk mapping r=%d g=%d b=%d a=%d  (CONTROL1 sel/ctl: "
                             "r %u/%u g %u/%u b %u/%u a %u/%u)",
                             int(m.r), int(m.g), int(m.b), int(m.a),
                             (c1 >> 0) & 3, (c1 >> 8) & 3, (c1 >> 2) & 3, (c1 >> 10) & 3,
                             (c1 >> 4) & 3, (c1 >> 12) & 3, (c1 >> 6) & 3, (c1 >> 14) & 3);
                    LOG_INFO("texdbg",
                             "  wrap U 0x%x V 0x%x W 0x%x  minf %u magf %u  lod min %u max %u",
                             addr & 0xF, (addr >> 8) & 0xF, (addr >> 16) & 0xF,
                             (filt >> 16) & 7, (filt >> 24) & 7,
                             (c0 >> 19) & 0xFFF, (c0 >> 7) & 0xFFF);
                }
            }
        }
    }

    uint64_t serial = frame_serial();
    UBuildProbe& pb = ubuild_probe();
    const bool probe = pb.on;
    uint64_t t0 = probe ? ticks() : 0, t1 = t0;
    uint32_t flags = 0;
    uint64_t hits0[4] = {};
    if (probe) for (int i = 0; i < 4; i++) hits0[i] = g_ubuild_upload_hits[i];
    VkDescriptorBufferInfo ubo[4];
    /* PS3BASE_UBUILD_BASE=1 keeps the base construction for the A/B: same
     * binary, same minute, only the two construction changes differ. */
    static const bool ubuild_base = std::getenv("PS3BASE_UBUILD_BASE") != nullptr;
    /* PS3BASE_UBUILD_VERIFY: rebuild the literal block the base way and memcmp
     * it against the in-place one, and memcmp the block the GPU will read
     * against g_vp_constants. Counts are logged at exit: the proof is the
     * number of draws checked, not a description. Gated, so off in the A/B. */
    static const bool ubuild_verify = std::getenv("PS3BASE_UBUILD_VERIFY") != nullptr;
    if (ubuild_verify) {
        static const bool once = (std::atexit(ubuild_verify_report), true);
        (void)once;
    }
    if (g_vp_constants_dirty || g_vp_constants_serial != serial) {
        uint64_t ta = probe ? ticks() : 0;
        if (!ring_alloc(sizeof g_vp_constants, 256, g_vp_constants_alloc)) return skip(__LINE__);
        if (probe) { uint64_t tb = ticks(); pb.s[pb.n].ns[8] = ubuild_ns(ta, tb); pb.sum[8] += pb.s[pb.n].ns[8]; ta = tb; }
        if (ubuild_base) std::memcpy(g_vp_constants_alloc.ptr, g_vp_constants, sizeof g_vp_constants);
        else copy_vp_constants(g_vp_constants_alloc.ptr, g_vp_constants);
        g_vp_constants_dirty = false;
        g_vp_constants_serial = serial;
        flags |= 1;
        if (ubuild_verify) {
            g_ubuild_verify_draws++;
            if (std::memcmp(g_vp_constants_alloc.ptr, g_vp_constants, sizeof g_vp_constants) != 0) g_ubuild_verify_vp_bad++;
            /* the run is killed by its timeout, so the proof must not wait for atexit */
            if ((g_ubuild_verify_draws & 0x3FF) == 0) ubuild_verify_report();
        }
    }
    ubo[0] = {g_vp_constants_alloc.buffer, g_vp_constants_alloc.offset, sizeof g_vp_constants};
    if (probe) { t1 = ticks(); pb.s[pb.n].ns[0] = ubuild_ns(t0, t1); t0 = t1; }
    struct VertexState {
        float scale[4];
        float offset[4];
        float surface[4];
        uint32_t flags[4];
    } vs{};
    for (uint32_t i = 0; i < 4; i++) {
        vs.scale[i] = RF(VIEWPORT_SCALE + i * 4);
        vs.offset[i] = RF(VIEWPORT_OFFSET + i * 4);
    }
    vs.surface[0] = float(w);
    vs.surface[1] = float(h);
    vs.surface[2] = 1.0f / w;
    vs.surface[3] = 1.0f / h;
    vs.flags[0] = R(OUTPUT_MASK);
    vs.flags[1] = R(TWO_SIDE_LIGHT) ? 1 : 0;
    vs.flags[2] = R(POINT_SIZE);
    vs.flags[3] = R(BRANCH_BITS);
    if (probe) { t1 = ticks(); pb.s[pb.n].ns[1] = ubuild_ns(t0, t1); t0 = t1; }
    if (!upload_uniform_cached(1, &vs, sizeof vs, ubo[1])) return skip(__LINE__);
    if (probe) { t1 = ticks(); pb.s[pb.n].ns[2] = ubuild_ns(t0, t1); t0 = t1; }
    /* The literal block is rebuilt in place: a std::vector::assign here zeroed
     * the whole block and then wrote it again, every draw, before the upload's
     * own memcmp walked it a third time. The slots come from the decompiler,
     * which cannot exceed the 512 RSX constant slots. */
    static float lits[512 * 4];
    static size_t lits_n = 0;
    const size_t nlits = fp->literal_slots.size();
    const size_t want = std::max<size_t>(1, nlits);
    /* Slots 0..nlits-1 are rewritten below; only a block with no literal at all
     * keeps a zero vec4, exactly as the base's assign(want*4, 0.0f) did. Zeroing
     * the whole block every draw was the work this removes. */
    if (want > nlits) std::memset(lits + nlits * 4, 0, (want - nlits) * 16);
    lits_n = want;
    for (size_t i = 0; i < nlits; i++) {
        uint32_t a = fp_ea + (fp->start_slot + fp->literal_slots[i]) * 16;
        for (uint32_t k = 0; k < 4; k++) {
            uint32_t v = vm::read32(a + k * 4);
            v = (v << 16) | (v >> 16);
            std::memcpy(&lits[i * 4 + k], &v, 4);
        }
    }
    if (ubuild_verify && !ubuild_base) {
        static float ref[512 * 4];
        std::memset(ref, 0, want * 16);
        for (size_t i = 0; i < nlits; i++) {
            uint32_t a = fp_ea + (fp->start_slot + fp->literal_slots[i]) * 16;
            for (uint32_t k = 0; k < 4; k++) {
                uint32_t v = vm::read32(a + k * 4);
                v = (v << 16) | (v >> 16);
                std::memcpy(&ref[i * 4 + k], &v, 4);
            }
        }
        g_ubuild_verify_lits++;
        if (std::memcmp(ref, lits, want * 16) != 0) g_ubuild_verify_lits_bad++;
    }
    if (probe) { t1 = ticks(); pb.s[pb.n].ns[3] = ubuild_ns(t0, t1); t0 = t1; }
    if (!upload_uniform_cached(2, lits, lits_n * 16, ubo[2])) return skip(__LINE__);
    if (probe) { t1 = ticks(); pb.s[pb.n].ns[4] = ubuild_ns(t0, t1); t0 = t1; }
    if (mv::enabled() && fp->hash == mv::kCameraVelocityFp && !colors.empty()) mv::set_camera(lits, lits_n, colors[0]->offset, texture_regs(1).offset);
    struct FragmentState {
        float window[4];
        float fog[4];
        uint32_t flags[4];
        float texscale[16];
    } fs{};
    for (uint32_t u = 0; u < 16; u++) fs.texscale[u] = tex_scales[u];
    fs.fog[2] = colors.empty() ? (depth ? depth->scale : 1.0f) : colors[0]->scale;
    uint32_t win = R(SHADER_WINDOW);
    uint32_t cfmt = R(SURFACE_FORMAT) & 0x1F;
    uint32_t aref = R(ALPHA_REF);
    float alpha_ref;
    if (cfmt == 0xB) alpha_ref = half_to_float(uint16_t(aref));
    else if (cfmt == 0xC || cfmt == 0xD) std::memcpy(&alpha_ref, &aref, 4);
    else alpha_ref = (aref & 0xFF) / 255.0f;
    fs.window[0] = float(win & 0xFFF);
    fs.window[1] = ((win >> 12) & 0xF) ? 1.0f : 0.0f;
    fs.window[2] = ((win >> 16) & 0xF) ? 1.0f : 0.0f;
    fs.window[3] = alpha_ref;
    fs.fog[0] = RF(FOG_PARAMS);
    fs.fog[1] = RF(FOG_PARAMS + 4);
    bool srgb_out = R(SHADER_PACKER) && !(R(SHADER_CONTROL) & 0x40) && cfmt != 0xB && cfmt != 0xC && cfmt != 0xD && !(g_experiment & 128);
    fs.flags[0] = (R(ALPHA_TEST_ENABLE) ? 1u : 0u) | (srgb_out ? 2u : 0u);
    fs.flags[1] = R(FOG_MODE);
    fs.flags[2] = R(ALPHA_FUNC) & 7;
    static uint32_t fp_debug = std::getenv("GOWA_FP_DEBUG") ? std::atoi(std::getenv("GOWA_FP_DEBUG")) : 0;
    fs.flags[3] = fp_debug;
    if (probe) { t1 = ticks(); pb.s[pb.n].ns[5] = ubuild_ns(t0, t1); t0 = t1; }
    if (!upload_uniform_cached(3, &fs, sizeof fs, ubo[3])) return skip(__LINE__);
    if (probe) {
        t1 = ticks();
        UBuildSample& s = pb.s[pb.n];
        s.ns[6] = ubuild_ns(t0, t1);
        s.nlits = uint32_t(fp->literal_slots.size());
        if (g_ubuild_upload_hits[1] != hits0[1]) flags |= 2;
        if (g_ubuild_upload_hits[2] != hits0[2]) flags |= 4;
        if (g_ubuild_upload_hits[3] != hits0[3]) flags |= 8;
        s.flags = flags;
        s.frame = uint32_t(serial);
        s.dwords = uint32_t(std::min<uint64_t>(pb.dwords, 0xFFFFFFFFu));
        if (pb.dhi > pb.dlo && pb.dhi - pb.dlo > pb.dspan_max) pb.dspan_max = pb.dhi - pb.dlo;
        pb.dwords = 0;
        pb.dlo = 468 * 4;
        pb.dhi = 0;
        pb.draws++;
        for (int i = 0; i < 9; i++) pb.sum[i] += s.ns[i];
        if (flags & 1) pb.vp_copy++;
        if (flags & 2) pb.vs_reuse++;
        if (flags & 4) pb.lits_reuse++;
        if (flags & 8) pb.fs_reuse++;
        if (++pb.n == 4096) ubuild_probe_flush();
        t0 = t1;
    }
    for (uint32_t i = 0; i < 4; i++) {
        writes[nw] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, VK_NULL_HANDLE, i, 0, 1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, nullptr, &ubo[i], nullptr};
        nw++;
    }

    g_stats.phase[2] += ticks() - ph;
    ph = ticks();
    VkBuffer vbufs[16];
    VkDeviceSize voffs[16];
    VkDeviceSize vstrides[16];
    const float* vdata[16] = {};
    uint32_t div_ops = R(FREQUENCY_DIVIDER);
    uint32_t inline_offset = 0;
    /* Byte-swapped inline vertex words, in arena memory for this draw only
     * (decoded below, never stored). stream_n is the byte length the decode
     * loop bounds-checks against, exactly as stream.size() did. */
    uint8_t* stream = nullptr;
    size_t stream_n = 0;
    if (inline_draw) {
        /* combine-v1: alloc-arena (perf/alloc) + bswap vectorise de
         * perf/index (parite pinnee dans index_parity). */
        stream_n = g_inline.size() * 4;
        stream = gpu::frame_arena().alloc_array<uint8_t>(stream_n);
        bswap_stream_new(g_inline.data(), stream, g_inline.size());
    }
    struct PendingDecode {
        uint32_t type, size, stride;
        const uint8_t* src;
        float* out;
    };
    PendingDecode pending[16];
    uint32_t npending = 0;
    const float* gpu_check[16] = {};
    uint32_t check_ea[16] = {};
    for (uint32_t i = 0; i < 16; i++) {
        uint32_t f = R(VERTEX_ARRAY_FORMAT + i * 4);
        uint32_t type = f & 7, size = (f >> 4) & 0xF, stride = (f >> 8) & 0xFF, freq = f >> 16;
        uint32_t host = size ? inline_host_bytes(type, size) : 0;
        uint32_t my_inline = inline_offset;
        if (inline_draw) inline_offset += host;
        if (!(vp->inputs & (1u << i))) continue;
        RingAlloc a;
        /* Immediate-mode draws ignore the array format entirely (RPCS3
         * RSXDrawCommands: in immediate rendering all vertex setup is
         * ignored, and a push buffer with >1 vertex wins over the array).
         * A size-0 (disabled) array format therefore must not collapse an
         * imv_draw attribute to its single last immediate value: the
         * per-vertex values in g_imv are the vertices. */
        bool constant = !size && !imv_draw;
        uint32_t base = 0;
        if (!constant && !inline_draw) {
            uint32_t off = R(VERTEX_ARRAY_OFFSET + i * 4);
            base = lv2::rsx_address((R(VERTEX_BASE_OFFSET) + (off & 0x7FFFFFFF)) & 0x0FFFFFFF, off >> 31);
            if (!base) constant = true;
        }
        if (constant) {
            if (!ring_alloc(16, 16, a)) return skip(__LINE__);
            /* An attribute with no array (or an unresolvable base) takes its value
             * from the immediate registers NV4097_SET_VERTEX_DATA4F_M, which the
             * title sets. Falling back to a literal (0,0,0,1) instead discards
             * them: the shader then reads a constant where the game supplied
             * per-draw data, and anything derived from it is wrong. The literal is
             * only the last resort, when the immediate was never set either. */
            static const float implicit_default[4] = {0, 0, 0, 1};
            const bool imm_set = g_imm_set[i];
            std::memcpy(a.ptr, imm_set ? g_imm[i] : implicit_default, 16);
            vbufs[i] = a.buffer;
            voffs[i] = a.offset;
            vstrides[i] = 0;
            vdata[i] = reinterpret_cast<const float*>(a.ptr);
            continue;
        }
        if (!constant && !inline_draw && type == 2 && size == 3 && stride == 12 && freq <= 1 && edge_compute::enabled()) {
            std::shared_ptr<const edge::gpu::Record> rec = edge::gpu::find(base);
            RingAlloc ga;
            if (rec && vmax < rec->nv && edge_compute::expand(*rec, ga)) {
                if (!edge_compute::verify()) {
                    vbufs[i] = ga.buffer;
                    voffs[i] = ga.offset + VkDeviceSize(vmin) * 16;
                    vstrides[i] = 16;
                    vdata[i] = nullptr;
                    continue;
                }
                gpu_check[i] = reinterpret_cast<const float*>(ga.ptr) + size_t(vmin) * 4;
                check_ea[i] = base;
            }
        }
        if (!ring_alloc(uint64_t(vcount) * 16, 16, a)) return skip(__LINE__);
        float* out = reinterpret_cast<float*>(a.ptr);
        if (imv_draw) {
            /* Value of attribute i for vertex v, straight out of the immediate
             * submission. Attributes the title never wrote keep the constant
             * already uploaded above. Every vertex in [vmin, vmin+vcount) is
             * written below -- the loop bound covers the whole range -- so the
             * previous memset(out, 0, vcount*16) only zeroed bytes that were
             * overwritten immediately after. It is removed; the bytes produced
             * are identical. */
            const uint32_t covered = std::min<uint32_t>(vcount, g_imv.size() > vmin ? uint32_t(g_imv.size() - vmin) : 0);
            for (uint32_t v = 0; v < covered; v++) {
                if (g_imv[vmin + v].have[i])
                    std::memcpy(out + v * 4, g_imv[vmin + v].attr[i], 16);
                else
                    std::memcpy(out + v * 4, g_imm[i], 16);
            }
            if (covered < vcount) std::memset(out + size_t(covered) * 4, 0, size_t(vcount - covered) * 16);
        } else if (inline_draw) {
            /* One strided run per attribute instead of a scalar
             * decode_attribute per vertex: same formulas, SSE when the
             * (type,size) has a vector form, scalar fallback otherwise.
             * The bounds check the scalar loop did per vertex becomes one
             * check on the last vertex -- the stream is exactly
             * count * inline_stride bytes, and vertices past the end keep
             * whatever the ring held, as before (decode was skipped). */
            uint32_t last_pos = size_t(vmin + vcount - 1) * inline_stride + my_inline;
            if (vcount && last_pos + attribute_bytes(type, size) <= stream_n)
                decode_vertices_new(type, size, &stream[size_t(vmin) * inline_stride + my_inline],
                                    inline_stride, vcount, out);
            else if (vcount) {
                /* partial tail: vertices inside the stream decode, the rest
                 * keep the old behaviour (untouched ring memory) */
                uint32_t fit = 0;
                if (inline_stride)
                    fit = uint32_t((stream_n - my_inline) / inline_stride);
                if (fit > vmin) fit -= vmin; else fit = 0;
                if (fit > vcount) fit = vcount;
                if (fit)
                    decode_vertices_new(type, size, &stream[size_t(vmin) * inline_stride + my_inline],
                                        inline_stride, fit, out);
            }
        } else {
            uint32_t last = stride == 0 ? 0 : freq > 1 ? ((div_ops >> i) & 1 ? freq - 1 : vmax / freq) : vmax;
            if (!readable(base, uint64_t(last) * stride + attribute_bytes(type, size))) return skip(__LINE__);
            if (stride && freq <= 1) {
                /* perf/vtxcache: cache du decode sur la plage complete
                 * [0..vmax]. Hit: le decode memorise est recopie a
                 * l offset vmin. Miss: decode de la plage complete (une
                 * fois par geometrie), recopie de la tranche [vmin..vmax]
                 * dans le ring, memorisation. Hors eligibilite ou trace:
                 * chemin historique (pending) inchange. */
                const uint32_t full_count = vmax + 1;
                if (!g_trace && vtxcache_enabled() && vtxcache_eligible(type, size, stride, full_count)) {
                    if (!vtxcache_hit(base, type, size, stride, full_count, vmin, vcount, out)) {
                        std::vector<float> full(size_t(full_count) * 4);
                        const uint64_t dt0 = ticks();
                        decode_vertices(type, size, vm::ptr(base), stride, full_count, full.data());
                        g_stats.vtx_dec_ticks += ticks() - dt0;
                        g_stats.vtx_decodes++;
                        std::memcpy(out, full.data() + size_t(vmin) * 4, size_t(vcount) * 16);
                        vtxcache_store(base, type, size, stride, full_count, full.data());
                    }
                } else {
                    pending[npending++] = {type, size, stride, vm::ptr(base + vmin * stride), out};
                }
            } else {
                for (uint32_t v = 0; v < vcount; v++) {
                    uint32_t idx = vmin + v;
                    uint32_t element = idx;
                    if (stride == 0) element = 0;
                    else if (freq > 1) element = (div_ops >> i) & 1 ? idx % freq : idx / freq;
                    decode_attribute(type, size, vm::ptr(base + element * stride), out + v * 4);
                }
            }
            if (g_trace && stride && freq <= 1) {
                uint32_t bytes = (vmax + 1) * stride;
                g_vb_checks.push_back({g_frame_draw, i, base, bytes, vb_hash(base, bytes)});
            }
        }
        vbufs[i] = a.buffer;
        voffs[i] = a.offset;
        vstrides[i] = 16;
        vdata[i] = out;
    }
    for (uint32_t v0 = 0; v0 < vcount; v0 += 256) {
        uint32_t nv = std::min<uint32_t>(256, vcount - v0);
        for (uint32_t k = 0; k < npending; k++) {
            const PendingDecode& d = pending[k];
            decode_vertices(d.type, d.size, d.src + size_t(v0) * d.stride, d.stride, nv, d.out + size_t(v0) * 4);
        }
    }
    /* COMPOSITE QUAD PROBE (log only). fp d962a5a2efcab5cd is one slot, and
     * skipping it removed a fullscreen opaque magenta in 0.8.28.0. A one-slot
     * program that samples nothing can only tint through (1) the vertex colour
     * it copies, (2) the immediate attribute SET_VERTEX_DATA4F the game set when
     * that attribute has no array, or (3) a blend state wider than intended.
     * Print all three at the draw, so the magenta is attributed to data, to the
     * immediate fallback, or to blend -- not guessed. */
    if (fp->hash == 0xd962a5a2efcab5cduLL) {
        static std::atomic<uint32_t> ncomp{0};
        const uint32_t occ = ncomp.fetch_add(1, std::memory_order_relaxed);
        if (occ >= 5000 && occ < 5006) {
            const uint32_t a = fp_ea + fp->start_slot * 16;
            uint32_t w0 = 0, w1 = 0, w2 = 0, w3 = 0;
            if (readable(a, 16)) {
                /* Same 16-bit rotation the decompiler's reader applies
                 * (fragment_program): the guest words are half-swapped, and the
                 * raw host words decoded as "register r50, mask 0" in 0.8.30.0. */
                const uint32_t* q = reinterpret_cast<const uint32_t*>(vm::ptr(a));
                w0 = (q[0] << 16) | (q[0] >> 16); w1 = (q[1] << 16) | (q[1] >> 16);
                w2 = (q[2] << 16) | (q[2] >> 16); w3 = (q[3] << 16) | (q[3] >> 16);
            }
            const uint32_t op = ((w0 >> 24) & 0x3F) | (((w2 >> 31) & 1) << 6);
            const uint32_t srcword = w1;
            const uint32_t stype = srcword & 3;
            uint32_t attr = 0; std::string srcdesc;
            if (stype == 1) { attr = (w0 >> 13) & 0xF; srcdesc = "input attr " + std::to_string(attr); }
            else if (stype == 0) srcdesc = "register r" + std::to_string((srcword >> 2) & 0x3F);
            else if (stype == 2) srcdesc = "literal";
            else srcdesc = "zero";
            const uint32_t dst = (w0 >> 1) & 0x3F;
            const uint32_t dmask = (w0 >> 9) & 0xF;
            LOG_INFO("rsx", "composite slot ea 0x%x start %u len %u words %08x %08x %08x %08x opcode 0x%x src %s dst r%u mask 0x%x bits(w1>>18) %u no_dest %u",
                     a, fp->start_slot, 1u, w0, w1, w2, w3, op, srcdesc.c_str(), dst, dmask,
                     (w1 >> 18) & 7, (w0 >> 30) & 1);
            for (uint32_t v = 0; v < 4 && v < vcount; ++v) {
                std::string av;
                for (uint32_t i = 0; i < 16; ++i) {
                    if (!vdata[i]) continue;
                    const uint32_t f = R(VERTEX_ARRAY_FORMAT + i * 4);
                    const uint32_t ty = f & 7, sz = (f >> 4) & 0xF, st = (f >> 8) & 0xFF;
                    const float* d = vdata[i] + (vstrides[i] == 0 ? 0 : v * 4);
                    char m[160];
                    std::snprintf(m, sizeof m, " a%u[ty%u sz%u st%u imm%d %.3f %.3f %.3f %.3f]", i, ty, sz, st,
                                  g_imm_set[i] ? 1 : 0,
                                  (sz || g_imm_set[i]) ? d[0] : 0.0f, (sz || g_imm_set[i]) ? d[1] : 0.0f,
                                  (sz || g_imm_set[i]) ? d[2] : 0.0f, (sz || g_imm_set[i]) ? d[3] : 0.0f);
                    av += m;
                }
                LOG_INFO("rsx", "composite vert %u:%s", v, av.c_str());
            }
            LOG_INFO("rsx", "composite state fs.flags0 0x%x ALPHA_TEST_ENABLE 0x%x SHADER_PACKER 0x%x SURFACE_FORMAT 0x%x omask 0x%x depth_test %u func 0x%x mask %u | COLOR_MASK 0x%x BLEND_ENABLE 0x%x BLEND_ENABLE_MRT 0x%x BLEND_SFACTOR 0x%x BLEND_DFACTOR 0x%x BLEND_EQUATION 0x%x color_write_mask0 0x%x",
                     0u, R(ALPHA_TEST_ENABLE), R(SHADER_PACKER), R(SURFACE_FORMAT) & 0x1F,
                     R(OUTPUT_MASK), R(DEPTH_TEST_ENABLE), R(DEPTH_FUNC), R(DEPTH_MASK),
                     R(COLOR_MASK), R(BLEND_ENABLE), R(BLEND_ENABLE_MRT), R(BLEND_SFACTOR), R(BLEND_DFACTOR), R(BLEND_EQUATION),
                     color_write_mask(0));
        }
    }
    {
        static const bool fill = std::getenv("PS3BASE_VTXFILL") != nullptr;
        static std::atomic<uint32_t> fn{0};
        if (fill) {
            uint32_t tex_off = 0;
            for (uint32_t u = 0; u < 4; u++) {
                if ((R(0x1A0C + u * 0x20) >> 31) & 1u) { tex_off = R(0x1A00 + u * 0x20) & 0x7FFFFFFF; break; }
            }
            if (tex_off == 0x3d3f200 && fn.fetch_add(1) < 3) {
                LOG_INFO("vtxfill", "===== TEXT DRAW vp_inputs 0x%04x", vp->inputs);
                for (uint32_t i = 0; i < 16; i++) {
                    const uint32_t f = R(VERTEX_ARRAY_FORMAT + i * 4);
                    const uint32_t sz = (f >> 4) & 0xF;
                    const bool vp_reads = (vp->inputs >> i) & 1u;
                    if (!vp_reads && !sz) continue;
                    LOG_INFO("vtxfill", "  attr %u vp_reads %d draw_size %u stride %u imm_set %d imm %.4f %.4f %.4f %.4f",
                             i, vp_reads ? 1 : 0, sz, (f >> 8) & 0xFF, g_imm_set[i] ? 1 : 0,
                             g_imm[i][0], g_imm[i][1], g_imm[i][2], g_imm[i][3]);
                }
            }
        }
    }
    /* PS3BASE_VTX_LOG=1: dump the first four decoded vertices for the draw whose
     * texture is the glyph atlas, and for the logo draw. Each attribute is
     * printed through its declared format, so a wrong decode is visible. */
    {
        static const bool on = std::getenv("PS3BASE_VTX_LOG") != nullptr;
        static std::atomic<uint32_t> text_seen{0}, logo_seen{0};
        if (on && vdata[0] && vcount) {
            /* Identify the draw by the bound texture offset. */
            uint32_t tex_off = 0;
            for (uint32_t u = 0; u < 4; u++) {
                if ((R(0x1A0C + u * 0x20) >> 31) & 1u) { tex_off = R(0x1A00 + u * 0x20) & 0x7FFFFFFF; break; }
            }
            const bool is_text = tex_off == 0x3d3f200 || tex_off == 0x3dbfc00;
            const bool is_logo = tex_off >= 0x1e50000 && tex_off <= 0x2300000;
            const bool take_text = is_text && text_seen.fetch_add(1) < 2;
            const bool take_logo = is_logo && logo_seen.fetch_add(1) < 2;
            if (take_text || take_logo) {
                LOG_INFO("vdec", "===== %s tex 0x%x vcount %u prim 0x%x",
                         take_text ? "TEXT" : "LOGO", tex_off, vcount, R(0x1808));
                for (uint32_t i = 0; i < 16; i++) {
                    if (!vdata[i]) continue;
                    const uint32_t f = R(VERTEX_ARRAY_FORMAT + i * 4);
                    const uint32_t ty = f & 7, sz = (f >> 4) & 0xF, st = (f >> 8) & 0xFF;
                    if (!sz) continue;
                    for (uint32_t v = 0; v < 4 && v < vcount; v++) {
                        const float* p = vdata[i] + v * 4;
                        LOG_INFO("vdec", "  %s attr %u type %u size %u stride %u v%u = %.4f %.4f %.4f %.4f",
                                 take_text ? "TEXT" : "LOGO", i, ty, sz, st, v,
                                 p[0], p[1], p[2], p[3]);
                    }
                }
            }
        }
    }
    for (uint32_t i = 0; i < 16; i++)
        if (gpu_check[i] && vdata[i]) edge_compute::add_check(gpu_check[i], vdata[i], vcount, check_ea[i]);
    g_stats.phase[3] += ticks() - ph;
    ph = ticks();
    /* Indices were written straight into the ring by the fused converter. */
    uint32_t* idx_out = reinterpret_cast<uint32_t*>(ib.ptr);
    static const char* geom_dir = std::getenv("GOWA_DUMP_GEOM");
    if (g_trace && geom_dir && vdata[0]) {
        char fn[512];
        std::snprintf(fn, sizeof fn, "%s/geom_%04u.bin", geom_dir, g_frame_draw);
        if (FILE* f = std::fopen(fn, "wb")) {
            uint32_t hdr[8] = {0x4D4F4547u, g_frame_draw, g_prim, vcount, index_count, static_cast<uint32_t>(vstrides[0]), colors.empty() ? 0u : colors[0]->offset, R(COLOR_MASK)};
            std::fwrite(hdr, 4, 8, f);
            std::fwrite(&g_vp_constants[264 * 4], 4, 16, f);
            std::fwrite(vdata[0], 4, size_t(vstrides[0] ? vcount : 1) * 4, f);
            std::fwrite(idx_out, 4, index_count, f);
            std::fclose(f);
        }
    }

    PipelineKey k{};
    k.vp = reinterpret_cast<uint64_t>(vp->module);
    k.fp = reinterpret_cast<uint64_t>(fp->module);
    k.inputs = vp->inputs;
    k.color_count = static_cast<uint32_t>(colors.size());
    for (uint32_t i = 0; i < k.color_count; i++) k.color_formats[i] = colors[i]->format;
    k.depth_format = depth ? depth->format : VK_FORMAT_UNDEFINED;
    k.blend_mask = (R(BLEND_ENABLE) ? 1u : 0u) | (R(BLEND_ENABLE_MRT) & 0xE);
    k.sfactor = R(BLEND_SFACTOR);
    k.dfactor = R(BLEND_DFACTOR);
    k.equation = R(BLEND_EQUATION);
    for (uint32_t i = 0; i < k.color_count; i++) k.write_masks |= color_write_mask(i) << (4 * i);
    k.logic = R(LOGIC_OP_ENABLE) ? (R(LOGIC_OP) | 0x10000) : 0;
    uint32_t pm = R(FRONT_POLYGON_MODE);
    k.polygon_mode = pm == 0x1B00 ? VK_POLYGON_MODE_POINT : pm == 0x1B01 ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
    k.topology_class = topology_class(topo);
    g_stats.phase[4] += ticks() - ph;
    ph = ticks();
    /* No Vulkan device: there is no VkPipeline to create, and the wgpu backend
     * builds its own from the SPIR-V below. Requiring one here skipped every
     * draw (measured: 1201 of them on a Series X). */
    const bool need_pipe = vk().device != VK_NULL_HANDLE;
    VkPipeline pipe = need_pipe ? pipeline(k, vp->module, fp->module, vp->generation, fp->generation)
                                : VK_NULL_HANDLE;
    if (need_pipe && !pipe) return skip(__LINE__);
    { static const bool on = std::getenv("PS3BASE_PHASE_LOG") != nullptr; static std::atomic<uint32_t> n{0};
      if (on && (n.fetch_add(1) % 400) == 0) LOG_INFO("rsx", "phase post-pipeline"); }

    static int draw_log = std::getenv("GOWA_DRAW_LOG") ? std::atoi(std::getenv("GOWA_DRAW_LOG")) : 0;
    static uint64_t draw_every = std::getenv("GOWA_DRAW_LOG_EVERY") ? std::strtoull(std::getenv("GOWA_DRAW_LOG_EVERY"), nullptr, 0) : 1;
    static uint64_t draw_counter = 0;
    if (g_trace || (draw_log > 0 && (draw_counter++ % draw_every) == 0)) {
        if (!g_trace) draw_log--;
        float p0[4] = {};
        if (vstrides[0] == 16 || vstrides[0] == 0) {
            RingAlloc dummy;
            (void)dummy;
        }
        LOG_INFO("rsx", "draw #%u prim %u idx %zu verts %u [%u..%u] targets %zu c0 0x%x fmt %u depth 0x%x %ux%u scissor %u,%u-%u,%u vs %.3f %.3f %.3f off %.3f %.3f %.3f fptex 0x%x inline %d blend 0x%x mask 0x%x omask 0x%x", g_frame_draw, g_prim,
                 size_t(index_count), vcount, vmin, vmax, colors.size(), colors.empty() ? 0 : colors[0]->offset, R(SURFACE_FORMAT) & 0x1F, depth ? depth->offset : 0, w, h, x0, y0, x1, y1, vs.scale[0],
                 vs.scale[1], vs.scale[2], vs.offset[0], vs.offset[1], vs.offset[2], fp->textures, inline_draw, k.blend_mask, k.write_masks, vs.flags[0]);
        (void)p0;
        TextureRegs t0 = texture_regs(0);
        LOG_INFO("rsx", "  stencil func 0x%x ref 0x%x fmask 0x%x wmask 0x%x ops 0x%x/0x%x/0x%x two %u back func 0x%x ref 0x%x | zclear 0x%x alpha %u/0x%x/0x%x", R(STENCIL_FUNC), R(STENCIL_REF), R(STENCIL_FUNC_MASK), R(STENCIL_MASK),
                 R(STENCIL_OP_FAIL), R(STENCIL_OP_FAIL + 4), R(STENCIL_OP_FAIL + 8), R(TWO_SIDED_STENCIL), R(BACK_STENCIL_FUNC), R(BACK_STENCIL_REF), R(ZSTENCIL_CLEAR_VALUE), R(ALPHA_TEST_ENABLE), R(ALPHA_FUNC), R(ALPHA_REF));
        LOG_INFO("rsx", "  vp hash %016llx c264 %g %g %g %g c265 %g %g %g %g c266 %g %g %g %g c267 %g %g %g %g", static_cast<unsigned long long>(vp->hash), g_vp_constants[1056], g_vp_constants[1057], g_vp_constants[1058],
                 g_vp_constants[1059], g_vp_constants[1060], g_vp_constants[1061], g_vp_constants[1062], g_vp_constants[1063], g_vp_constants[1064], g_vp_constants[1065], g_vp_constants[1066],
                 g_vp_constants[1067], g_vp_constants[1068], g_vp_constants[1069], g_vp_constants[1070], g_vp_constants[1071]);
        LOG_INFO("rsx", "  fp hash %016llx depth test %u func 0x%x mask %u cull %u/0x%x front 0x%x stencil %u", static_cast<unsigned long long>(fp->hash), R(DEPTH_TEST_ENABLE), R(DEPTH_FUNC), R(DEPTH_MASK),
                 R(CULL_FACE_ENABLE), R(CULL_FACE), R(FRONT_FACE), R(STENCIL_TEST_ENABLE));
        LOG_INFO("rsx", "  tex0 off 0x%x fmt 0x%x addr 0x%x c0 0x%x c1 0x%x filt 0x%x rect 0x%x c3 0x%x | sf 0x%x df 0x%x eq 0x%x | shctl 0x%x fp 0x%x", t0.offset, t0.format, t0.address, t0.control0,
                 t0.control1, t0.filter, t0.rect, t0.control3, k.sfactor, k.dfactor, k.equation, R(SHADER_CONTROL), R(SHADER_PROGRAM));
        for (uint32_t i = 0; i < 16; i++) {
            if (!(vp->inputs & (1u << i))) continue;
            uint32_t f = R(VERTEX_ARRAY_FORMAT + i * 4);
            const float* d = vdata[i];
            LOG_INFO("rsx", "  input %u fmt 0x%x off 0x%x stride %u idxbuf 0x%x v0 %g %g %g %g", i, f, R(VERTEX_ARRAY_OFFSET + i * 4), unsigned(vstrides[i]), lv2::rsx_address(R(INDEX_ARRAY_ADDRESS), R(INDEX_ARRAY_DMA) & 0xF), d ? d[0] : 0, d ? d[1] : 0, d ? d[2] : 0, d ? d[3] : 0);
        }
        if (vdata[0] && vstrides[0] == 16 && index_count >= 3) {
            const float* m = &g_vp_constants[264 * 4];
            float wx[3], wy[3], ww[3];
            for (int k = 0; k < 3; k++) {
                const float* v = vdata[0] + (idx_out[k] - vmin) * 4;
                float cx = v[0] * m[0] + v[1] * m[4] + v[2] * m[8] + v[3] * m[12];
                float cy = v[0] * m[1] + v[1] * m[5] + v[2] * m[9] + v[3] * m[13];
                float cw = v[0] * m[3] + v[1] * m[7] + v[2] * m[11] + v[3] * m[15];
                ww[k] = cw;
                wx[k] = cx / cw * vs.scale[0] + vs.offset[0];
                wy[k] = cy / cw * vs.scale[1] + vs.offset[1];
            }
            float area = (wx[1] - wx[0]) * (wy[2] - wy[0]) - (wx[2] - wx[0]) * (wy[1] - wy[0]);
            LOG_INFO("rsx", "  tri0 win (%.0f,%.0f) (%.0f,%.0f) (%.0f,%.0f) w %.2f %.2f %.2f area %.0f", wx[0], wy[0], wx[1], wy[1], wx[2], wy[2], ww[0], ww[1], ww[2], area);
        }
        LOG_INFO("rsx", "  vp start %u c0 %g %g %g %g c1 %g %g %g %g c2 %g %g %g %g c3 %g %g %g %g", R(TRANSFORM_PROGRAM_START), g_vp_constants[0], g_vp_constants[1], g_vp_constants[2], g_vp_constants[3], g_vp_constants[4],
                 g_vp_constants[5], g_vp_constants[6], g_vp_constants[7], g_vp_constants[8], g_vp_constants[9], g_vp_constants[10], g_vp_constants[11], g_vp_constants[12], g_vp_constants[13], g_vp_constants[14],
                 g_vp_constants[15]);
        if (inline_draw) {
            std::string words;
            for (size_t i = 0; i < std::min<size_t>(g_inline.size(), 24); i++) {
                char b[16];
                std::snprintf(b, sizeof b, "%08x ", g_inline[i]);
                words += b;
            }
            LOG_INFO("rsx", "  inline stride %u: %s", inline_stride, words.c_str());
        }
        for (size_t i = 0; i < lits_n; i++) LOG_INFO("rsx", "  fc[%zu] = %f %f %f %f", i, lits[i * 4], lits[i * 4 + 1], lits[i * 4 + 2], lits[i * 4 + 3]);
        uint32_t tea = lv2::rsx_address(t0.offset, (t0.format & 3) - 1);
        if (tea && readable(tea, 64)) {
            const uint8_t* tp = vm::ptr(tea + 0x1400 * 360 + 640 * 4);
            LOG_INFO("rsx", "  tex0 ea 0x%08x center %02x%02x%02x%02x %02x%02x%02x%02x", tea, tp[0], tp[1], tp[2], tp[3], tp[4], tp[5], tp[6], tp[7]);
        }
    }
    g_stats.phase[5] += ticks() - ph;
    ph = ticks();
    static const bool zpass_real = std::getenv("GOWA_ZPASS_REAL") != nullptr;
    bool zcount = zpass_real && R(0x17CC) != 0;
    if (zcount && g_qreset_needed) {
        if (!g_qpool) {
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qi.queryType = VK_QUERY_TYPE_OCCLUSION;
            qi.queryCount = QMAX;
            vkCreateQueryPool(vk().device, &qi, nullptr, &g_qpool);
        }
        if (g_qpool) {
            end_pass();
            vkCmdResetQueryPool(frame_cmd(), g_qpool, 0, QMAX);
            g_qused = 0;
            g_qreset_needed = false;
        }
    }
    /* The motion-vector pass is a Vulkan pass with its own pipeline; without a
     * device it has nothing to draw into. Called anyway, it was the null call
     * that killed the process 44 us after the pipeline gate. */
    if (need_pipe && mv::enabled()) mv_draw(colors, w, h, fp->hash, vp->hash, vcount);
    begin_pass(colors, depth, w, h);
    cmd = frame_cmd();
    g_draws_since_submit++;
    DynState& ds = g_dyn;
    if (ds.cmd != cmd || ds.generation != cmd_generation() || g_no_state_cache) {
        ds = DynState{};
        ds.cmd = cmd;
        ds.generation = cmd_generation();
    }
    if (ds.pipeline != pipe) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
        ds.pipeline = pipe;
    }
    if (!ds.set || ds.push_textures != fp->textures || ds.push_images != ni || std::memcmp(ds.images, images, ni * sizeof images[0]) != 0 || std::memcmp(ds.ubo, ubo, sizeof ubo) != 0) {
        vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g_pipeline_layout, 0, nw, writes);
    { static const bool on = std::getenv("PS3BASE_PHASE_LOG") != nullptr; static std::atomic<uint32_t> n{0};
      if (on && (n.fetch_add(1) % 400) == 0) LOG_INFO("rsx", "phase B-after-push-desc"); }
        ds.push_textures = fp->textures;
        ds.push_images = ni;
        std::memcpy(ds.images, images, ni * sizeof images[0]);
        std::memcpy(ds.ubo, ubo, sizeof ubo);
    }
    for (uint32_t i = 0; i < 16; i++) {
        if (!(vp->inputs & (1u << i)) || (ds.vb[i] == vbufs[i] && ds.vo[i] == voffs[i] && ds.vs[i] == vstrides[i])) continue;
        vkCmdBindVertexBuffers2(cmd, i, 1, &vbufs[i], &voffs[i], nullptr, &vstrides[i]);
        ds.vb[i] = vbufs[i];
        ds.vo[i] = voffs[i];
        ds.vs[i] = vstrides[i];
    }
    { static const bool on = std::getenv("PS3BASE_PHASE_LOG") != nullptr; static std::atomic<uint32_t> n{0};
      if (on && (n.fetch_add(1) % 400) == 0) LOG_INFO("rsx", "phase C-before-ib"); }
    if (ds.ib != ib.buffer || ds.ibo != ib.offset) {
        vkCmdBindIndexBuffer(cmd, ib.buffer, ib.offset, VK_INDEX_TYPE_UINT32);
        ds.ib = ib.buffer;
        ds.ibo = ib.offset;
    }
    { static const bool on = std::getenv("PS3BASE_PHASE_LOG") != nullptr; static std::atomic<uint32_t> n{0};
      if (on && (n.fetch_add(1) % 400) == 0) LOG_INFO("rsx", "phase D-after-ib"); }
    float ps = colors.empty() ? (depth ? depth->scale : 1.0f) : colors[0]->scale;
    VkViewport viewport{0, 0, float(w) * ps, float(h) * ps, 0.0f, 1.0f};
    if (!ds.set || std::memcmp(&ds.viewport, &viewport, sizeof viewport) != 0) {
        counted_set("Viewport"), vkCmdSetViewport(cmd, 0, 1, &viewport);
    { static const bool on = std::getenv("PS3BASE_PHASE_LOG") != nullptr; static std::atomic<uint32_t> n{0};
      if (on && (n.fetch_add(1) % 400) == 0) LOG_INFO("rsx", "phase E-after-viewport"); }
        ds.viewport = viewport;
    }
    uint32_t scx0 = x0 ? up(x0, ps) : 0, scy0 = y0 ? up(y0, ps) : 0;
    VkRect2D scissor{{int32_t(scx0), int32_t(scy0)}, {up(x1, ps) - scx0, up(y1, ps) - scy0}};
    if (!ds.set || std::memcmp(&ds.scissor, &scissor, sizeof scissor) != 0) {
        counted_set("Scissor"), vkCmdSetScissor(cmd, 0, 1, &scissor);
    { static const bool on = std::getenv("PS3BASE_PHASE_LOG") != nullptr; static std::atomic<uint32_t> n{0};
      if (on && (n.fetch_add(1) % 400) == 0) LOG_INFO("rsx", "phase F-after-scissor"); }
        ds.scissor = scissor;
    }
    uint32_t lw = R(LINE_WIDTH);
    float line = vk().features.wideLines ? std::max(1.0f, (lw >> 3) + (lw & 7) / 8.0f) : 1.0f;
    if (!ds.set || ds.line != line) {
        counted_set("LineWidth"), vkCmdSetLineWidth(cmd, line);
        ds.line = line;
    }
    uint32_t bias_on = R(POLY_OFFSET_FILL) ? 1 : 0;
    if (!ds.set || ds.bias_on != bias_on) {
        counted_set("DepthBiasEnable"), vkCmdSetDepthBiasEnable(cmd, bias_on ? VK_TRUE : VK_FALSE);
        ds.bias_on = bias_on;
    }
    uint32_t bias[2] = {R(POLY_OFFSET_BIAS), R(POLY_OFFSET_SCALE)};
    if (!ds.set || ds.bias[0] != bias[0] || ds.bias[1] != bias[1]) {
        counted_set("DepthBias"), vkCmdSetDepthBias(cmd, RF(POLY_OFFSET_BIAS), 0.0f, RF(POLY_OFFSET_SCALE));
        ds.bias[0] = bias[0];
        ds.bias[1] = bias[1];
    }
    uint32_t bc = R(BLEND_COLOR);
    if (!ds.set || ds.blend != bc) {
        float blend[4] = {((bc >> 16) & 0xFF) / 255.0f, ((bc >> 8) & 0xFF) / 255.0f, (bc & 0xFF) / 255.0f, ((bc >> 24) & 0xFF) / 255.0f};
        counted_set("BlendConstants"), vkCmdSetBlendConstants(cmd, blend);
        ds.blend = bc;
    }
    bool two_sided = R(TWO_SIDED_STENCIL) != 0;
    uint32_t fb[2][4] = {{STENCIL_MASK, STENCIL_FUNC, STENCIL_REF, STENCIL_FUNC_MASK}, {BACK_STENCIL_MASK, BACK_STENCIL_FUNC, BACK_STENCIL_REF, BACK_STENCIL_FUNC_MASK}};
    uint32_t ops[2] = {STENCIL_OP_FAIL, BACK_STENCIL_OP_FAIL};
    for (uint32_t face = 0; face < 2; face++) {
        uint32_t s = two_sided ? face : 0;
        uint32_t st[7] = {R(fb[s][0]) & 0xFF, R(fb[s][2]) & 0xFF, R(fb[s][3]) & 0xFF, R(ops[s]), R(ops[s] + 8), R(ops[s] + 4), R(fb[s][1])};
        if (ds.set && std::memcmp(ds.stencil[face], st, sizeof st) == 0) continue;
        VkStencilFaceFlags ff = face ? VK_STENCIL_FACE_BACK_BIT : VK_STENCIL_FACE_FRONT_BIT;
        counted_set("StencilWriteMask"), vkCmdSetStencilWriteMask(cmd, ff, st[0]);
        counted_set("StencilReference"), vkCmdSetStencilReference(cmd, ff, st[1]);
        counted_set("StencilCompareMask"), vkCmdSetStencilCompareMask(cmd, ff, st[2]);
        counted_set("StencilOp"), vkCmdSetStencilOp(cmd, ff, stencil_op(st[3]), stencil_op(st[4]), stencil_op(st[5]), compare_op(st[6]));
        std::memcpy(ds.stencil[face], st, sizeof st);
    }
    bool has_stencil = depth && depth->format == VK_FORMAT_D24_UNORM_S8_UINT;
    bool dtest = depth && R(DEPTH_TEST_ENABLE);
    VkCompareOp depth_op = compare_op(R(DEPTH_FUNC));
    if (depth_op == VK_COMPARE_OP_EQUAL && !R(DEPTH_MASK)) depth_op = (g_experiment & 64) ? VK_COMPARE_OP_ALWAYS : VK_COMPARE_OP_LESS_OR_EQUAL;
    VkCullModeFlags cull = VK_CULL_MODE_NONE;
    if (R(CULL_FACE_ENABLE)) {
        uint32_t cf = R(CULL_FACE);
        cull = cf == 0x404 ? VK_CULL_MODE_FRONT_BIT : cf == 0x408 ? VK_CULL_MODE_FRONT_AND_BACK : VK_CULL_MODE_BACK_BIT;
    }
    if (g_experiment & 16) cull = VK_CULL_MODE_NONE;
    bool cw = R(FRONT_FACE) == 0x900;
    if (g_experiment & 32) cw = !cw;
    float bounds[2] = {std::clamp(RF(DEPTH_BOUNDS_MIN), 0.0f, 1.0f), std::clamp(RF(DEPTH_BOUNDS_MAX), 0.0f, 1.0f)};
    uint32_t fixed[11] = {has_stencil && R(STENCIL_TEST_ENABLE) ? 1u : 0u, dtest ? 1u : 0u, dtest && R(DEPTH_MASK) ? 1u : 0u, uint32_t(depth_op), depth && R(DEPTH_BOUNDS_ENABLE) ? 1u : 0u, 0, 0,
                          uint32_t(cull), cw ? 1u : 0u, uint32_t(topo), restart ? 1u : 0u};
    std::memcpy(&fixed[5], bounds, sizeof bounds);
    if (!ds.set || fixed[0] != ds.fixed[0]) counted_set("StencilTestEnable"), vkCmdSetStencilTestEnable(cmd, fixed[0] ? VK_TRUE : VK_FALSE);
    if (!ds.set || fixed[1] != ds.fixed[1]) counted_set("DepthTestEnable"), vkCmdSetDepthTestEnable(cmd, fixed[1] ? VK_TRUE : VK_FALSE);
    if (!ds.set || fixed[2] != ds.fixed[2]) counted_set("DepthWriteEnable"), vkCmdSetDepthWriteEnable(cmd, fixed[2] ? VK_TRUE : VK_FALSE);
    if (!ds.set || fixed[3] != ds.fixed[3]) counted_set("DepthCompareOp"), vkCmdSetDepthCompareOp(cmd, depth_op);
    if (vk().features.depthBounds) {
        if (!ds.set || fixed[4] != ds.fixed[4]) counted_set("DepthBoundsTestEnable"), vkCmdSetDepthBoundsTestEnable(cmd, fixed[4] ? VK_TRUE : VK_FALSE);
        if (!ds.set || fixed[5] != ds.fixed[5] || fixed[6] != ds.fixed[6]) counted_set("DepthBounds"), vkCmdSetDepthBounds(cmd, bounds[0], bounds[1]);
    }
    if (!ds.set || fixed[7] != ds.fixed[7]) counted_set("CullMode"), vkCmdSetCullMode(cmd, cull);
    if (!ds.set || fixed[8] != ds.fixed[8]) counted_set("FrontFace"), vkCmdSetFrontFace(cmd, cw ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE);
    if (!ds.set || fixed[9] != ds.fixed[9]) counted_set("PrimitiveTopology"), vkCmdSetPrimitiveTopology(cmd, topo);
    if (!ds.set || fixed[10] != ds.fixed[10]) counted_set("PrimitiveRestartEnable"), vkCmdSetPrimitiveRestartEnable(cmd, restart ? VK_TRUE : VK_FALSE);
    std::memcpy(ds.fixed, fixed, sizeof fixed);
    ds.set = true;
    bool query = zcount && g_qpool && !g_qreset_needed && g_qused < QMAX;
    uint32_t qidx = 0;
    if (query) {
        qidx = g_qused++;
        vkCmdBeginQuery(cmd, g_qpool, qidx, vk().features.occlusionQueryPrecise ? VK_QUERY_CONTROL_PRECISE_BIT : 0);
    }
    uint32_t draw_index = g_frame_draw++;
    static const bool skip_color_only = std::getenv("GOWA_SKIP_COLOR_ONLY") != nullptr;
    bool skip_draw = g_skip_init && draw_index >= g_skip_lo && draw_index <= g_skip_hi && (!skip_color_only || k.write_masks != 0);
    if (!(g_experiment & 1) && !skip_draw) vkCmdDrawIndexed(cmd, index_count, 1, 0, -static_cast<int32_t>(vmin), 0);
    /* The WebGPU mirror runs alongside, never instead: it replays the SAME
     * decoded draw to a second device so the two images of one frame can be
     * compared. Inert unless PS3BASE_WGPU is set.
     *
     * The buffers and samplers are the ones the Vulkan path just built:
     * vdata[] holds the decoded float4 vertices, idx_out the expanded index
     * list already biased to vmin, and the uniform blocks are the structs
     * uploaded above. Re-decoding any of it here would make a pixel
     * difference unattributable, so nothing is re-derived. */
    { static const bool on = std::getenv("PS3BASE_PHASE_LOG") != nullptr; static std::atomic<uint32_t> n{0};
      if (on && (n.fetch_add(1) % 400) == 0) LOG_INFO("rsx", "phase pre-mirror"); }
    /* Differential probe, Vulkan side: the same numbers the mirror probe logs, read
     * from the variables the Vulkan path draws with. Both builds reach this line, so
     * the two runs can be compared without guessing which side is wrong. */
    static const bool mirror_probe = std::getenv("PS3BASE_MIRROR_PROBE") != nullptr;  /* 0.8.199.0: hoiste, pas par draw */
    if (mirror_probe) {
        static std::atomic<uint32_t> mpv{0};
        const uint32_t k = mpv.fetch_add(1, std::memory_order_relaxed);
        if (k < 6 || (k % 500) == 0) {
            const float* v0 = vdata[0];
            LOG_INFO("mirrorprobe", "vk #%u nv %u idx %u vtx %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | u0 %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f",
                     k, vcount, index_count,
                     v0 ? v0[0] : 0.0f, v0 ? v0[1] : 0.0f, v0 ? v0[2] : 0.0f, v0 ? v0[3] : 0.0f,
                     v0 ? v0[4] : 0.0f, v0 ? v0[5] : 0.0f, v0 ? v0[6] : 0.0f, v0 ? v0[7] : 0.0f,
                     g_vp_constants[0], g_vp_constants[1], g_vp_constants[2], g_vp_constants[3],
                     g_vp_constants[4], g_vp_constants[5], g_vp_constants[6], g_vp_constants[7]);
        }
    }
    if (wgpu::enabled()) {
        {
            static const bool log_m = std::getenv("PS3BASE_DRAW_LOG") != nullptr;
            static std::atomic<uint32_t> m{0};
            if (log_m) {
                const uint32_t n = m.fetch_add(1, std::memory_order_relaxed);
                if ((n % 200) == 0) LOG_INFO("rsx", "mirror block entered #%u", n);
            }
        }
        wgpu::DrawInputs win;
        /* The declared mask and the data are separate: a declared slot can have no
         * host data (the edge-compute path keeps its stream on the GPU), and the
         * mirror still has to bind something for it. */
        win.vertex_inputs = vp->inputs | 1u;
        for (uint32_t bi = 0; bi < 16; bi++) if ((vp->inputs & (1u << bi)) && vdata[bi]) win.vertex[bi] = vdata[bi];
        win.vertex_count = vcount;
        /* The mirror only knows POINT/LINE/TRIANGLE-LIST (WebGPU has no strip and
         * no fan), and it was handed the guest's RAW index buffer with the triangle
         * class: a 4-vertex strip then drew ONE triangle, which is exactly what the
         * console showed -- a diagonal across the legal screen with two different
         * halves of the map, and text pushed off to one side. The Vulkan path never
         * had this bug: it converts quads itself and hands strips/fans to the
         * driver as real topologies. Convert here, per family, with the winding the
         * OS expects. */
        {
            static thread_local std::vector<uint32_t> conv;
            const uint32_t* src = reinterpret_cast<const uint32_t*>(ib.ptr);
            const bool is_strip = (g_prim == 6 || g_prim == 9);
            const bool is_fan = (g_prim == 7 || g_prim == 10);
            const bool is_quad = (g_prim == 8);
            if ((is_strip || is_fan || is_quad) && src && index_count >= 3) {
                conv.clear();
                conv.reserve(size_t(index_count) + size_t(index_count) / 2 + 6);
                if (is_strip) {
                    for (uint32_t i = 0; i + 2 < index_count; ++i) {
                        if ((i & 1) == 0) { conv.push_back(src[i]); conv.push_back(src[i + 1]); conv.push_back(src[i + 2]); }
                        else { conv.push_back(src[i + 1]); conv.push_back(src[i]); conv.push_back(src[i + 2]); }
                    }
                } else if (is_fan) {
                    for (uint32_t i = 1; i + 1 < index_count; ++i) {
                        conv.push_back(src[0]); conv.push_back(src[i]); conv.push_back(src[i + 1]);
                    }
                } else {
                    for (uint32_t i = 0; i + 3 < index_count; i += 4) {
                        conv.push_back(src[i]);     conv.push_back(src[i + 1]); conv.push_back(src[i + 2]);
                        conv.push_back(src[i + 2]); conv.push_back(src[i + 3]); conv.push_back(src[i]);
                    }
                }
                if (!conv.empty()) {
                    win.indices = conv.data();
                    win.index_count = uint32_t(conv.size());
                } else {
                    win.indices = src;
                    win.index_count = index_count;
                }
            } else {
                win.indices = src;
                win.index_count = index_count;
            }
        }
        win.base_vertex = -static_cast<int32_t>(vmin);
        const uint64_t pub_t0 = probe ? ticks() : 0;
        win.uniform[0] = g_vp_constants;
        win.uniform_size[0] = sizeof g_vp_constants;
        win.uniform[1] = &vs;
        win.uniform_size[1] = sizeof vs;
        win.uniform[2] = lits;
        win.uniform_size[2] = uint32_t(lits_n * 16);
        win.uniform[3] = &fs;
        win.uniform_size[3] = sizeof fs;
        if (probe) {
            uint32_t pns = ubuild_ns(pub_t0, ticks());
            pb.sum[7] += pns;
            if (pb.n) pb.s[pb.n - 1].ns[7] = pns;
        }
        /* 0.8.208.0: remplissage texture_scale retire -- le champ
         * DrawInputs n a aucun consommateur dans le backend wgpu
         * (grep = 0 occurrence dans wgpu_backend.cpp); les echelles
         * texture reelles voyagent dans fs.texscale du bloc
         * FragmentState (binding 3). Copier 16 floats par draw vers
         * un champ jamais lu etait du travail mort. */
        /* 0.8.207.0: releve des TextureRegs des unites touchees, reutilise
         * plus bas pour texture_offset/main (un texture_regs par unite). */
        uint32_t mir_tex_offset[16] = {};
        bool mir_tex_main[16] = {};
        /* The decoded images, taken from the Texture objects the Vulkan path
         * just bound, so both APIs sample the same bytes. */
        for (uint32_t tu = 0; tu < 16; tu++) {
            if (!(fp->textures & (1u << tu))) continue;
            Texture* ht = texture_units[tu];
            if (!ht || ht->host_pixels.empty()) {
                static uint64_t sn = 0;
                if (sn++ < 6) LOG_INFO("wgpu", "mirror tex unit %u SKIPPED (texture %s, host pixels %zu)", tu,
                                       ht ? "present" : "null", ht ? ht->host_pixels.size() : size_t(0));
                continue;
            }
            win.texture[tu].pixels = ht->host_pixels.data();
            {
                static uint64_t tn = 0;
                if (tn++ < 4) LOG_INFO("wgpu", "mirror tex unit %u: %zu bytes %ux%u", tu,
                                       ht->host_pixels.size(), ht->host_width, ht->host_height);
            }
            win.texture[tu].width = ht->host_width;
            win.texture[tu].height = ht->host_height;
            /* The bytes are the DECODER output, whose width is the format's,
             * not always four: reading width*height*4 from a 1-byte R8 atlas is
             * a read past the end and it segfaulted the process. */
            win.texture[tu].bytes_per_texel = ht->host_bytes_per_texel;
            win.texture[tu].vk_format = ht->host_vk_format;
            /* The length the decode really produced. It is the only bound the
             * backend can trust: the declared size (width*height*bytes_per_texel)
             * is wrong by 16x for a block format. */
            win.texture[tu].bytes = ht->host_pixels.size();
            win.texture[tu].content_hash = ht->hash;  /* 0.8.193.0: hash source deja calcule par le renderer */
            /* The view mapping this draw applies. Vulkan applies it in the
             * image view; wgpu-native has no such feature, so the mirror folds
             * it into the converted texels. Ignoring it cost 17.4% of pixels
             * and turned the logo red into a saturated (255,89,96). */
            const VkComponentMapping& m = texture_mappings[tu];
            win.texture[tu].mapping[0] = int(m.r);
            win.texture[tu].mapping[1] = int(m.g);
            win.texture[tu].mapping[2] = int(m.b);
            win.texture[tu].mapping[3] = int(m.a);
            /* The unit's sampler REGISTERS, the same four the Vulkan path feeds
             * to sampler_slow(). They travel as registers rather than as a
             * VkSampler or as converted WebGPU enums: the RSX -> WebGPU table is
             * the backend's job, and passing a converted value would be reading
             * a Vulkan enum again -- the trap that produced the wrong blend
             * factors. The mip count clamps the LOD range exactly as the Vulkan
             * sampler does. */
            {
                const TextureRegs tr = texture_regs(tu);
                mir_tex_offset[tu] = tr.offset;
                mir_tex_main[tu] = ((tr.format & 3) - 1) == 1;
                win.texture[tu].sampler.address = tr.address;
                win.texture[tu].sampler.control0 = tr.control0;
                win.texture[tu].sampler.filter = tr.filter;
                win.texture[tu].sampler.levels = ht->layout.levels;
                /* The same shadow rule fp_key() uses: a depth format with a
                 * non-trivial compare class. It is not on FpEntry, so it is
                 * evaluated here from the registers the sampler is built from. */
                {
                    const uint32_t tcode = ((tr.format >> 8) & 0xFF) & ~0x60u;
                    const uint32_t tzf = (tr.address >> 28) & 7;
                    win.texture[tu].sampler.shadow = tcode >= 0x90 && tcode <= 0x93 && tzf != 0 && tzf != 7;
                }
            }
            /* The decoded MIP CHAIN, level by level with the byte offset and the
             * dimensions the decoder wrote. Level 0 is region 0 (layer 0); the
             * Vulkan path copies each region separately, so the offsets are the
             * decoder's own and not something re-derived here. Without this the
             * mirror could only offer level 0 while the RSX sampler asked for
             * up to level 10. */
            {
                win.texture[tu].mip_count = 0;
                for (const TextureRegion& rg : ht->layout.regions) {
                    if (rg.layer != 0) continue;   /* the mirror binds 2D/1D only */
                    if (win.texture[tu].mip_count >= 16) break;
                    auto& mr = win.texture[tu].mips[win.texture[tu].mip_count++];
                    mr.level = rg.level;
                    mr.offset = rg.offset;
                    mr.width = rg.width;
                    mr.height = rg.height;
                }
                static uint64_t mn = 0;
                if (mn++ < 8) {
                    std::string chain;
                    for (uint32_t k = 0; k < win.texture[tu].mip_count; k++) {
                        char b[48];
                        std::snprintf(b, sizeof b, " %ux%u@%llu", win.texture[tu].mips[k].width, win.texture[tu].mips[k].height,
                                      (unsigned long long)win.texture[tu].mips[k].offset);
                        chain += b;
                    }
                    LOG_INFO("wgpu", "mirror tex unit %u mip chain (%u levels, %zu decoded bytes):%s", tu, win.texture[tu].mip_count, ht->host_pixels.size(), chain.c_str());
                }
            }
            win.texture_mask |= (1u << tu);
        }
        win.fp_texture_mask = fp->textures;
        win.color_format = uint32_t(wgpu::format_for(colors.empty() ? VK_FORMAT_UNDEFINED : colors[0]->format));
        win.depth_format = depth ? uint32_t(wgpu::format_for(depth->format)) : 0;
        win.topology = k.topology_class;
        win.depth_test = dtest;
        win.depth_write = dtest && R(DEPTH_MASK);
        win.zeta_offset = depth ? depth->offset : 0xFFFFFFFFu;   /* 0.8.282.0 */
        win.zeta_main = depth && depth->main;
        win.depth_compare = uint32_t(wgpu::compare_for(depth_op));
        /* 0.8.254.0: meme polygon offset que le vkCmdSetDepthBias Vulkan
         * (POLY_OFFSET_BIAS/SCALE sous POLY_OFFSET_FILL). Arrondi: WebGPU
         * prend un entier en unites du format de profondeur. */
        if (R(POLY_OFFSET_FILL)) {
            /* Garde: un registre garbage (NaN/inf/hors int32) ferait un UB ou
             * une erreur de validation WebGPU (NonFiniteFloatValueError). */
            const float b = RF(POLY_OFFSET_BIAS);
            win.depth_bias = std::isfinite(b)
                ? int32_t(std::lround(double(std::clamp(b, -16777216.0f, 16777216.0f)))) : 0;
            const float sc = RF(POLY_OFFSET_SCALE);
            win.depth_bias_slope = std::isfinite(sc) ? sc : 0.0f;
        }
        win.blend_enable = k.blend_mask & 1;
        /* Convert through the renderer own table first: k.* holds RSX codes, and
         * WebGPU factors/ops are numbered like the Vulkan ones, not like RSX. */
        win.sfactor = uint32_t(wgpu::blend_for(int(blend_factor(k.sfactor & 0xFFFF))));
        win.dfactor = uint32_t(wgpu::blend_for(int(blend_factor(k.dfactor & 0xFFFF))));
        win.sfactor_alpha = uint32_t(wgpu::blend_for(int(blend_factor(k.sfactor >> 16))));
        win.dfactor_alpha = uint32_t(wgpu::blend_for(int(blend_factor(k.dfactor >> 16))));
        win.equation = uint32_t(wgpu::equation_for(int(blend_op(k.equation & 0xFFFF))));
        win.equation_alpha = uint32_t(wgpu::equation_for(int(blend_op(k.equation >> 16))));

        /* 0.8.255.0 SONDE OMBRE (diagnostic poteau): le budget BLEND+NOWRITE
         * du backend est grille par la copie fullscreen. Ici on cible les
         * draws blend actif + depth write coupe + geometrie (idx > 6) et on
         * donne le polygon offset brut. Place APRES le remplissage des champs
         * (blend/eq/vp/fp) pour que la condition et les hash soient reels. */
        {
            /* Exclut la passe copie (cmp Always=8) et son vertex shader
             * 1123da4b qui a sature la sonde 255/256 ; une seule ligne par
             * couple (vp,fp) pour couvrir les programmes d'ombre du jeu. */
            static std::set<std::pair<uint64_t, uint64_t>> po_seen;
            if (win.blend_enable && !win.depth_write && win.index_count > 6 &&
                win.depth_compare != 8u && vp->hash != 0x1123da4b4ae7dbe3ull &&
                po_seen.size() < 64 &&
                po_seen.insert(std::make_pair(uint64_t(vp->hash), uint64_t(fp->hash))).second) {
                /* 0.8.280.0: etat qui decide si l'ombre peut recouvrir un
                 * objet debout -- depth replace du FP (control 0xE), alpha
                 * test (discard), stencil RSX (non traduit cote WebGPU),
                 * polygon offset. Journal seul. */
                const uint32_t fpc = fp_key(fp->textures).control;
                const uint32_t aref = R(ALPHA_REF);
                float arf = 0.0f;
                if (((R(SURFACE_FORMAT) >> 8) & 0xF) == 0xB) arf = half_to_float(uint16_t(aref));
                else std::memcpy(&arf, &aref, 4);
                LOG_INFO("rsx", "polyoffset vp %016llx fp %016llx idx %u fill %u bias %.6f scale %.6f depth test %u cmp %u mask %u | fpc 0x%x drepl %u | alpha %u func %u ref %.3f | stencil %u func 0x%x ref %u mask 0x%x wmask 0x%x | texmask 0x%x",
                         (unsigned long long)vp->hash, (unsigned long long)fp->hash, unsigned(win.index_count),
                         unsigned(R(POLY_OFFSET_FILL)), double(RF(POLY_OFFSET_BIAS)), double(RF(POLY_OFFSET_SCALE)),
                         unsigned(win.depth_test), unsigned(win.depth_compare), unsigned(R(DEPTH_MASK)),
                         unsigned(fpc), unsigned((fpc >> 1) & 7u),
                         unsigned(R(ALPHA_TEST_ENABLE)), unsigned(R(ALPHA_FUNC) & 7u), double(arf),
                         unsigned(R(STENCIL_TEST_ENABLE)), unsigned(R(STENCIL_FUNC) & 7u), unsigned(R(STENCIL_REF)), unsigned(R(STENCIL_MASK)), unsigned(R(STENCIL_MASK) >> 24),
                         unsigned(win.texture_mask));
                /* 0.8.282.0: zeta reellement utilise (0xFFFFFFFF = aucune). */
                {
                    static std::set<std::pair<uint64_t, uint64_t>> z_seen;
                    if (z_seen.size() < 32 && z_seen.insert(std::make_pair(uint64_t(vp->hash), uint64_t(fp->hash))).second) { }
                    LOG_INFO("rsx", "zeta draw %u frame %u vp %016llx fp %016llx idx %u zeta 0x%x zm 0x%x pitch 0x%x deepth 0x%x",
                             unsigned(draw_index), unsigned(g_frame_no_rsx),
                             (unsigned long long)vp->hash, (unsigned long long)fp->hash, unsigned(win.index_count),
                             unsigned(win.zeta_offset), unsigned(win.zeta_main ? 1 : 0), unsigned(depth ? depth->pitch : 0),
                             unsigned(R(CONTEXT_DMA_ZETA)));
                }
            }
        }
        /* The blend constant, in the same order the Vulkan path passes it to
         * vkCmdSetBlendConstants. Without it the mirror had no constant to
         * blend against. */
        {
            const uint32_t bc = R(BLEND_COLOR);
            win.blend_constant[0] = ((bc >> 16) & 0xFF) / 255.0f;
            win.blend_constant[1] = ((bc >> 8) & 0xFF) / 255.0f;
            win.blend_constant[2] = (bc & 0xFF) / 255.0f;
            win.blend_constant[3] = ((bc >> 24) & 0xFF) / 255.0f;
        }
        win.write_mask = k.write_masks & 0xF;
        win.cull = uint32_t(wgpu::cull_for(cull));
        win.front_face_cw = cw;
        /* The target is the whole surface; viewport and scissor are state
         * WITHIN it, exactly as in the Vulkan pass above, where the viewport
         * is (0, 0, w*ps, h*ps) and the scissor is the sub-rectangle. */
        win.target_width = up(w, ps);
        win.target_height = up(h, ps);
        win.target_offset = colors.empty() ? 0 : colors[0]->offset;
        win.target_main = !colors.empty() && colors[0]->main;
        /* 0.8.285.0 SONDE ZETA OPAQUE: les draws opaques de la scene (CJ)
         * partagent-ils le zeta des ombres (0x114c000 sur 0xdc8000) ? Une
         * ligne par couple (vp,fp), re-log si le zeta change. */
        {
            static std::map<std::pair<uint64_t, uint64_t>, uint32_t> zo_seen;
            if (win.depth_write && !win.blend_enable && win.index_count > 40 &&
                win.target_width == 1280 && win.target_height == 720 &&
                win.target_offset == 0xdc8000u && win.zeta_offset != 0xFFFFFFFFu) {
                const std::pair<uint64_t, uint64_t> key{uint64_t(vp->hash), uint64_t(fp->hash)};
                const auto it = zo_seen.find(key);
                if ((it == zo_seen.end() && zo_seen.size() < 64) ||
                    (it != zo_seen.end() && it->second != win.zeta_offset)) {
                    zo_seen[key] = win.zeta_offset;
                    LOG_INFO("rsx", "zetaopaque draw %u frame %u vp %016llx fp %016llx idx %u zeta 0x%x zm 0x%x tgt 0x%x",
                             unsigned(draw_index), unsigned(g_frame_no_rsx),
                             (unsigned long long)vp->hash, (unsigned long long)fp->hash,
                             unsigned(win.index_count), unsigned(win.zeta_offset),
                             unsigned(win.zeta_main ? 1 : 0), unsigned(win.target_offset));
                }
            }
        }
        /* 0.8.207.0: les TextureRegs des unites deja lues plus haut (meme
         * draw, meme etat de registres) sont reutilises ici au lieu d un
         * second texture_regs() par unite: un seul relevé de registres par
         * unite et par draw. (Les unites declarees sans donnees hote sont
         * absentes du releve mais restent dans texture_mask via
         * fp_texture_mask; le backend lie alors le dummy comme avant.) */
        for (uint32_t tu = 0; tu < 16; tu++) {
            if (fp->textures & (1u << tu)) {
                /* 0.8.246.0 CORRECTION DU MAGENTA: le releve se fait ICI,
                 * comme dans le binaire 206 sain. La 0.8.207 l avait deplace
                 * plus haut (tableau mir_tex_*) en croyant economiser un
                 * releve de registres; mesure du 11/12: la 232 (releve
                 * deplace) est magenta des l entree en jeu, la 245 (releve
                 * remis ici, tout le reste identique) affiche la rue avec
                 * HUD. Les deux tableaux mir_tex_* restent remplis plus haut
                 * mais ne sont plus la source de texture_offset/main. */
                const TextureRegs tr = texture_regs(tu);
                win.texture_offset[tu] = tr.offset;
                win.texture_main[tu] = ((tr.format & 3) - 1) == 1;
            }
        }
        /* The vertex shader's NDC Y is flipped for WebGPU in the decompiler, so
         * the viewport stays positive-Y-down exactly as the Vulkan one. */
        win.viewport[0] = 0.0f; win.viewport[1] = 0.0f;
        win.viewport[2] = float(win.target_width);
        win.viewport[3] = float(win.target_height);
        win.scissor[0] = scissor.offset.x; win.scissor[1] = scissor.offset.y;
        win.scissor[2] = int32_t(scissor.extent.width); win.scissor[3] = int32_t(scissor.extent.height);
        win.vp_hash = vp->hash;
        /* NDC QUAD RENDERER PROBE (log only). This fullscreen quad has no
         * slot-3 array: the mirror binds a zero stand-in for a declared slot
         * with no data. Print, for fp 9db5d20f…, the declared inputs, which
         * slots carry host data, and the immediate attribute values. */
        if (fp->hash == 0x9db5d20f92f6796cull) {
            static std::atomic<uint64_t> nndr{0};
            const uint64_t occ = nndr.fetch_add(1, std::memory_order_relaxed);
            if (occ >= 5 && occ < 10) {
                std::string dm;
                for (uint32_t bi = 0; bi < 16; bi++) if ((vp->inputs & (1u << bi)) || bi == 0) {
                    char b[64];
                    std::snprintf(b, sizeof b, " s%u:%s(imm%d %.3f %.3f %.3f %.3f)", bi,
                                    vdata[bi] ? "data" : "none", g_imm_set[bi] ? 1 : 0,
                                    vdata[bi] ? vdata[bi][0] : 0.0f, vdata[bi] ? vdata[bi][1] : 0.0f,
                                    vdata[bi] ? vdata[bi][2] : 0.0f, vdata[bi] ? vdata[bi][3] : 0.0f);
                    dm += b;
                }
                LOG_INFO("rsx", "ndc454 occ %llu |%s",
                         (unsigned long long)occ, dm.c_str());
            }
        }
        if (fp->hash == 0x9db5d20f92f6796cull) {
            static std::atomic<uint64_t> n454{0};
            const uint64_t occ2 = n454.fetch_add(1, std::memory_order_relaxed);
            if (occ2 >= 5 && occ2 < 10) {
                const TextureRegs tr0 = texture_regs(0);
                LOG_INFO("rsx", "ndc texregs occ %llu u0 ctrl0 0x%x fmt 0x%x off 0x%x rect 0x%x ctrl1 0x%x addr 0x%x fptex 0x%x bound %s",
                         (unsigned long long)occ2, tr0.control0, tr0.format, tr0.offset, tr0.rect, tr0.control1, tr0.address, fp->textures,
                         g_last_bound_texture ? "texture" : "null");
            }
        }
        if (fp->hash == 0x9db5d20f92f6796cull) {
            static std::atomic<uint64_t> nmt{0};
            const uint64_t occ3 = nmt.fetch_add(1, std::memory_order_relaxed);
            if (occ3 >= 5 && occ3 < 10) {
                const TextureRegs tr0 = texture_regs(0);
                TextureLayout lay{};
                const bool okd = describe_texture(tr0, lay);
                LOG_INFO("rsx", "ndc dims occ %llu dims 0x%x dim_u0 %u fptex 0x%x surf0 %d surfsz %zu",
                         (unsigned long long)occ3, fp->dims, (fp->dims >> 0) & 3, fp->textures,
                         surfaces_at(tr0.offset).empty() ? 0 : 1, surfaces_at(tr0.offset).size());
                LOG_INFO("rsx", "ndc describe occ %llu ok %d ea 0x%x readable %d srcsize 0x%x decsize 0x%x fmt %d %ux%u levels %u regions %zu viewtype %d",
                         (unsigned long long)occ3, okd ? 1 : 0,
                         lv2::rsx_address(tr0.offset, (tr0.format & 3) - 1),
                         readable(lv2::rsx_address(tr0.offset, (tr0.format & 3) - 1), lay.source_size) ? 1 : 0,
                         lay.source_size, lay.decoded_size, int(lay.format), lay.width, lay.height, lay.levels, lay.regions.size(), int(lay.view_type));
            }
        }
        win.fp_hash = fp->hash;
        /* The SPIR-V compiled for wgpu-native, not the Vulkan one: SPIR-V 1.5 with
         * split samplers. If either is missing the mirror skips this draw rather
         * than substituting the 1.6 module, which naga would reject anyway -- a
         * silent substitution would turn "the shader did not translate" into
         * "the image differs", which is the one confusion this must not make. */
        win.vs_spirv = vp->spirv_wgpu.empty() ? nullptr : vp->spirv_wgpu.data();
        win.vs_words = vp->spirv_wgpu.size();
        win.fs_spirv = fp->spirv_wgpu.empty() ? nullptr : fp->spirv_wgpu.data();
        win.fs_words = fp->spirv_wgpu.size();
        if (!win.vs_spirv || !win.fs_spirv) {
            static std::atomic<uint32_t> no_shader{0};
            if (no_shader.fetch_add(1) < 10)
                LOG_WARN("wgpu", "no wgpu module for vp %016llx fp %016llx; draw not mirrored",
                         (unsigned long long)vp->hash, (unsigned long long)fp->hash);
            return skip(__LINE__);
        }
        {
            static std::atomic<uint32_t> md{0};
            static const bool log_m = std::getenv("PS3BASE_DRAW_LOG") != nullptr;
            if (log_m) {
                const uint32_t n = md.fetch_add(1, std::memory_order_relaxed);
                if ((n % 200) == 0) LOG_INFO("rsx", "mirror draw #%u", n);
                /* capture from the draw path: the guest flips only ONCE in a run
                 * ("rsx: flip 1"), so the host hand-over must not depend on flips. */
                if ((n % 60) == 0) gpu::wgpu::capture_frame_for_host();
            }
        }
        /* Differential probe of the mirror's inputs. The Linux+Vulkan build renders
         * these same decoded draws into a 98.8% non-black surface; the wgpu mirror
         * records them into a black target with a correct viewport, no validation
         * error and no depth rejection. What is left is the DATA: the vertices and
         * the transform constants. Logging them here (a place BOTH builds reach)
        static const bool mirror_probe = std::getenv("PS3BASE_MIRROR_PROBE") != nullptr;  /* 0.8.199.0: hoiste */
        if (mirror_probe) {
            static std::atomic<uint32_t> mp{0};
            const uint32_t k = mp.fetch_add(1, std::memory_order_relaxed);
            if (k < 6 || (k % 500) == 0) {
                const float* v0 = win.vertex[0];
                const float* u0 = static_cast<const float*>(win.uniform[0]);
                uint32_t datamask = 0;
                for (uint32_t bi = 0; bi < 16; bi++) if (win.vertex[bi]) datamask |= 1u << bi;
                LOG_INFO("mirrorprobe", "#%u nv %u idx %u vtx %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | u0 %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f | tgt %ux%u texmask 0x%x | declared 0x%x data 0x%x",
                         k, win.vertex_count, win.index_count,
                         v0 ? v0[0] : 0.0f, v0 ? v0[1] : 0.0f, v0 ? v0[2] : 0.0f, v0 ? v0[3] : 0.0f,
                         v0 ? v0[4] : 0.0f, v0 ? v0[5] : 0.0f, v0 ? v0[6] : 0.0f, v0 ? v0[7] : 0.0f,
                         u0 ? u0[0] : 0.0f, u0 ? u0[1] : 0.0f, u0 ? u0[2] : 0.0f, u0 ? u0[3] : 0.0f,
                         u0 ? u0[4] : 0.0f, u0 ? u0[5] : 0.0f, u0 ? u0[6] : 0.0f, u0 ? u0[7] : 0.0f,
                         win.target_width, win.target_height, win.texture_mask, win.vertex_inputs, datamask);
            }
        }
        /* CONSOLE vs WINE at the same draw. Same mirror code, same game, but on
         * the console the picture only fills the bottom-right corner of the
         * 1280x720 frame while Wine fills all of it. These are the values that
         * decide it -- the RSX surface window, viewport, scissor and the colour
         * target size -- logged for the first draws only, so the log stays small
         * on a device that throttles when it is written to. */
        {
            static std::atomic<int> probe{0};
            if (probe.fetch_add(1, std::memory_order_relaxed) < 20) {
                LOG_INFO("drawprobe2",
                         "draw %d: surface clip %u,%u %ux%u | window off %u,%u | "
                         "viewport %u %u | scale %.4f %.4f | offset %.2f %.2f | scissor %u,%u %ux%u",
                         probe.load() - 1,
                         unsigned(R(SURFACE_CLIP_HORIZONTAL) & 0xFFFF), unsigned(R(SURFACE_CLIP_VERTICAL) & 0xFFFF),
                         clip_w(), clip_h(),
                         unsigned(R(0x0210) & 0xFFFF), unsigned(R(0x0214) & 0xFFFF),
                         unsigned(R(0x0A00) >> 16), unsigned(R(0x0A04) >> 16),
                         as_float(R(0x0A10)), as_float(R(0x0A14)),
                         as_float(R(0x0A08)), as_float(R(0x0A0C)),
                         unsigned(R(SCISSOR_HORIZONTAL) & 0xFFFF), unsigned(R(SCISSOR_VERTICAL) & 0xFFFF),
                         unsigned(R(SCISSOR_HORIZONTAL) >> 16), unsigned(R(SCISSOR_VERTICAL) >> 16));
            }
        }
        {
            const auto _rd_t1 = std::chrono::steady_clock::now();
            if (wgpu::capture_active()) wgpu::capture_draw(win, g_frame_no_rsx);
            wgpu::draw(win);
            const auto _rd_t2 = std::chrono::steady_clock::now();
            auto us = [](auto a, auto b) { return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(b - a).count()); };
            t_rdraw_before_us.fetch_add(us(_rd_t0, _rd_t1), std::memory_order_relaxed);
            t_rdraw_mirror_us.fetch_add(us(_rd_t1, _rd_t2), std::memory_order_relaxed);
            const uint64_t n = n_rdraw.fetch_add(1, std::memory_order_relaxed) + 1;
            if ((n % 1200) == 0) {
                LOG_INFO("drawprof2", "renderer draw: before mirror %llu us, mirror %llu us (per draw, %llu draws)",
                         (unsigned long long)(t_rdraw_before_us.load() / n),
                         (unsigned long long)(t_rdraw_mirror_us.load() / n),
                         (unsigned long long)n);
            }
        }    }
    if (query) {
        vkCmdEndQuery(cmd, g_qpool, qidx);
        g_counter_queries.push_back(qidx);
    }
    g_stats.phase[6] += ticks() - ph;
    for (uint32_t i = 0; i < g_pass.color_count; i++) g_pass.colors[i]->generation++;
    if (g_pass.depth) g_pass.depth->generation++;
    g_stats.draws++;
    g_stats.vertices += vcount;
    if (g_trace) {
        static const uint32_t dump_at = std::getenv("GOWA_TRACE_DUMP_DRAW") ? std::atoi(std::getenv("GOWA_TRACE_DUMP_DRAW")) : 0;
        static const uint32_t dump_target = std::getenv("GOWA_TRACE_DUMP_TARGET") ? static_cast<uint32_t>(std::strtoul(std::getenv("GOWA_TRACE_DUMP_TARGET"), nullptr, 16)) : ~0u;
        static bool dumped_target = false;
        static const uint32_t after_target = std::getenv("GOWA_TRACE_DUMP_AFTER_TARGET") ? static_cast<uint32_t>(std::strtoul(std::getenv("GOWA_TRACE_DUMP_AFTER_TARGET"), nullptr, 16)) : ~0u;
        static bool seen_after = false;
        bool on_after = !colors.empty() && colors[0] && colors[0]->offset == after_target;
        static const uint32_t dump_target_count = [] {
            const char* e = std::getenv("GOWA_TRACE_DUMP_TARGET");
            const char* c = e ? std::strchr(e, ':') : nullptr;
            return c ? static_cast<uint32_t>(std::atoi(c + 1)) : 0u;
        }();
        bool hit_target = !dumped_target && !colors.empty() && colors[0] && colors[0]->offset == dump_target && (!dump_target_count || colors.size() == dump_target_count);
        if (!dumped_target && seen_after && !on_after) hit_target = true;
        if (on_after) seen_after = true;
        if (hit_target) dumped_target = true;
        if (++g_trace_draws == dump_at || hit_target) {
            end_pass();
            LOG_INFO("rsx", "dumping surfaces after traced draw %u", g_trace_draws);
            schedule_dumps();
        }
    }
    return true;
}

uint32_t morton(uint32_t x, uint32_t y, uint32_t log_w, uint32_t log_h) {
    uint32_t m = std::min(log_w, log_h), v = 0;
    for (uint32_t k = 0; k < m; k++) v |= (((x >> k) & 1) << (2 * k)) | (((y >> k) & 1) << (2 * k + 1));
    if (log_w > m) v |= (x >> m) << (2 * m);
    else if (log_h > m) v |= (y >> m) << (2 * m);
    return v;
}

uint16_t argb_to_565(uint32_t c) {
    uint32_t r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
    return static_cast<uint16_t>(((r * 32 / 255) << 11) | ((g * 64 / 255) << 5) | (b * 32 / 255));
}

void nv308a_color(uint32_t index, uint32_t arg) {
    g_texture_pool.sync();
    if (index >= (R(0xA308) & 0xFFFF)) return;
    uint32_t point = R(0xA304);
    uint32_t x = (point & 0xFFFF) + index, y = point >> 16;
    uint32_t fmt = R(0x6300);
    uint32_t pitch = R(0x6304) >> 16;
    uint32_t bpp = fmt == 4 ? 2 : 4;
    uint32_t ea = lv2::rsx_address(R(0x630C) + x * bpp + y * pitch, R(0x6188));
    static std::atomic<uint32_t> n308a{0}, n308a_drop{0};
    const uint32_t total = n308a.fetch_add(1);
    if (total < 6) {
        LOG_INFO("nv308a", "idx %u arg 0x%08x fmt 0x%x pitch %u dstreg 0x%x loc 0x%x point 0x%x -> ea 0x%08x readable %d",
                 index, arg, fmt, pitch, R(0x630C), R(0x6188), point, ea, readable(ea, bpp) ? 1 : 0);
    }
    if (!ea || !readable(ea, bpp)) {
        if (n308a_drop.fetch_add(1) < 6) LOG_WARN("nv308a", "DROPPED ea 0x%08x mapped %d", ea, vm::is_mapped(ea) ? 1 : 0);
        return;
    }
    if (trace::on(trace::RSX)) trace::emit(trace::T_COPY, trace::COPY_NV308A, ea, ea, bpp, 0, arg);
    if (bpp == 4) vm::write32(ea, arg);
    else vm::write16(ea, argb_to_565(arg));
}

void nv0039_transfer() {
    if (atlas_trace()) {
        const uint32_t d = R(0x2310);
        if (overlaps_atlas(d, 0x40000)) LOG_INFO("atlas", "nv0039 dst reg 0x%x in ATLAS range", d);
    }
    g_texture_pool.sync();
    if (std::getenv("GOWA_COPY_LOG")) LOG_INFO("rsxcopy", "nv0039 in 0x%x dma 0x%x out 0x%x dma 0x%x pitch %d/%d len %u lines %u fmt 0x%x", R(0x230C), R(0x2184), R(0x2310), R(0x2188), int32_t(R(0x2314)),
                                                 int32_t(R(0x2318)), R(0x231C), R(0x2320), R(0x2324));
    if (g_trace) LOG_INFO("rsx", "trace nv0039 in 0x%x dma 0x%x out 0x%x dma 0x%x pitch %d/%d len %u lines %u fmt 0x%x", R(0x230C), R(0x2184), R(0x2310), R(0x2188), int32_t(R(0x2314)), int32_t(R(0x2318)), R(0x231C), R(0x2320), R(0x2324));
    uint32_t len = R(0x231C), lines = R(0x2320), fmt = R(0x2324);
    uint32_t in_stride = fmt & 0xFF, out_stride = (fmt >> 8) & 0xFF;
    if (!len || !lines || in_stride < 1 || in_stride > 4 || out_stride < 1 || out_stride > 4) return;
    int32_t in_pitch = static_cast<int32_t>(R(0x2314)), out_pitch = static_cast<int32_t>(R(0x2318));
    uint32_t src = lv2::rsx_address(R(0x230C), R(0x2184));
    uint32_t dst = lv2::rsx_address(R(0x2310), R(0x2188));
    if (!src || !dst) return;
    if (trace::on(trace::RSX)) trace::emit(trace::T_COPY, trace::COPY_NV0039 | (in_stride << 8) | (out_stride << 16), src, dst, len, lines, uint64_t(uint32_t(in_pitch)) | (uint64_t(uint32_t(out_pitch)) << 32));
    static std::vector<uint8_t> line;
    line.resize(len);
    for (uint32_t l = 0; l < lines; l++) {
        uint32_t s = src + static_cast<uint32_t>(int64_t(in_pitch) * l), d = dst + static_cast<uint32_t>(int64_t(out_pitch) * l);
        if (!readable(s, uint64_t(len - 1) * in_stride + 1) || !readable(d, uint64_t(len - 1) * out_stride + 1)) return;
        vm::host_write(d, uint64_t(len - 1) * out_stride + 1);
        if (in_stride == 1 && out_stride == 1) {
            pgw::copy(d, s, len);
            continue;
        }
        for (uint32_t i = 0; i < len; i++) line[i] = *vm::ptr(s + i * in_stride);
        for (uint32_t i = 0; i < len; i++) *vm::ptr(d + i * out_stride) = line[i];
    }
}

void nv3089_transfer(uint32_t arg) {
    if (atlas_trace()) {
        const uint32_t d = R(0x630C);
        if (overlaps_atlas(d, 0x40000)) LOG_INFO("atlas", "nv3089 dst reg 0x%x in ATLAS range", d);
    }
    g_texture_pool.sync();
    if (std::getenv("GOWA_COPY_LOG")) LOG_INFO("rsxcopy", "nv3089 src 0x%x dma 0x%x in 0x%x fmt 0x%x out 0x%x/0x%x clip 0x%x/0x%x dst 0x%x dma 0x%x pitch 0x%x surf 0x%x cfmt 0x%x/0x%x dsdx 0x%x/0x%x arg 0x%x", R(0xC408), R(0xC184),
                                                 R(0xC400), R(0xC404), R(0xC310), R(0xC314), R(0xC308), R(0xC30C), R(0x630C), R(0x6188), R(0x6304), R(0xC198), R(0xC300), R(0x6300), R(0xC318), R(0xC31C), arg);
    if (g_trace) LOG_INFO("rsx", "trace nv3089 src 0x%x dma 0x%x in 0x%x fmt 0x%x out 0x%x/0x%x size 0x%x dst 0x%x dma 0x%x surf 0x%x dsdx 0x%x", R(0xC408), R(0xC184), R(0xC400), R(0xC404), R(0xC310), R(0xC314), R(0xC30C), R(0x630C), R(0x6188), R(0xC198), R(0xC318));
    if (R(0xC304) != 3) {
        if (std::getenv("GOWA_COPY_LOG")) LOG_WARN("rsxcopy", "nv3089 skipped at line %d", __LINE__);
        return;
    }
    uint32_t in_size = R(0xC400), in_fmt = R(0xC404);
    uint32_t in_w = in_size & 0xFFFF, in_h = in_size >> 16;
    uint32_t src_bpp = R(0xC300) == 7 ? 2 : 4;
    uint32_t in_pitch = in_fmt & 0xFFFF;
    if (!in_pitch) in_pitch = in_w * src_bpp;
    bool center = ((in_fmt >> 16) & 0xFF) == 1;
    float fx = (arg & 0xFFFF) / 16.0f, fy = (arg >> 16) / 16.0f;
    uint32_t in_x = center ? uint32_t(std::floor(std::max(fx, 0.5f) - 0.5f)) : uint32_t(fx);
    uint32_t in_y = center ? uint32_t(std::floor(std::max(fy, 0.5f) - 0.5f)) : uint32_t(fy);
    uint32_t out_point = R(0xC310), out_size = R(0xC314), clip_point = R(0xC308), clip_size = R(0xC30C);
    uint32_t out_x = out_point & 0xFFFF, out_y = out_point >> 16, out_w = out_size & 0xFFFF, out_h = out_size >> 16;
    uint32_t clip_x = clip_point & 0xFFFF, clip_y = clip_point >> 16;
    uint32_t clip_w = std::min(clip_size & 0xFFFF, out_w), clip_h = std::min(clip_size >> 16, out_h);
    if (!clip_w || !clip_h || !in_w || !in_h) {
        if (std::getenv("GOWA_COPY_LOG")) LOG_WARN("rsxcopy", "nv3089 skipped at line %d", __LINE__);
        return;
    }
    int32_t dsdx_raw = static_cast<int32_t>(R(0xC318)), dtdy_raw = static_cast<int32_t>(R(0xC31C));
    if (!dsdx_raw || !dtdy_raw) {
        if (std::getenv("GOWA_COPY_LOG")) LOG_WARN("rsxcopy", "nv3089 skipped at line %d", __LINE__);
        return;
    }
    double dsdx = dsdx_raw / 1048576.0, dtdy = dtdy_raw / 1048576.0;
    uint32_t src = lv2::rsx_address(R(0xC408) + in_y * in_pitch + in_x * src_bpp, R(0xC184));
    if (!src) {
        if (std::getenv("GOWA_COPY_LOG")) LOG_WARN("rsxcopy", "nv3089 skipped at line %d", __LINE__);
        return;
    }
    bool swizzled = R(0xC198) == 0x31337A73;
    uint32_t dst_fmt = swizzled ? (R(0x8300) & 0xFFFF) : R(0x6300);
    uint32_t dst_bpp = dst_fmt == 4 ? 2 : 4;
    uint32_t dst_pitch = R(0x6304) >> 16;
    uint32_t log_w = (R(0x8300) >> 16) & 0xFF, log_h = (R(0x8300) >> 24) & 0xFF;
    uint32_t dst = swizzled ? lv2::rsx_address(R(0x8304), R(0x8184)) : lv2::rsx_address(R(0x630C), R(0x6188));
    if (!dst) {
        if (std::getenv("GOWA_COPY_LOG")) LOG_WARN("rsxcopy", "nv3089 skipped at line %d", __LINE__);
        return;
    }
    uint32_t x0 = std::max(clip_x, out_x), y0 = std::max(clip_y, out_y);
    uint32_t x1 = std::min(clip_x + clip_w, out_x + out_w), y1 = std::min(clip_y + clip_h, out_y + out_h);
    if (x1 <= x0 || y1 <= y0) {
        if (std::getenv("GOWA_COPY_LOG")) LOG_WARN("rsxcopy", "nv3089 skipped at line %d", __LINE__);
        return;
    }
    if (!readable(src, uint64_t(in_h - 1 - std::min(in_y, in_h - 1)) * in_pitch + in_w * src_bpp)) {
        if (std::getenv("GOWA_COPY_LOG")) LOG_WARN("rsxcopy", "nv3089 skipped at line %d", __LINE__);
        return;
    }
    if (trace::on(trace::RSX)) {
        bool scaled = dsdx_raw != (1 << 20) || dtdy_raw != (1 << 20);
        trace::emit(trace::T_COPY, trace::COPY_NV3089, src, dst, uint64_t(x0) | (uint64_t(y0) << 16) | (uint64_t(x1) << 32) | (uint64_t(y1) << 48),
                    uint64_t(in_pitch) | (uint64_t(swizzled ? 0 : dst_pitch) << 32),
                    uint64_t(out_x) | (uint64_t(out_y) << 16) | (uint64_t(src_bpp) << 32) | (uint64_t(dst_bpp) << 40) | (uint64_t(swizzled) << 48) | (uint64_t(scaled) << 49));
    }
    bool unscaled = dsdx_raw == (1 << 20) && dtdy_raw == (1 << 20);
    if (unscaled && !swizzled && src_bpp == dst_bpp && x1 - out_x <= in_w && y1 - out_y <= in_h) {
        uint32_t row = (x1 - x0) * dst_bpp;
        uint64_t s_lo = src + uint64_t(y0 - out_y) * in_pitch + (x0 - out_x) * src_bpp, s_hi = src + uint64_t(y1 - 1 - out_y) * in_pitch + (x0 - out_x) * src_bpp + row;
        uint64_t d_lo = dst + uint64_t(y0) * dst_pitch + x0 * dst_bpp, d_hi = dst + uint64_t(y1 - 1) * dst_pitch + x0 * dst_bpp + row;
        if (d_hi > 0x100000000ull || !vm::range_mapped(uint32_t(d_lo), d_hi - d_lo)) {
            if (std::getenv("GOWA_COPY_LOG")) LOG_WARN("rsxcopy", "nv3089 skipped at line %d", __LINE__);
            return;
        }
        vm::host_write(uint32_t(d_lo), d_hi - d_lo);
        bool overlap = s_lo < d_hi && d_lo < s_hi;
        static std::vector<uint8_t> staging;
        if (overlap) {
            staging.resize(size_t(row) * (y1 - y0));
            for (uint32_t y = y0; y < y1; y++) std::memcpy(&staging[size_t(y - y0) * row], vm::ptr(src + (y - out_y) * in_pitch + (x0 - out_x) * src_bpp), row);
            for (uint32_t y = y0; y < y1; y++) pgw::write(dst + y * dst_pitch + x0 * dst_bpp, &staging[size_t(y - y0) * row], row);
        } else {
            for (uint32_t y = y0; y < y1; y++) pgw::copy(dst + y * dst_pitch + x0 * dst_bpp, src + (y - out_y) * in_pitch + (x0 - out_x) * src_bpp, row);
        }
        g_stats.blit_fast++;
        return;
    }
    g_stats.blit_slow++;
    static std::vector<int32_t> cols;
    cols.resize(x1 - x0);
    for (uint32_t x = x0; x < x1; x++) {
        double su = (x - out_x + 0.5) * dsdx;
        cols[x - x0] = std::clamp(int32_t(su < 0 ? in_w + std::floor(su) : std::floor(su)), 0, int32_t(in_w - 1)) * int32_t(src_bpp);
    }
    static std::vector<uint32_t> pixels;
    pixels.resize(size_t(x1 - x0) * (y1 - y0));
    size_t k = 0;
    for (uint32_t y = y0; y < y1; y++) {
        double sv = (y - out_y + 0.5) * dtdy;
        int32_t sy = std::clamp(int32_t(sv < 0 ? in_h + std::floor(sv) : std::floor(sv)), 0, int32_t(in_h - 1));
        const uint8_t* rowp = vm::ptr(src + sy * in_pitch);
        if (src_bpp == 4) {
            for (uint32_t x = x0; x < x1; x++) {
                uint32_t v;
                std::memcpy(&v, rowp + cols[x - x0], 4);
                pixels[k++] = __builtin_bswap32(v);
            }
        } else {
            for (uint32_t x = x0; x < x1; x++) {
                uint16_t v;
                std::memcpy(&v, rowp + cols[x - x0], 2);
                pixels[k++] = __builtin_bswap16(v);
            }
        }
    }
    if (swizzled) vm::host_write(dst, (uint64_t(1) << log_w) * (uint64_t(1) << log_h) * dst_bpp);
    else vm::host_write(dst + y0 * dst_pitch, uint64_t(y1 - y0) * dst_pitch);
    k = 0;
    for (uint32_t y = y0; y < y1; y++) {
        for (uint32_t x = x0; x < x1; x++) {
            uint32_t pixel = pixels[k++];
            uint32_t d = swizzled ? dst + morton(x, y, log_w, log_h) * dst_bpp : dst + y * dst_pitch + x * dst_bpp;
            if (!vm::is_mapped(d)) return;
            if (dst_bpp == 4) vm::write32(d, src_bpp == 4 ? pixel : 0xFF000000u | (((pixel >> 11) & 0x1F) * 255 / 31) << 16 | (((pixel >> 5) & 0x3F) * 255 / 63) << 8 | ((pixel & 0x1F) * 255 / 31));
            else vm::write16(d, src_bpp == 2 ? uint16_t(pixel) : argb_to_565(pixel));
        }
    }
}

bool copy_engine(uint32_t reg, uint32_t arg) {
    if (reg >= 0xA400 && reg < 0xC000) {
        nv308a_color((reg - 0xA400) / 4, arg);
        return true;
    }
    if (reg == 0x2328) {
        nv0039_transfer();
        return true;
    }
    if (reg == 0xC40C) {
        nv3089_transfer(arg);
        return true;
    }
    return false;
}

struct Writeback {
    uint8_t* data;
    uint32_t ea;
    uint32_t pitch;
    uint32_t width;
    uint32_t height;
    uint32_t bpp;
};

std::vector<Writeback> g_writebacks[2];
bool g_complete_all = true;

uint32_t format_bytes(VkFormat f);

struct Dump {
    uint8_t* data;
    uint32_t offset;
    uint32_t width;
    uint32_t height;
    VkFormat format;
    bool main;
    std::string name;
};

std::vector<Dump> g_dumps;

void schedule_dumps() {
    static const std::string only = std::getenv("GOWA_DUMP_ONLY") ? std::string(",") + std::getenv("GOWA_DUMP_ONLY") + "," : std::string();
    for (auto& [k, s] : g_surfaces) {
        if (!only.empty()) {
            char key[16];
            std::snprintf(key, sizeof key, ",%x,", s->offset);
            if (only.find(key) == std::string::npos) continue;
        }
        if (s->depth() && s->format != VK_FORMAT_D24_UNORM_S8_UINT) continue;
        uint32_t bpp = s->depth() ? 4 : format_bytes(s->format);
        if (bpp != 4) continue;
        RingAlloc a;
        if (!ring_alloc(uint64_t(s->iw) * s->ih * 4, 16, a)) continue;
        transition(s.get(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy c{};
        c.bufferOffset = a.offset;
        c.imageSubresource = {VkImageAspectFlags(s->depth() ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), 0, 0, 1};
        c.imageExtent = {s->iw, s->ih, 1};
        vkCmdCopyImageToBuffer(frame_cmd(), s->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, a.buffer, 1, &c);
        g_dumps.push_back({a.ptr, s->offset, s->iw, s->ih, s->format, s->main});
    }
}

void schedule_snapshot(Surface* s, uint32_t w, uint32_t h, const std::string& name) {
    if (s->depth() || format_bytes(s->format) != 4) return;
    w = std::min(up(w, s->scale), s->iw);
    h = std::min(up(h, s->scale), s->ih);
    RingAlloc a;
    if (!ring_alloc(uint64_t(w) * h * 4, 16, a)) return;
    transition(s, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy c{};
    c.bufferOffset = a.offset;
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {w, h, 1};
    vkCmdCopyImageToBuffer(frame_cmd(), s->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, a.buffer, 1, &c);
    g_dumps.push_back({a.ptr, s->offset, w, h, s->format, s->main, name});
}

void schedule_image_snapshot(VkImage image, uint32_t w, uint32_t h, const std::string& name,
                             VkFormat format) {
    /* The readback size follows the image's real format. Assuming four bytes per
     * pixel made an R8 glyph atlas look like noise in the dump while the code was
     * correct -- a measurement bug, not a rendering one. */
    const uint32_t bpp = format == VK_FORMAT_R8_UNORM ? 1u : 4u;
    RingAlloc a;
    if (!ring_alloc(uint64_t(w) * h * bpp, 16, a)) return;
    VkBufferImageCopy c{};
    c.bufferOffset = a.offset;
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {w, h, 1};
    vkCmdCopyImageToBuffer(frame_cmd(), image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, a.buffer, 1, &c);
    g_dumps.push_back({a.ptr, 0, w, h, format, false, name});
}

void write_dump(const Dump& d) {
    {
        char fn[512];
        if (!d.name.empty()) std::snprintf(fn, sizeof fn, "%s", d.name.c_str());
        else std::snprintf(fn, sizeof fn, "surface_%s_%08x_%ux%u_f%d.ppm", d.main ? "main" : (d.format == VK_FORMAT_D24_UNORM_S8_UINT ? "depth" : "local"), d.offset, d.width, d.height, int(d.format));
        FILE* f = std::fopen(fn, "wb");
        if (!f) return;
        std::fprintf(f, "P6\n%u %u\n255\n", d.width, d.height);
        std::vector<uint8_t> row(d.width * 3);
        float zmin = 1e30f, zmax = -1e30f;
        /* R8_UNORM is one byte per pixel: read it as luminance. */
        const bool r8 = d.format == VK_FORMAT_R8_UNORM;
        const uint32_t stride = r8 ? 1u : 4u;
        if (r8) {
            for (uint32_t y = 0; y < d.height; y++) {
                const uint8_t* p = d.data + uint64_t(y) * d.width;
                for (uint32_t x = 0; x < d.width; x++) {
                    row[x * 3] = row[x * 3 + 1] = row[x * 3 + 2] = p[x];
                }
                std::fwrite(row.data(), 1, row.size(), f);
            }
            std::fclose(f);
            return;
        }
        for (uint32_t y = 0; y < d.height; y++) {
            const uint8_t* p = d.data + uint64_t(y) * d.width * stride;
            for (uint32_t x = 0; x < d.width; x++) {
                if (d.format == VK_FORMAT_D24_UNORM_S8_UINT) {
                    uint32_t v;
                    std::memcpy(&v, p + x * 4, 4);
                    float z = (v & 0xFFFFFF) / 16777215.0f;
                    zmin = std::min(zmin, z);
                    zmax = std::max(zmax, z);
                    uint8_t g = uint8_t(std::clamp((1.0f - z) * 20.0f, 0.0f, 1.0f) * 255.0f);
                    row[x * 3] = row[x * 3 + 1] = row[x * 3 + 2] = g;
                } else if (d.format == VK_FORMAT_R32_SFLOAT) {
                    float v;
                    std::memcpy(&v, p + x * 4, 4);
                    zmin = std::min(zmin, v);
                    zmax = std::max(zmax, v);
                    uint8_t g = uint8_t(std::clamp(v, 0.0f, 1.0f) * 255.0f);
                    row[x * 3] = row[x * 3 + 1] = row[x * 3 + 2] = g;
                } else if (d.format == VK_FORMAT_R8G8B8A8_UNORM) {
                    row[x * 3] = p[x * 4];
                    row[x * 3 + 1] = p[x * 4 + 1];
                    row[x * 3 + 2] = p[x * 4 + 2];
                } else {
                    row[x * 3] = p[x * 4 + 2];
                    row[x * 3 + 1] = p[x * 4 + 1];
                    row[x * 3 + 2] = p[x * 4];
                }
            }
            std::fwrite(row.data(), 1, row.size(), f);
        }
        std::fclose(f);
        if (std::getenv("GOWA_DUMP_ALPHA") && (d.format == VK_FORMAT_B8G8R8A8_UNORM || d.format == VK_FORMAT_R8G8B8A8_UNORM)) {
            std::string an = std::string(fn).substr(0, std::strlen(fn) - 4) + "_alpha.ppm";
            if (FILE* af = std::fopen(an.c_str(), "wb")) {
                std::fprintf(af, "P6\n%u %u\n255\n", d.width, d.height);
                for (uint32_t y = 0; y < d.height; y++) {
                    const uint8_t* p = d.data + uint64_t(y) * d.width * 4;
                    for (uint32_t x = 0; x < d.width; x++) row[x * 3] = row[x * 3 + 1] = row[x * 3 + 2] = p[x * 4 + 3];
                    std::fwrite(row.data(), 1, row.size(), af);
                }
                std::fclose(af);
            }
        }
        if (d.name.empty()) LOG_INFO("rsx", "dumped %s z %f..%f", fn, zmin, zmax);
    }
}

void complete_dumps() {
    for (const Dump& d : g_dumps) {
        auto copy = std::make_shared<std::vector<uint8_t>>(d.data, d.data + uint64_t(d.width) * d.height * 4);
        Dump owned = d;
        owned.data = copy->data();
        std::thread([owned, copy] { write_dump(owned); }).detach();
    }
    g_dumps.clear();
}

uint32_t format_bytes(VkFormat f) {
    switch (f) {
    case VK_FORMAT_R8_UNORM: return 1;
    case VK_FORMAT_R5G6B5_UNORM_PACK16: case VK_FORMAT_A1R5G5B5_UNORM_PACK16: case VK_FORMAT_R8G8_UNORM: return 2;
    case VK_FORMAT_R16G16B16A16_SFLOAT: return 8;
    case VK_FORMAT_R32G32B32A32_SFLOAT: return 16;
    default: return 4;
    }
}

/* Every dirty colour surface the guest owns must be written back, not only the
 * main one. A title may render a texture with the GPU and then sample it by its
 * guest address -- the glyph atlas is exactly that. Skipping non-main surfaces
 * left that memory holding whatever was there before, and the sampled result was
 * static: the striping across all text. */
void schedule_writebacks() {
    for (auto& [k, s] : g_surfaces) {
        if (!s->dirty || s->depth()) continue;
        s->dirty = false;
        uint32_t ea = lv2::rsx_address(s->offset, 1);
        if (atlas_trace() && overlaps_atlas(s->offset, uint64_t(s->width) * s->height * 4)) {
            LOG_INFO("atlas", "writeback off 0x%x -> ea 0x%08x %ux%u pitch %u",
                     s->offset, ea, s->width, s->height, s->pitch);
        }
        uint32_t bpp = format_bytes(s->format);
        uint32_t pitch = s->pitch ? s->pitch : s->width * bpp;
        if (!ea || !readable(ea, uint64_t(pitch) * (s->height - 1) + uint64_t(s->width) * bpp)) continue;
        RingAlloc a;
        if (!ring_alloc(uint64_t(s->width) * s->height * bpp, 16, a)) continue;
        transition(s.get(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy c{};
        c.bufferOffset = a.offset;
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageExtent = {s->width, s->height, 1};
        vkCmdCopyImageToBuffer(frame_cmd(), s->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, a.buffer, 1, &c);
        g_writebacks[frame_serial() & 1].push_back({a.ptr, ea, pitch, s->width, s->height, bpp});
    }
}

void complete_writebacks(std::vector<Writeback>& list) {
    for (const Writeback& w : list) {
        for (uint32_t y = 0; y < w.height; y++) {
            const uint8_t* src = w.data + uint64_t(y) * w.width * w.bpp;
            uint8_t* dst = vm::ptr(w.ea + y * w.pitch);
            if (w.bpp == 4) {
                for (uint32_t x = 0; x < w.width; x++) {
                    uint32_t v;
                    std::memcpy(&v, src + x * 4, 4);
                    v = __builtin_bswap32(v);
                    std::memcpy(dst + x * 4, &v, 4);
                }
            } else if (w.bpp == 2) {
                for (uint32_t x = 0; x < w.width; x++) {
                    dst[x * 2] = src[x * 2 + 1];
                    dst[x * 2 + 1] = src[x * 2];
                }
            } else if (w.bpp == 8) {
                for (uint32_t x = 0; x < w.width * 4; x++) {
                    dst[x * 2] = src[x * 2 + 1];
                    dst[x * 2 + 1] = src[x * 2];
                }
            } else if (w.bpp == 16) {
                for (uint32_t x = 0; x < w.width * 4; x++) {
                    uint32_t v;
                    std::memcpy(&v, src + x * 4, 4);
                    v = __builtin_bswap32(v);
                    std::memcpy(dst + x * 4, &v, 4);
                }
            } else {
                std::memcpy(dst, src, w.width);
            }
        }
    }
    list.clear();
}

/* Called for every immediate attribute write. `a` is the attribute index, and
 * the write completes a vertex only when this attribute was already written
 * since the previous one; then the finished vertex is kept and a new one
 * starts. Values land in g_imv_cur.attr[a], with the usual default w = 1 for
 * the 3F/2F forms handled by the caller. */
/* Immediate submission arrives grouped per attribute: for a 4-vertex quad the
 * title writes SET_VERTEX_DATA3F_M (three registers) four times, then
 * SET_VERTEX_DATA2F_M (two registers) four times. A vertex is therefore one
 * write of an attribute's component 0, and the number of such writes is that
 * attribute's vertex count. Measured: 0x1510 x4 + 0x1880 x4 = 4 vertices for
 * prim 8, which hardware draws as a quad and this runtime drew as nothing. */
void imm_attr_store(uint32_t a, uint32_t c, float f) {
    if (!g_in_begin || a >= 16) return;
    /* The value belongs to the vertex this attribute last began: the register
     * group for one vertex is written in order, so the index stands. */
    const uint32_t v = g_imv_count[a] ? g_imv_count[a] - 1 : 0;
    if (v >= g_imv.size()) g_imv.resize(v + 1);
    g_imv[v].attr[a][c] = f;
    g_imv[v].have[a] = true;
}

uint32_t imm_attr_begin(uint32_t a) {
    if (!g_in_begin) return 0;
    return g_imv_count[a]++;
}

void imm_vertex_finish() {
    uint32_t n = 0;
    for (uint32_t a = 0; a < 16; a++) n = std::max(n, g_imv_count[a]);
    static const bool dbg = std::getenv("PS3BASE_IMV_LOG") != nullptr;
    if (dbg) {
        static std::atomic<uint64_t> k{0};
        if (k.fetch_add(1) < 8)
            LOG_INFO("rsx", "imv finish: verts %u stored %zu cnt0 %u cnt1 %u", n, g_imv.size(), g_imv_count[0], g_imv_count[1]);
    }
    if (g_imv.size() > n) g_imv.resize(n);
}
void set_immediate(uint32_t attr, const float* v, uint32_t n) {
    if (attr >= 16) return;
    for (uint32_t i = 0; i < 4; i++) g_imm[attr][i] = i < n ? v[i] : (i == 3 ? 1.0f : 0.0f);
    g_imm_set[attr] = true;
}

bool immediate_method(uint32_t reg, uint32_t arg) {
    float f;
    std::memcpy(&f, &arg, 4);
    if (reg >= 0x1C00 && reg < 0x1D00) {
        uint32_t a = (reg - 0x1C00) / 16, c = ((reg - 0x1C00) / 4) & 3;
        if (c == 0) { set_immediate(a, g_imm[a], 4); imm_attr_begin(a); }
        g_imm[a][c] = f;
        g_imm_set[a] = true;
        imm_attr_store(a, c, f);
        return true;
    }
    if (reg >= 0x1500 && reg < 0x1600) {
        uint32_t a = (reg - 0x1500) / 16, c = ((reg - 0x1500) / 4) & 3;
        if (c < 3) {
            if (c == 0) { g_imm[a][3] = 1.0f; imm_attr_begin(a); }
            g_imm[a][c] = f;
            g_imm_set[a] = true;
            imm_attr_store(a, c, f);
        }
        return true;
    }
    if (reg >= 0x1880 && reg < 0x1900) {
        uint32_t a = (reg - 0x1880) / 8, c = ((reg - 0x1880) / 4) & 1;
        if (c == 0) {
            g_imm[a][2] = 0.0f;
            g_imm[a][3] = 1.0f;
            imm_attr_begin(a);
        }
        g_imm[a][c] = f;
        g_imm_set[a] = true;
        imm_attr_store(a, c, f);
        return true;
    }
    /* RPCS3 nv4097 set_vertex_data*_m -> util::push_vertex_data: EVERY immediate
     * format feeds BOTH the per-attribute register (constant path) AND the push
     * buffer when in_begin_end, where a write of component 0 opens a new vertex.
     * Conversions match decode_attribute (vertex arrays): 2S/4S are big-endian
     * int16 pairs, SCALED4S_M is normalised s16, 4UB is bytes/255. The film quad
     * (R&C2) is submitted as 2S_M vertices only, so the 2S path must store into
     * g_imv like 3F/2F/4F already do, or the draw is skipped with 0 vertices. */
    if (reg >= 0x1E40 && reg < 0x1E80) {
        uint32_t a = (reg - 0x1E40) / 4;
        if (a < 16) { imm_attr_begin(a); imm_attr_store(a, 0, f); }
        float v[1] = {f};
        set_immediate(a, v, 1);
        return true;
    }
    if (reg >= 0x1940 && reg < 0x1980) {
        uint32_t a = (reg - 0x1940) / 4;
        float v[4] = {(arg & 0xFF) / 255.0f, ((arg >> 8) & 0xFF) / 255.0f, ((arg >> 16) & 0xFF) / 255.0f, (arg >> 24) / 255.0f};
        if (a < 16) { imm_attr_begin(a); for (uint32_t c = 0; c < 4; c++) imm_attr_store(a, c, v[c]); }
        set_immediate(a, v, 4);
        return true;
    }
    if (reg >= 0x1900 && reg < 0x1940) {
        uint32_t a = (reg - 0x1900) / 4;
        /* arg is already host-order (LineReader byte-swaps FIFO words). RPCS3
         * set_vertex_data_impl applies the LE->BE conversion and then swaps
         * the two 16-bit halves back ((be << 16) | (be >> 16)), so relative to
         * the LineReader word the components arrive low half first: reading
         * hi/lo here transposes UVs (glyphs were rotated 90 degrees in the
         * RC2 menu/attract). Store lo first, for every attribute. */
        float v[2] = {float(int16_t(arg & 0xFFFF)), float(int16_t(arg >> 16))};
        if (a < 16) { imm_attr_begin(a); imm_attr_store(a, 0, v[0]); imm_attr_store(a, 1, v[1]); }
        set_immediate(a, v, 2);
        return true;
    }
    if ((reg >= 0x1980 && reg < 0x1A00) || (reg >= 0x0A80 && reg < 0x0B00)) {
        bool scaled = reg < 0x1000;
        uint32_t b = scaled ? 0x0A80 : 0x1980;
        uint32_t a = (reg - b) / 8, c = ((reg - b) / 4) & 1;
        float x = float(int16_t(arg >> 16)), y = float(int16_t(arg & 0xFFFF));
        if (scaled) {
            x = (x + 0.5f) / 32767.5f;
            y = (y + 0.5f) / 32767.5f;
        }
        if (c == 0 && a < 16) imm_attr_begin(a);
        if (a < 16) { imm_attr_store(a, c * 2, x); imm_attr_store(a, c * 2 + 1, y); }
        g_imm[a][c * 2] = x;
        g_imm[a][c * 2 + 1] = y;
        g_imm_set[a] = true;
        return true;
    }
    return false;
}

}

uint32_t reg(uint32_t method) { return R(method); }

std::atomic<uint32_t> g_zpass_draws{0};

void resolve_zpass() {
    if (g_qpool && g_qused) {
        std::vector<uint32_t> res(g_qused, 0);
        VkResult r = vkGetQueryPoolResults(vk().device, g_qpool, 0, g_qused, res.size() * 4, res.data(), 4, 0);
        static uint32_t frames = 0, reports = 0, zeros = 0, notready = 0, empty = 0;
        frames++;
        if (r == VK_NOT_READY) notready++;
        for (const PendingReport& p : g_pending_reports) {
            reports++;
            if (p.queries.empty()) empty++;
            uint64_t sum = 0;
            for (uint32_t q : p.queries) if (q < res.size()) sum += res[q];
            if (!sum) zeros++;
        }
        if (frames % 120 == 0) {
            LOG_INFO("rsx", "zpass: %u reports, %u zero, %u without queries, %u not-ready frames, %u queries last frame", reports, zeros, empty, notready, g_qused);
            reports = zeros = notready = empty = 0;
        }
        if (r == VK_SUCCESS || r == VK_NOT_READY) {
            for (const PendingReport& p : g_pending_reports) {
                uint64_t sum = 0;
                for (uint32_t q : p.queries) if (q < res.size()) sum += res[q];
                uint32_t v = static_cast<uint32_t>(std::min<uint64_t>(sum, 0xFFFFFFFFull));
                g_zpass_cache[p.ea] = v;
                if (vm::is_mapped(p.ea + 8)) vm::write32(p.ea + 8, v);
            }
        }
    }
    g_pending_reports.clear();
    g_qreset_needed = true;
}

uint32_t zpass_value(uint32_t ea) {
    static const uint32_t big = std::getenv("GOWA_ZPASS_VALUE") ? static_cast<uint32_t>(std::strtoul(std::getenv("GOWA_ZPASS_VALUE"), nullptr, 0)) : 0x100000u;
    if (!g_zpass_draws.load(std::memory_order_relaxed)) return 0u;
    if (!g_qpool) return big;
    g_pending_reports.push_back({ea, g_counter_queries});
    auto it = g_zpass_cache.find(ea);
    return it != g_zpass_cache.end() ? it->second : big;
}

void frame_complete_body();

void sync_decodes() { g_texture_pool.sync(); }

/* One line per run saying what the WebGPU mirror actually did. Printed from the
 * RSX stats path because the process does not return from main, so an atexit
 * hook never fires and the numbers would otherwise be invisible. */
static void wgpu_report_once() {
    static bool done = false;
    if (done || !wgpu::enabled()) return;
    done = true;
    const wgpu::Stats st = wgpu::stats();
    LOG_INFO("wgpu", "summary: %llu draws replayed, %llu pipelines, %llu textures, %.1f MiB uploaded, %llu skipped, %zu first-error",
             (unsigned long long)st.draws, (unsigned long long)st.pipelines, (unsigned long long)st.textures,
             double(st.upload_bytes) / (1024.0 * 1024.0), (unsigned long long)st.skipped, st.first_error.size());
    if (!st.first_error.empty()) LOG_WARN("wgpu", "first error: %s", st.first_error.c_str());
}
uint32_t needs_full_wait() { return (g_dumps.empty() ? 0u : 2u) | (g_qpool && g_qused ? 4u : 0u) | (mv::pending() ? 8u : 0u) | (edge_compute::enabled() ? 16u : 0u); }

void frame_complete(bool all) {
    g_complete_all = all;
    g_texture_pool.sync();
    uint64_t complete_start = ticks();
    frame_complete_body();
    g_stats.complete_ticks += ticks() - complete_start;
}

void frame_complete_body() {
    g_frame_draw = 0;
    g_frame_no_rsx++;
    double compile_ms = std::chrono::duration<double, std::milli>(g_compile_frame.time).count();
    if (compile_ms > 4.0) {
        LOG_INFO("rsx", "compile stall %.1f ms (vp %u, fp %u, pipelines %u, %u deferred past the budget)", compile_ms, g_compile_frame.vp, g_compile_frame.fp, g_compile_frame.pipelines, g_compile_frame.deferred);
    }
    g_compile_frame = {};
    if (!g_vb_checks.empty()) {
        uint32_t changed = 0;
        for (const VbCheck& c : g_vb_checks) {
            if (vm::is_mapped(c.ea) && vb_hash(c.ea, c.size) != c.hash) {
                if (changed++ < 40) LOG_WARN("rsx", "vertex data of draw #%u attr %u at 0x%08x+0x%x changed after the draw", c.draw, c.attr, c.ea, c.size);
            }
        }
        LOG_INFO("rsx", "vertex recheck: %u of %zu arrays changed after their draw", changed, g_vb_checks.size());
        g_vb_checks.clear();
    }
    edge_compute::frame_complete();
    resolve_zpass();
    uint64_t serial = frame_serial();
    complete_writebacks(g_writebacks[(serial + 1) & 1]);
    if (g_complete_all) complete_writebacks(g_writebacks[serial & 1]);
    complete_dumps();
    mv::complete();
    if (!std::getenv("GOWA_NO_GC")) collect_garbage();
}

namespace {

inline void vp_word(uint32_t arg) {
    /* PS3BASE_VP_LOG=1: every loaded instruction with its slot, and the LOAD
     * register that placed it. The decompiler needs a program that is
     * contiguous from its start slot; this is the evidence for whether the one
     * it receives is complete or has holes. */
    static const bool vp_log = std::getenv("PS3BASE_VP_LOG") != nullptr;
    if (vp_log) {
        LOG_INFO("vpload", "load %u slot %u word 0x%08x", R(TRANSFORM_PROGRAM_LOAD),
                 g_vp_load_word / 4, arg);
    }
    uint32_t load = R(TRANSFORM_PROGRAM_LOAD);
    if (g_vp_load_word / 4 != load && (g_vp_load_word % 4) == 0) g_vp_load_word = load * 4;
    if (g_vp_load_word < 544 * 4 && g_vp_ucode[g_vp_load_word] != arg) {
        g_vp_ucode[g_vp_load_word] = arg;
        g_vp_ucode_serial++;
    }
    g_vp_load_word++;
    g_regs[(TRANSFORM_PROGRAM_LOAD >> 2)] = g_vp_load_word / 4;
}

}


uint32_t* registers() { return g_regs; }

/* special_methods() now lives in rsx_special_methods.cpp so a build with no GPU
 * can satisfy the guest's RSX-init call without linking the renderer. */
#if !defined(PS3BASE_NO_RENDERER)
uint32_t method_run(uint32_t reg, const uint32_t* args, uint32_t n) {
    if (g_trace) return 0;
    if (reg == 0x0100) return 1;
    if (reg >= TRANSFORM_CONSTANT && reg < TRANSFORM_CONSTANT + 128) {
        uint32_t k = std::min<uint32_t>(n, (TRANSFORM_CONSTANT + 128 - reg) >> 2);
        uint32_t idx = R(TRANSFORM_CONSTANT_LOAD) * 4 + ((reg - TRANSFORM_CONSTANT) >> 2);
        uint32_t m = idx < 468 * 4 ? std::min<uint32_t>(k, 468 * 4 - idx) : 0;
        if (m && std::memcmp(&g_vp_constants[idx], args, m * 4) != 0) {
            vp_probe_words(idx, args, m);
            std::memcpy(&g_vp_constants[idx], args, m * 4);
            g_vp_constants_dirty = true;
        }
        return k;
    }
    if (reg >= TRANSFORM_PROGRAM && reg < TRANSFORM_PROGRAM + 128) {
        uint32_t k = std::min<uint32_t>(n, (TRANSFORM_PROGRAM + 128 - reg) >> 2);
        for (uint32_t i = 0; i < k; i++) vp_word(args[i]);
        return k;
    }
    return 0;
}

void method(uint32_t reg, uint32_t arg) {
    if (reg >= TRANSFORM_PROGRAM && reg < TRANSFORM_PROGRAM + 128) {
        vp_word(arg);
        return;
    }
    if (reg == TRANSFORM_PROGRAM_LOAD) {
        static const bool vp_log = std::getenv("PS3BASE_VP_LOG") != nullptr;
        if (vp_log) LOG_INFO("vpload", "SET_TRANSFORM_PROGRAM_LOAD slot %u", arg);
        g_vp_load_word = arg * 4;
    }
    if (g_trace && reg == TRANSFORM_CONSTANT_LOAD) LOG_INFO("rsx", "  const load %u", arg);
    if (reg >= TRANSFORM_CONSTANT && reg < TRANSFORM_CONSTANT + 128) {
        uint32_t idx = R(TRANSFORM_CONSTANT_LOAD) * 4 + ((reg - TRANSFORM_CONSTANT) >> 2);
        if (g_trace && idx < 8) LOG_INFO("rsx", "  const write idx %u reg 0x%x load %u arg 0x%08x", idx, reg, R(TRANSFORM_CONSTANT_LOAD), arg);
        if (idx < 468 * 4 && std::memcmp(&g_vp_constants[idx], &arg, 4) != 0) {
            vp_probe_words(idx, &arg, 1);
            std::memcpy(&g_vp_constants[idx], &arg, 4);
            g_vp_constants_dirty = true;
        }
        return;
    }
    begin_count(reg);
    switch (reg) {
    case INLINE_ARRAY:
        if (g_in_begin) g_inline.push_back(arg);
        return;
    case DRAW_ARRAYS:
    case DRAW_INDEX_ARRAY: {
        if (!g_in_begin) return;
        uint32_t first = arg & 0xFFFFFF, count = (arg >> 24) + 1;
        g_indexed = reg == DRAW_INDEX_ARRAY;
        if (!g_ranges.empty() && g_ranges.back().first + g_ranges.back().second == first) g_ranges.back().second += count;
        else g_ranges.push_back({first, count});
        return;
    }
    case ARRAY_ELEMENT16:
        if (g_in_begin) {
            g_elements.push_back(arg & 0xFFFF);
            g_elements.push_back(arg >> 16);
        }
        return;
    case ARRAY_ELEMENT32:
        if (g_in_begin) g_elements.push_back(arg);
        return;
    default: break;
    }
    g_regs[(reg >> 2) & 0x3FFF] = arg;
    if (reg == 0x17C8 && arg == 1) {
        g_zpass_draws.store(0, std::memory_order_relaxed);
        g_counter_queries.clear();
    }
    if (reg == BEGIN_END && !(arg & 0xFF) && g_in_begin && R(0x17CC)) g_zpass_draws.fetch_add(1, std::memory_order_relaxed);
    if (reg == 0x2328 || reg == 0xC40C || (reg >= 0xA400 && reg < 0xC000)) {
        uint64_t ct = ticks();
        bool handled = copy_engine(reg, arg);
        g_stats.copy_ticks += ticks() - ct;
        if (handled) return;
    }
    if (immediate_method(reg, arg)) return;
    /* Not "only when Vulkan is up": the wgpu backend is a renderer in its own
     * right, and on a console it is the only one. Gating here starved it of
     * every draw (measured: draw 0k/s in the stream, mirror never called). */
    if (!enabled() && !wgpu::device_ready()) return;
    switch (reg) {
    case CLEAR_SURFACE: clear(arg); break;
    case BEGIN_END:
        if (arg & 0xFF) {
            g_prim = arg & 0xFF;
            g_in_begin = true;
            g_ranges.clear();
            g_inline.clear();
            g_elements.clear();
            g_indexed = false;
            /* Sets g_begin_counting only when PS3BASE_DRAW_REGS is on; with the
             * knob off there is no 32 KiB histogram to clear (see above). */
            begin_count_reset();
            g_imv.clear();
            for (uint32_t a = 0; a < 16; a++) { g_imv_count[a] = 0; g_imv_index[a] = 0; }
        } else if (g_in_begin) {
            g_in_begin = false;
            g_begin_counting = false;
            imm_vertex_finish();
            uint64_t t0 = ticks();
            if (!draw()) g_stats.skipped++;
            g_stats.draw_ticks += ticks() - t0;
        }
        break;
    default: break;
    }
}
#endif  // !PS3BASE_NO_RENDERER: method() and method_run()

namespace {

void mv_frame() {
    double elapsed = mv::elapsed();
    uint32_t vo = 0, zo = 0;
    if (!mv::enabled() || !mv::camera(vo, zo)) return;
    Surface* vel = nullptr;
    Surface* z = nullptr;
    for (Surface* s : surfaces_at(vo)) {
        if (!s->depth() && !s->main && format_bytes(s->format) == 4 && (!vel || s->generation > vel->generation)) vel = s;
    }
    for (Surface* s : surfaces_at(zo)) {
        if (s->format == VK_FORMAT_D24_UNORM_S8_UINT && !s->main && (!z || s->generation > z->generation)) z = s;
    }
    if (!vel || !z) return;
    static Surface* last_vel = nullptr;
    static Surface* last_z = nullptr;
    if (vel != last_vel || z != last_z) {
        LOG_INFO("mv", "inputs: velocity 0x%x %ux%u fmt %d, depth 0x%x %ux%u (%zu/%zu candidates)", vel->offset, vel->width, vel->height, int(vel->format), z->offset, z->width, z->height, surfaces_at(vo).size(), surfaces_at(zo).size());
        last_vel = vel;
        last_z = z;
    }
    transition(vel, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    transition(z, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    end_pass();
    int ran = mv::run(frame_cmd(), vel->view, depth_view(z), z->iw, z->ih, elapsed);
    if (ran == 2) g_mv_hudless = mv::dump_base(elapsed) + "_hudless.ppm";
    if (ran && dlssg::active()) {
        transition(z, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkImageLayout ml;
        VkImage mvi = mv::output(ml);
        dlssg::capture_inputs(frame_cmd(), mvi, ml, z->image, z->layout, z->iw, z->ih, mv::camera_consts());
    }
    if (ran && dlssnr::active()) {
        transition(z, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkImageLayout ml;
        VkImage mvi = mv::output(ml);
        dlssnr::capture_inputs(frame_cmd(), mvi, ml, z->image, z->layout, z->iw, z->ih);
    }
}

bool display_target(uint32_t offset) {
    for (uint32_t id = 0; id < 8; id++) {
        uint32_t o, p, w, h;
        if (display_buffer(id, o, p, w, h) && o == offset) return true;
    }
    return false;
}

void mv_draw(const gpu::SmallVector<Surface*, 4>& colors, uint32_t w, uint32_t h, uint64_t fp_hash, uint64_t vp_hash, uint32_t verts) {
    if (colors.empty() || !display_target(colors[0]->offset)) return;
    static int hud_log = std::getenv("GOWA_HUD_LOG") ? std::atoi(std::getenv("GOWA_HUD_LOG")) : 0;
    static uint32_t hud_draw = 0;
    if (!g_mv_done) hud_draw = 0;
    static const double hud_from = std::getenv("GOWA_HUD_LOG_FROM") ? std::atof(std::getenv("GOWA_HUD_LOG_FROM")) : 0.0;
    if (hud_log > 0 && mv::elapsed() >= hud_from) {
        LOG_INFO("hud", "display draw %u fp %016llx vp %016llx verts %u blend %u/0x%x/0x%x depth %u/%u", hud_draw, static_cast<unsigned long long>(fp_hash), static_cast<unsigned long long>(vp_hash), verts, R(BLEND_ENABLE),
                 R(BLEND_SFACTOR), R(BLEND_DFACTOR), R(DEPTH_TEST_ENABLE), R(DEPTH_MASK));
        if (hud_draw == 0) hud_log--;
    }
    hud_draw++;
    if (!g_mv_done) {
        g_mv_done = true;
        mv_frame();
        return;
    }
    if (dlssnr::pending()) {
        end_pass();
        transition(colors[0], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        dlssnr::evaluate(frame_cmd(), colors[0]->image, colors[0]->layout, std::min(colors[0]->iw, uint32_t(w * colors[0]->scale + 0.5f)), std::min(colors[0]->ih, uint32_t(h * colors[0]->scale + 0.5f)));
    }
    if (dlssg::hudless_pending()) {
        VkImage ni;
        VkImageLayout nl;
        uint32_t nw, nh;
        if (dlssnr::output(ni, nl, nw, nh)) {
            dlssg::capture_hudless(frame_cmd(), ni, nl, nw, nh);
        } else {
            transition(colors[0], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            dlssg::capture_hudless(frame_cmd(), colors[0]->image, colors[0]->layout, std::min(colors[0]->iw, uint32_t(w * colors[0]->scale + 0.5f)), std::min(colors[0]->ih, uint32_t(h * colors[0]->scale + 0.5f)));
        }
    }
    if (!g_mv_hudless.empty()) {
        end_pass();
        schedule_snapshot(colors[0], w, h, g_mv_hudless);
        g_mv_hudless.clear();
    }
}

}

bool present(uint32_t buffer_id) {
    /* Not "only when Vulkan is up": the wgpu backend presents the frame on a
     * host that has no Vulkan, and this early return is why the first decoded
     * draw reached the mirror and then never reached the screen. */
    if (!enabled() && !wgpu::device_ready()) return false;
    /* The WebGPU mirror's frame ends here, with the Vulkan frame: submitting
     * and reading back per present is what makes the two images the SAME
     * moment of the SAME run rather than two runs that happen to look alike.
     * The capture path is what writes the comparison image. */
    if (wgpu::enabled()) {
        /* Close the frame once, here: presentation and capture then read the
         * SAME submitted frame instead of two different moments. */
        wgpu::present_frame();
        wgpu::pipeplan_tick();
        static const long every_w = std::getenv("PS3BASE_WGPU_DUMP")
                                          ? std::atol(std::getenv("PS3BASE_WGPU_DUMP"))
                                          : 0;
        static std::atomic<uint64_t> seq_w{0};
        const uint64_t kw = seq_w.fetch_add(1, std::memory_order_relaxed);
        if (every_w > 0 && (kw % static_cast<uint64_t>(every_w)) == 0) {
            const char* dir = std::getenv("PS3BASE_WGPU_DIR");
            const std::string base = dir ? dir : "frames";
            std::error_code ec;
            std::filesystem::create_directories(base, ec);
            char nm[512];
            std::snprintf(nm, sizeof nm, "%s/wgpu_%06llu.ppm", base.c_str(),
                          static_cast<unsigned long long>(kw));
            if (wgpu::capture_ppm(nm, 0, 0)) LOG_INFO("wgpu", "captured %s", nm);
            else LOG_WARN("wgpu", "capture failed at present %llu", static_cast<unsigned long long>(kw));
        }
    }
    end_pass();
    {
        static const long every = std::getenv("PS3BASE_DUMP_FRAMES")
                                      ? std::atol(std::getenv("PS3BASE_DUMP_FRAMES"))
                                      : 0;
        static std::atomic<uint64_t> seq{0};
        const uint64_t k = seq.fetch_add(1, std::memory_order_relaxed);
        /* The picture lives in the GPU surface, not in the guest display
         * buffer, which stays black because nothing writes it back. Dump the
         * main surface: it is what the swapchain receives. */
        if (every > 0 && (k % static_cast<uint64_t>(every)) == 0) {
            schedule_dumps();
            /* Also dump the buffer being presented: the surface series can be
             * empty at the sampled frame while the presented image is not. */
            uint32_t off = 0, pit = 0, w = 0, h = 0;
            if (display_buffer(buffer_id, off, pit, w, h) && w && h) {
                char nm[128];
                std::snprintf(nm, sizeof nm, "%s/presented_%06llu.ppm", 
                              std::getenv("PS3BASE_FRAME_DIR") ? std::getenv("PS3BASE_FRAME_DIR") : "frames",
                              (unsigned long long)k);
                RingAlloc a;
                if (ring_alloc(uint64_t(w) * h * 4, 16, a)) {
                    const uint32_t base = vm::region_bases().video + off;
                    if (vm::range_mapped(base, uint64_t(pit) * h)) {
                        for (uint32_t y = 0; y < h; y++) {
                            for (uint32_t x = 0; x < w; x++) {
                                uint32_t v; std::memcpy(&v, vm::ptr(base + y * pit + x * 4), 4);
                                v = __builtin_bswap32(v);
                                std::memcpy(a.ptr + (uint64_t(y) * w + x) * 4, &v, 4);
                            }
                        }
                        g_dumps.push_back({a.ptr, 0, w, h, VK_FORMAT_R8G8B8A8_UNORM, false, nm});
                    }
                }
            }
        }
    }
    schedule_writebacks();
    /* PS3BASE_SCENE_DUMP_FROM=<sec> PS3BASE_SCENE_DUMP_EVERY=<flips>: write a
     * NEW timestamped file per sampled flip of the scene surface, instead of
     * the fixed-name surface_local_*.ppm that schedule_dumps rewrites in place
     * (a watcher copying that file races the rewrite and can grab stale or
     * torn frames). Env-gated diagnostic only; names carry flip + uptime so
     * every file is a distinct, dated frame. */
    {
        static const double sd_from = [] { const char* e = std::getenv("PS3BASE_SCENE_DUMP_FROM"); return e ? std::atof(e) : -1.0; }();
        static const uint64_t sd_every = [] { const char* e = std::getenv("PS3BASE_SCENE_DUMP_EVERY"); return e ? std::strtoull(e, nullptr, 0) : 0; }();
        if (sd_from >= 0.0 && sd_every > 0) {
            static std::atomic<uint64_t> sd_seq{0};
            const uint64_t fk = sd_seq.fetch_add(1, std::memory_order_relaxed) + 1;
            const double now_sd = logging::uptime();
            if (now_sd >= sd_from && (fk % sd_every) == 0) {
                static const uint32_t sd_want = [] { const char* e = std::getenv("PS3BASE_SCENE_DUMP_OFF"); return e ? static_cast<uint32_t>(std::strtoul(e, nullptr, 0)) : 0x800000u; }();
                static const std::string sd_dir = [] { const char* e = std::getenv("PS3BASE_SCENE_DUMP_DIR"); return e ? std::string(e) : std::string("/tmp/scenedump"); }();
                for (auto& [key, sp] : g_surfaces) {
                    if (sp->offset == sd_want && !sp->depth()) {
                        std::error_code ec; std::filesystem::create_directories(sd_dir, ec);
                        char nm[256];
                        std::snprintf(nm, sizeof nm, "%s/scene_f%06llu_t%07.1f.ppm", sd_dir.c_str(), (unsigned long long)fk, now_sd);
                        schedule_snapshot(sp.get(), sp->width, sp->height, nm);
                        break;
                    }
                }
            }
        }
    }
    static uint64_t presents = 0;
    static const double slow_ms = std::getenv("GOWA_SLOW_FRAME_MS") ? std::atof(std::getenv("GOWA_SLOW_FRAME_MS")) : 0.0;
    static FILE* frames_out = [] {
        FILE* f = session::open("frames.bin");
        if (f) {
            const char magic[8] = {'G', 'F', 'R', 'M', '1', 0, 0, 0};
            std::fwrite(magic, 1, 8, f);
        }
        return f;
    }();
    if (slow_ms > 0.0 || frames_out) {
        static uint64_t last = 0;
        Stats& prev = g_slow_prev;
        uint64_t now = ticks();
        double ms = 1000.0 / tick_hz();
        if (frames_out && last) {
            const Stats& s = g_stats;
            struct {
                double t;
                float gap, draw, tex, vertices, indices, bind, record, copy, complete, present, fence, gpu;
                uint32_t draws, skipped, uploads, upload_kb, pipelines, copies;
            } rec{logging::uptime(),
                  float(double(now - last) * ms),
                  float(double(s.draw_ticks - prev.draw_ticks) * ms),
                  float(double(s.tex_ticks - prev.tex_ticks) * ms),
                  float(double(s.phase[3] - prev.phase[3]) * ms),
                  float(double(s.phase[1] - prev.phase[1]) * ms),
                  float(double(s.phase[7] - prev.phase[7]) * ms),
                  float(double(s.phase[6] - prev.phase[6]) * ms),
                  float(double(s.copy_ticks - prev.copy_ticks) * ms),
                  float(double(s.complete_ticks - prev.complete_ticks) * ms),
                  float(double(s.present_ticks - prev.present_ticks) * ms),
                  float(last_fence_wait_ms()),
                  float(last_gpu_ms()),
                  uint32_t(s.draws - prev.draws),
                  uint32_t(s.skipped - prev.skipped),
                  uint32_t(s.upload_frame - prev.upload_frame),
                  uint32_t((s.upload_bytes - prev.upload_bytes) >> 10),
                  uint32_t(s.pipelines - prev.pipelines),
                  uint32_t(s.copies - prev.copies)};
            std::fwrite(&rec, sizeof rec, 1, frames_out);
            static uint32_t n = 0;
            if (++n % 120 == 0) std::fflush(frames_out);
        }
        if (slow_ms > 0.0 && last && double(now - last) * ms >= slow_ms) {
            const Stats& s = g_stats;
            LOG_INFO("slowframe", "present gap %.1f ms: draw %.1f (tex %.1f, hash %.1f), present %.1f, fence %.1f, draws %llu, pipelines %llu, uploads %llu (%.1f MB), copies %llu",
                     double(now - last) * ms, double(s.draw_ticks - prev.draw_ticks) * ms, double(s.tex_ticks - prev.tex_ticks) * ms, double(s.hash_ticks - prev.hash_ticks) * ms,
                     double(s.present_ticks - prev.present_ticks) * ms, last_fence_wait_ms(), (unsigned long long)(s.draws - prev.draws), (unsigned long long)(s.pipelines - prev.pipelines),
                     (unsigned long long)(s.upload_frame - prev.upload_frame), double(s.upload_bytes - prev.upload_bytes) / 1048576.0, (unsigned long long)(s.copies - prev.copies));
        }
        last = now;
        prev = g_stats;
    }
    static uint64_t trace_frame = std::getenv("GOWA_TRACE_FRAME") ? std::strtoull(std::getenv("GOWA_TRACE_FRAME"), nullptr, 0) : 0;
    ++presents;
    if (g_trace) {
        LOG_INFO("rsx", "trace present buffer %u", buffer_id);
        if (!std::getenv("GOWA_TRACE_DUMP_DRAW")) schedule_dumps();
    }
    g_trace = trace_frame && presents == trace_frame;
    static const double trace_at = std::getenv("GOWA_TRACE_AT") ? std::atof(std::getenv("GOWA_TRACE_AT")) : 0.0;
    static const auto run_start = std::chrono::steady_clock::now();
    static const double trace_at2 = std::getenv("GOWA_TRACE_AT2") ? std::atof(std::getenv("GOWA_TRACE_AT2")) : 0.0;
    static bool traced_at = false, traced_at2 = false;
    double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - run_start).count();
    if (trace_at > 0.0 && !traced_at && elapsed >= trace_at) {
        traced_at = true;
        g_trace = true;
    } else if (trace_at2 > 0.0 && !traced_at2 && elapsed >= trace_at2) {
        traced_at2 = true;
        g_trace = true;
    }
    g_mv_done = false;
    if (g_trace) g_trace_serial++;
    if (g_trace) g_trace_draws = 0;
    if (presents % 60 == 0) {
        double ms = 1000.0 / tick_hz() / 60.0;
        LOG_INFO("rsx", "renderer per frame: draw %.2f ms (textures %.2f ms), present %.2f ms, frame complete %.2f ms, copy engine %.2f ms", g_stats.draw_ticks * ms, g_stats.tex_ticks * ms,
                 g_stats.present_ticks * ms, g_stats.complete_ticks * ms, g_stats.copy_ticks * ms);
        g_stats.complete_ticks = g_stats.copy_ticks = 0;
        LOG_INFO("rsx", "  phases: programs %.2f indices %.2f textures+ubo %.2f (bind %.2f) vertices %.2f misc %.2f pipeline %.2f record %.2f", g_stats.phase[0] * ms, g_stats.phase[1] * ms, g_stats.phase[2] * ms,
                 g_stats.phase[7] * ms, g_stats.phase[3] * ms, g_stats.phase[4] * ms, g_stats.phase[5] * ms, g_stats.phase[6] * ms);
        std::memset(g_stats.phase, 0, sizeof g_stats.phase);
        LOG_INFO("rsx", "  copies %.1f per frame (%.1f MB), redirects %.1f", g_stats.copies / 60.0, g_stats.copy_bytes / 60.0 / 1048576.0, g_stats.redirects / 60.0);
        g_stats.copies = g_stats.copy_bytes = g_stats.redirects = 0;
        LOG_INFO("rsx", "  texture hash %.1f per frame (%.1f MB, %.2f ms), unchanged by watch %.1f, uploads %.1f (%.1f MB)", g_stats.hash_count / 60.0, g_stats.hash_bytes / 60.0 / 1048576.0, g_stats.hash_ticks * ms,
                 g_stats.watch_skips / 60.0, g_stats.upload_frame / 60.0, g_stats.upload_bytes / 60.0 / 1048576.0);
        {
            LOG_INFO("rsx", "  vtxcache %.1f hits %.1f miss (hash %.3f ms, decode %.3f ms, copy %.3f ms) saved %.1f MB, %zu entries (%.1f MB)",
                     double(g_stats.vtx_hits) / 60.0, double(g_stats.vtx_miss) / 60.0,
                     g_stats.vtx_hash_ticks * ms, g_stats.vtx_dec_ticks * ms, g_stats.vtx_mem_ticks * ms,
                     double(g_stats.vtx_saved_bytes) / 60.0 / 1048576.0,
                     g_vtx_cache.size(), double(g_vtx_bytes) / 1048576.0);
            g_stats.vtx_hits = g_stats.vtx_miss = g_stats.vtx_decodes = 0;
            g_stats.vtx_hash_bytes = g_stats.vtx_hash_ticks = g_stats.vtx_dec_ticks = g_stats.vtx_mem_ticks = 0;
            g_stats.vtx_saved_bytes = 0;
        }
        g_stats.watch_skips = 0;
        LOG_INFO("rsx", "  nv3089 blits %.1f fast %.1f slow per frame", g_stats.blit_fast / 60.0, g_stats.blit_slow / 60.0);
        {
            /* Milestone 2 sizing: how many distinct state sets each frame issues,
             * and of which kind. Vulkan absorbed them silently; WebGPU must turn
             * every unseen combination into a pipeline. */
            static uint64_t last[8] = {};
            char buf[256] = {};
            size_t used = 0;
            uint64_t total = 0;
            for (int i = 0; i < 8; i++) {
                const uint64_t now = g_state_sets[i].load(std::memory_order_relaxed);
                const uint64_t d = now - last[i];
                total += d;
                last[i] = now;
                if (d) used += static_cast<size_t>(std::snprintf(buf + used, sizeof buf - used, " %s %.1f", kStateSetNames[i], d / 60.0));
            }
            LOG_INFO("rsx", "  state sets %.1f per frame:%s", total / 60.0, buf);
        }
        g_stats.blit_fast = g_stats.blit_slow = 0;
        static uint64_t last_faults = 0;
        uint64_t faults = vm::watch_faults();
        LOG_INFO("rsx", "  write watch faults %.1f per frame, stale repairs %llu, %s", (faults - last_faults) / 60.0, static_cast<unsigned long long>(vm::watch_stale_repairs()), vm::watch_top_pages().c_str());
        last_faults = faults;
        g_stats.hash_count = g_stats.hash_bytes = g_stats.hash_ticks = g_stats.upload_frame = g_stats.upload_bytes = 0;
        LOG_INFO("rsx", "  texture images: %.1f allocated, %.1f reused, %.1f freed per frame, %zu live", g_stats.image_allocs / 60.0, g_stats.pool_hits / 60.0, g_stats.textures_freed / 60.0, g_textures.size());
        {
            uint64_t tb = 0, sb = 0;
            for (auto& [k, t] : g_temps) tb += uint64_t(t->iw) * t->ih * 4;
            for (auto& [k, sp] : g_surfaces) sb += uint64_t(sp->iw) * sp->ih * 4;
            LOG_INFO("rsx", "  temps %zu (%.0f MB), surfaces %zu (%.0f MB), retired %zu", g_temps.size(), tb / 1048576.0, g_surfaces.size(), sb / 1048576.0, g_retired_surfaces.size());
        }
        g_stats.image_allocs = g_stats.pool_hits = g_stats.textures_freed = 0;
        g_stats.draw_ticks = g_stats.tex_ticks = g_stats.present_ticks = 0;
        g_slow_prev = g_stats;
    }
    if (presents % 300 == 0 && g_stats.pipelines != g_pipelines_saved) {
        g_pipelines_saved = g_stats.pipelines;
        save_pipeline_cache();
    }
    if (presents % 600 == 0) {
        std::string sk;
        for (auto [l, c] : g_skip_lines) sk += " " + std::to_string(l) + ":" + std::to_string(c);
        if (!sk.empty()) LOG_INFO("rsx", "skip reasons:%s", sk.c_str());
        if (std::getenv("PS3BASE_TEX_LOG")) tex_stats_dump();
    wgpu_report_once();
    LOG_INFO("rsx", "renderer: %llu draws, %llu skipped, %llu vertices, %llu pipelines, %llu uploads, %zu textures, %zu surfaces", (unsigned long long)g_stats.draws,
                 (unsigned long long)g_stats.skipped, (unsigned long long)g_stats.vertices, (unsigned long long)g_stats.pipelines, (unsigned long long)g_stats.uploads, g_textures.size(),
                 g_surfaces.size());
    }
    uint32_t offset, pitch, width, height;
    if (!display_buffer(buffer_id, offset, pitch, width, height)) return false;
    /* SSX manche 302: l ecran est noir a 190-225 s alors que le renderer
     * dessine 5 ms/frame et flippe buffer 2. Journaliser une fois par seconde
     * le buffer d affichage et les cibles de dessin courantes (color_targets)
     * pour voir si la scene est dessinee dans une autre surface / plus petite
     * que celle presentee. Diagnostic seul. */
    static double pd_last = -1.0;
    const bool pd = elapsed - pd_last >= 1.0;
    if (pd) {
        pd_last = elapsed;
        std::string tg;
        for (Surface* cs : color_targets()) {
            if (!cs) continue;
            char b[80];
            std::snprintf(b, sizeof b, " 0x%x:%ux%u", cs->offset, cs->width, cs->height);
            tg += b;
        }
        LOG_INFO("presentdiag", "sec=%.0f buf=%u disp off=0x%x pitch=%u %ux%u targets:%s", elapsed, buffer_id, offset, pitch, width, height, tg.c_str());
    }
    static const double snap_every = std::getenv("GOWA_SNAP_EVERY") ? std::atof(std::getenv("GOWA_SNAP_EVERY")) : 0.0;
    static const double snap_from = std::getenv("GOWA_SNAP_FROM") ? std::atof(std::getenv("GOWA_SNAP_FROM")) : 0.0;
    static const std::string snap_dir = std::getenv("GOWA_SNAP_DIR") ? std::getenv("GOWA_SNAP_DIR") : ".";
    static double next_snap = snap_from;
    static const char* show = std::getenv("GOWA_SHOW_SURFACE");
    if (show) {
        uint32_t want = static_cast<uint32_t>(std::strtoul(show, nullptr, 0));
        for (auto& [key, s] : g_surfaces) {
            if (s->offset == want && !s->depth()) {
                /* Snapshot under forced presentation too: without this the
                 * SHOW path presented the scene but never produced a
                 * presented-image capture (early return above the snap
                 * block), so window content stayed unprovable. */
                bool snap = snap_every > 0.0 && elapsed >= next_snap;
                if (snap) {
                    char name[64];
                    std::snprintf(name, sizeof name, "/snap_%07.1f.ppm", elapsed);
                    while (next_snap <= elapsed) next_snap += snap_every;
                    schedule_snapshot(s.get(), width, height, snap_dir + name);
                }
                present_image(s->image, s->layout, s->iw, s->ih);
                return true;
            }
        }
    }
    for (auto& [key, s] : g_surfaces) {
        if (s->offset == offset && !s->depth() && s->width >= width && s->height >= height) {
            bool snap = snap_every > 0.0 && elapsed >= next_snap;
            char name[64];
            std::snprintf(name, sizeof name, "/snap_%07.1f.ppm", elapsed);
            if (snap) while (next_snap <= elapsed) next_snap += snap_every;
            if (dlssnr::active()) {
                Surface* sp = s.get();
                uint32_t rw = std::min(sp->iw, up(width, sp->scale)), rh = std::min(sp->ih, up(height, sp->scale));
                if (dlssnr::pending()) {
                    end_pass();
                    transition(sp, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
                    dlssnr::evaluate(frame_cmd(), sp->image, sp->layout, rw, rh);
                }
                VkImage si, so;
                uint32_t sw, sh, sow, soh;
                if (snap && dlssnr::snapshot_images(frame_cmd(), si, sw, sh, so, sow, soh)) {
                    char nname[64];
                    std::snprintf(nname, sizeof nname, "/nrin_%07.1f.ppm", elapsed);
                    schedule_image_snapshot(si, sw, sh, snap_dir + nname);
                    std::snprintf(nname, sizeof nname, "/nrout_%07.1f.ppm", elapsed);
                    schedule_image_snapshot(so, sow, soh, snap_dir + nname);
                }
                VkImage ci;
                VkImageLayout* cl = nullptr;
                uint32_t cw, ch;
                transition(sp, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                if (dlssnr::compose(frame_cmd(), sp->view, sp->layout, rw, rh, ci, cl, cw, ch)) {
                    if (snap) {
                        schedule_image_snapshot(ci, cw, ch, snap_dir + name);
                        char hname[64];
                        std::snprintf(hname, sizeof hname, "/nrhud_%07.1f.ppm", elapsed);
                        schedule_image_snapshot(ci, cw, ch, snap_dir + hname);
                    }
                    uint64_t pt = ticks();
                    present_image(ci, *cl, cw, ch);
                    g_stats.present_ticks += ticks() - pt;
                    dlssnr::end_frame();
                    return true;
                }
            }
            if (snap) schedule_snapshot(s.get(), width, height, snap_dir + name);
            if (pd) LOG_INFO("presentdiag", "match off=0x%x surf=%ux%u iw=%u ih=%u scale=%.2f", s->offset, s->width, s->height, s->iw, s->ih, s->scale);
            uint64_t pt = ticks();
            present_image(s->image, s->layout, std::min(s->iw, up(width, s->scale)), std::min(s->ih, up(height, s->scale)));
            g_stats.present_ticks += ticks() - pt;
            dlssnr::end_frame();
            return true;
        }
    }
    if (pd) LOG_INFO("presentdiag", "no-match disp off=0x%x %ux%u", offset, width, height);
    return false;
}

}
