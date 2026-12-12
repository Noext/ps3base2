/* A WebGPU path that runs ALONGSIDE the Vulkan renderer, not instead of it.
 *
 * Why alongside: the Vulkan path is the reference the WebGPU path has to be
 * judged against. Replacing it would leave nothing to compare with, and every
 * measurement below needs the two images of the SAME frame.
 *
 * How the mirror works. The renderer already has, at every draw, everything a
 * WebGPU backend needs and in CPU-visible form:
 *   - the vertex data, decoded into a host ring (rsx_renderer.cpp vdata[]);
 *   - the index list, decoded into a host ring (idx_out);
 *   - the four uniform blocks, built on the host (vs, lits, fs, vp constants);
 *   - the decoded texture pixels, in a host staging ring before they are copied
 *     into a VkImage.
 * So this backend does not re-run any RSX decoding: it consumes the values the
 * Vulkan path has already produced and replays them to wgpu. That is what makes
 * the comparison meaningful -- any pixel difference comes from the two GPU APIs,
 * not from two different front ends.
 *
 * Shaders are the renderer's own SPIR-V, passed through unchanged. wgpu-native
 * compiles GLSL/SPIR-V with naga at shader-module creation, so there is no WGSL
 * generator here and no second shader pipeline to keep in sync.
 *
 * Two constraints found by measurement, both of which the shader side must meet
 * before a module is accepted (see docs/explore/H2/RESULTS.md):
 *   - SPIR-V must target 1.5, not 1.6: 1.6 encodes `discard` as
 *     OpTerminateInvocation, which naga rejects ("unsupported instruction").
 *     1.5 emits OpKill, which it accepts.
 *   - samplers must be separate texture + sampler bindings: a combined
 *     sampler2D becomes one OpTypeSampledImage variable, which naga rejects
 *     ("invalid id"). The decompiler is changed to emit the split form.
 */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace gpu {
namespace wgpu {

/* Enabled by PS3BASE_WGPU=1. Off by default so the Vulkan path is unaffected:
 * a build with this module linked but the variable unset behaves exactly as
 * before. */
bool enabled();

/* The host wants the next finished frame: the capture happens on the frame
 * boundary (present_frame), not on the host thread, because the host cannot read
 * this device from its own thread and a readback on every flip would slow the
 * thread that feeds the game. */
void request_frame();

/* True once the wgpu device exists. The rsx decoder keeps running when only
 * this is true: on a host without Vulkan the wgpu backend is the only renderer,
 * so gating the whole method stream on the Vulkan presenter left it with no
 * draws at all. */
bool device_ready();

/* The host's SwapChainPanel (ISwapChainPanelNative*), handed over before init.
 * Kept as void* so this header needs no WinRT or Windows headers. This is the
 * only way the backend learns about a panel: relying on a PS3BASE_UWP define
 * put the surface code in the wrong translation unit (it is compiled into the
 * object library, not the DLL target) and no surface was ever created. */
void set_panel(void* panel_native);

/* Bring the device up. Returns false and logs why on failure; a failure is not
 * fatal to the Vulkan path. */
bool init(uint32_t width, uint32_t height);

/* The per-draw inputs, all of them already decoded by the Vulkan path. A null
 * span means the draw does not carry that input. */
struct DrawInputs {
    /* Vertex streams, one per attribute slot: float4 per vertex. */
    const float* vertex[16] = {};
    /* Which slots the shader declares. A declared slot with no data is a real
     * state (the edge-compute path hands its stream to the GPU), and WebGPU
     * rejects a draw that does not bind it, so the mask is needed. */
    uint32_t vertex_inputs = 0;
    uint32_t vertex_count = 0;
    /* Index list, already expanded and biased to vmin. */
    const uint32_t* indices = nullptr;
    uint32_t index_count = 0;
    int32_t base_vertex = 0;

    /* Uniform blocks, matching the Vulkan descriptor layout at bindings 0..3. */
    const void* uniform[4] = {};
    uint32_t uniform_size[4] = {};

    /* Textures, one per sampler unit. Only the units set in `texture_mask` are
     * read. `pixels` is the decoded RGBA8 image, `width` x `height`. */
    struct Texture {
        const uint8_t* pixels = nullptr;
        uint32_t width = 0;
        uint32_t height = 0;
        /* 0.8.211.0: ancien mip_levels retire (jamais lu; le nombre de niveaux reel est mip_count + mips[]). */
        /* The DECODED format, as the VkFormat the Vulkan path created its image
         * with, and the bytes the decoder really writes per texel (1, 2, 4, 8 or
         * 16). Assuming four made the backend read past the end of host_pixels
         * and SIGSEGV inside upload_texture. */
        int vk_format = 0;
        uint32_t bytes_per_texel = 4;
        /* The REAL length of the decoded buffer, in bytes. Every read below is
         * bounded by it, because width * height * bytes_per_texel is not the
         * length for a block-compressed format: BC1/BC3 store a 4x4 texel block
         * in 8 or 16 bytes, so a 1024x1024 image is 512 KiB while the product
         * says 8 MiB. Walking that product sampled a hash 16 times past the end
         * of the vector and killed the RSX FIFO thread 17 s into the run (the
         * faulting instruction was the hash's byte load, measured under Wine on
         * the same build). 0 means "length unknown" and leaves the old
         * behaviour in place. */
        uint64_t bytes = 0;
        /* Hash de contenu source calcule par le renderer (fast_hash sur les
         * octets guest, tex->hash) au moment du decode. 0 = non fourni:
         * upload_texture retombe sur son hash echantillonne des octets
         * decode. Sert de composante de cle de cache a la place du re-hash
         * par draw (meme contenu decode => meme hash source). */
        uint64_t content_hash = 0;
        /* True when the Vulkan image is an sRGB format: WebGPU linearises on
         * sample only for an *Srgb texture format, so this cannot be ignored. */
        /* 0.8.211.0: ancien srgb retire (jamais lu; voir PS3BASE_WGPU_TEX_SRGB backend). */
        /* The component remap the Vulkan path applies in its IMAGE VIEW
         * (VkComponentMapping, r/g/b/a, each a VkComponentSwizzle). wgpu-native
         * v29 has no texture-component-swizzle feature (no such symbol in the
         * library), so the only way to reproduce it is to apply it while the
         * texels are converted on the host. Ignoring it was worth 17.4% of
         * pixels at more than 8 levels of error. */
        int mapping[4] = {0, 1, 2, 3};
        /* The SAMPLER this draw binds to the unit. One dummy sampler everywhere
         * discarded the whole derivation -- every unit sampled Nearest /
         * ClampToEdge at mip 0 -- and the mirror produced 38 distinct colours
         * where the Vulkan path produced 1279 on the same frame.
         *
         * These are the RAW RSX registers the Vulkan path's sampler_slow()
         * derives from, not a pre-digested WebGPU state: the RSX -> WebGPU table
         * stays in this backend (beside wgpu_map) and there is exactly one place
         * that turns registers into a sampler object. Passing a VkSampler across
         * would be meaningless, and re-deriving from a converted enum would lose
         * the wrap codes.
         *
         *   filter   TEXTURE_FILTER: mag in bits 24..26, min in 16..18,
         *            LOD bias in the low 13 bits (signed)
         *   address  TEXTURE_ADDRESS: U in 0..3, V in 8..11, W in 16..19,
         *            shadow compare fn in 28..30
         *   control0 max LOD in 7..18, min LOD in 19..30, anisotropy in 4..6
         *   levels   the texture's decoded mip count (clamps min/max LOD)
         *   shadow   the fragment program samples this unit as a depth compare */
        /* One mip level of the DECODED image. The renderer's decoder writes the
         * whole chain into one buffer, level by level, each region at its own
         * byte offset -- the same offsets Vulkan uses for its
         * vkCmdCopyBufferToImage calls. Without them the mirror uploaded level 0
         * only, and a sampler that asks for mip 10 (which the RSX registers do:
         * c0 0x80060000 -> max LOD 10) sampled a 1x1 texture stretched over the
         * whole quad. */
        struct MipRegion {
            uint32_t level = 0;
            uint64_t offset = 0;   /* bytes into the decoded buffer */
            uint32_t width = 0;
            uint32_t height = 0;
        };
        MipRegion mips[16] = {};
        uint32_t mip_count = 0;
        /* Per-row padding the decoder writes, if any; 0 = tightly packed. */
        /* 0.8.211.0: ancien mip_pitch retire (jamais lu ni rempli). */

        struct RsxSampler {
            uint32_t address = 0;
            uint32_t control0 = 0;
            uint32_t filter = 0;
            uint32_t levels = 1;
            bool shadow = false;
        } sampler;
    } texture[16];
    uint32_t texture_mask = 0;
    /* Units the FRAGMENT PROGRAM actually samples (fp->textures). Logged only:
     * the mask the game set can be smaller, and every unit the shader reads but
     * the draw did not set is bound to the magenta dummy -- measured need, the
     * world came out uniformly magenta with no stand-in in use. */
    uint32_t fp_texture_mask = 0;
    /* 0.8.209.0: ancien champ texture_scale retire. Il etait rempli a
     * chaque draw mais jamais lu par le backend (remplissage retire en
     * 0.8.208); les echelles texture voyagent dans fs.texscale du bloc
     * FragmentState (binding 3). */

    /* Pipeline state, already reduced by the Vulkan path's PipelineKey. */
    uint32_t color_format = 0;   /* WGPUTextureFormat */
    uint32_t depth_format = 0;   /* WGPUTextureFormat, 0 when the pass has none */
    uint32_t topology = 0;       /* 0 point, 1 line, 2 triangle list */
    bool depth_test = false;
    bool depth_write = false;
    uint32_t depth_compare = 0;  /* WGPUCompareFunction */
    /* 0.8.254.0: polygon offset RSX (POLY_OFFSET_FILL/BIAS/SCALE), la meme
     * valeur que le vkCmdSetDepthBias du chemin Vulkan. WebGPU le bake dans
     * le pipeline ; sans lui, les quads d'ombre coplanaires au sol passent le
     * depth test sur les objets proches (l'ombre traverse le poteau). */
    int32_t depth_bias = 0;      /* unites entieres du format de profondeur */
    float depth_bias_slope = 0.0f;
    /* 0.8.282.0: surface zeta RSX utilisee par le draw (offset guest). La cle
     * de cible du mirror ne la contient pas : deux draws de meme cible couleur
     * mais de zeta differents partagent la meme image depth. Journal + sonde. */
    uint32_t zeta_offset = 0;
    bool zeta_main = false;
    uint32_t blend_enable = 0;
    uint32_t sfactor = 0, dfactor = 0, equation = 0;  /* WGPUBlendFactor/Op */
    /* The ALPHA factors are separate in WebGPU and are derived from the upper
     * 16 bits of the RSX registers. Passing those bits through as if they were
     * WebGPU enumerants is the same trap as the color ones: the numbers are
     * Vulkan's. The renderer converts them with the same table. */
    uint32_t sfactor_alpha = 0, dfactor_alpha = 0;
    /* The ALPHA blend operation is the upper half of the RSX equation register,
     * separate from the colour one exactly as the factors are. */
    uint32_t equation_alpha = 0;
    uint32_t write_mask = 0xF;
    /* The RSX blend constant (BLEND_COLOR), as the four floats the Vulkan path
     * passes to vkCmdSetBlendConstants. The mirror had no way to set it, so a
     * draw using CONSTANT_COLOR / CONSTANT_ALPHA blended against a default of
     * (0,0,0,0) with no error and no log line. */
    float blend_constant[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    uint32_t cull = 0;           /* WGPUCullMode */
    bool front_face_cw = false;
    /* 0.8.210.0: anciens champs stencil retires (jamais remplis ni lus). */
    /* Le stencil du miroir vient des desc d attachement du backend;
     * celui de Vulkan de STENCIL_TEST_ENABLE cote renderer. */

    /* Shader identity: the SPIR-V the Vulkan path compiled for this draw. */
    const uint32_t* vs_spirv = nullptr;
    size_t vs_words = 0;
    const uint32_t* fs_spirv = nullptr;
    size_t fs_words = 0;
    uint64_t vp_hash = 0, fp_hash = 0;

    /* The render target the pass draws into, then the viewport and scissor
     * WITHIN it. The target is a property of the frame, not of the draw, but it
     * is passed here because the renderer only knows its size at draw time. */
    uint32_t target_width = 0;
    uint32_t target_height = 0;
    /* Guest offset of the colour target this pass draws into (0 = unknown).
     * The mirror keys its cached target textures by this address so a draw
     * sampling a render target can bind the GPU texture directly instead of
     * the magenta dummy. */
    uint32_t target_offset = 0;
    /* Localisation of the target surface (Surface::main): the same guest
     * offset in local and main memory are different surfaces. */
    bool target_main = false;
    /* Per-unit guest offset of the texture the sampler points at. Same use:
     * a unit whose texture IS a render target is resolved on the GPU. */
    uint32_t texture_offset[16] = {};
    /* Per-unit localisation of that texture (format bits 0..1 decoded). */
    bool texture_main[16] = {};
    float viewport[4] = {0, 0, 0, 0};
    int32_t scissor[4] = {0, 0, 0, 0};
};

/* Replay one draw. No-op when not enabled. */
void draw(const DrawInputs& in);

/* Clear the named guest surface's mirror target (creating/switching to it
 * first). `color` is RGBA in 0..1. Width/height/formats are the surface's;
 * offset 0 keeps the current target (legacy callers). */
void clear(uint32_t mask, const float color[4], float depth, uint32_t stencil,
           uint32_t target_offset = 0, bool target_main = false,
           uint32_t width = 0, uint32_t height = 0,
           uint32_t color_format = 0, uint32_t depth_format = 0,
           /* 0.8.284.0: zeta RSX du clear (offset guest, 0xFFFFFFFF = aucun).
            * Sans lui, un clear sur le 2e zeta effacait la profondeur de la
            * scene dans l image partagee et les ombres passaient devant. */
           uint32_t zeta_offset = 0xFFFFFFFFu, bool zeta_main = false);

/* Read the current colour target back as RGBA8 and write it as a PPM. Returns
 * false on failure. This is what the comparison is computed from. */
/* End the frame: submit what the encoder holds, then, when a surface exists,
 * copy the target into the swapchain image and present. Called once per
 * present, before any capture, so a dumped image and a presented one are the
 * same frame. Without it the mirror's encoder only ever finished on a capture,
 * which is why the backend did not submit anything when nothing was dumped. */
void present_frame();
/* Writes shader_cache/wgpu-pipeplan.bin at the frame boundary when it is dirty.
 * No device call: the console kills the process, so a destructor-time save
 * never happens. */
void pipeplan_tick();

bool capture_ppm(const std::string& path, uint32_t width, uint32_t height);

/* Read the mirror's colour target back as RGBA8 for someone else to display.
 * This is the hand-over point for a host that owns the swapchain itself: the
 * runtime renders offscreen (proven) and the host shows what it produced.
 * Costs a GPU readback, so call it at the display rate, not per draw. */
bool read_frame(std::vector<uint8_t>& rgba, uint32_t& width, uint32_t& height);

/* Called on the GAME thread: read the target and keep the latest frame for a host. */
void capture_frame_for_host();
bool latest_frame(std::vector<uint8_t>& out, uint32_t& w, uint32_t& h);

void shutdown();

/* Vulkan -> WebGPU value conversion for the handful of values the mirror
 * passes across. Each takes the Vulkan enum the renderer already computed, so the
 * mirror never re-derives state from RSX registers: if it did, a difference would
 * be a front-end bug rather than an API difference, which is the opposite of what
 * this backend is for. A value with no WebGPU counterpart returns the Undefined
 * member of its enum; the backend treats that as "keep current state". */
uint32_t format_for(int vk_format);
uint32_t compare_for(int vk_compare_op);
uint32_t blend_for(int vk_blend_factor);
uint32_t equation_for(int vk_blend_op);
uint32_t cull_for(int vk_cull_flags);
/* Diagnostics, printed by the process at exit: pipelines built, draws replayed,
 * textures uploaded, and the first WebGPU error seen (empty when none). */
struct Stats {
    uint64_t draws = 0;
    uint64_t pipelines = 0;
    uint64_t textures = 0;
    uint64_t upload_bytes = 0;
    uint64_t skipped = 0;
    std::string first_error;
};
Stats stats();

/* Banc perf-draws : snapshot des compteurs deja accumules par le backend
 * (sondes internes gatees PS3BASE_LEDGER_PROBE / PS3BASE_CALL_COUNTERS).
 * Lecture seule, aucun effet sur le rendu. */
struct Counters {
    uint64_t t_draw_us = 0, t_present_us = 0, t_fence_us = 0, n_timed_frames = 0;
    uint64_t t_bind_for_us = 0, t_poll_us = 0;
    uint64_t t_bf_uniform_us = 0, t_bf_units_us = 0, t_bf_upload_us = 0, t_bf_cachekey_us = 0, t_bf_set_us = 0;
    uint64_t n_bf_hits = 0, n_bf_miss = 0, n_bf_upload_calls = 0;
    uint64_t t_pre_t0_us = 0, t_resize_us = 0, n_resize = 0;
    uint64_t lg_pre_us = 0, lg_prof_us = 0, lg_tail_us = 0, lg_post_us = 0, lg_n = 0, lg_chunk_us = 0;
    uint64_t t_chunk_draw_us = 0, n_chunk_draw = 0;
    uint64_t t_bg_create_us = 0, t_bg_set_us = 0, t_bg_poll_us = 0, t_bg_scope_us = 0;
    uint64_t c_wbuf = 0, c_wtex = 0, c_bgcrea = 0, c_texcrea = 0, c_viewcrea = 0, c_bufcrea = 0, c_samplercrea = 0, c_submit = 0, c_poll = 0, c_enccrea = 0, c_passcrea = 0;
    uint64_t g_frame_no = 0, g_draw_count = 0;
    uint64_t n_ring_retired_unsubmitted = 0;
    uint64_t stats_draws = 0, stats_pipelines = 0, stats_textures = 0, stats_upload_bytes = 0, stats_skipped = 0;
    std::string first_error;
};
Counters counters_snapshot();
/* Banc perf-chunks : attente de fence explicite (mesure du temps d'image
 * bout-en-bout). Hors du chemin de production. Retourne l'attente en us. */
uint64_t bench_wait_gpu_us();
/* Banc perf-chunks : change la politique de decoupage entre deux trames (A/B
 * dans un meme processus). Mesure seule. */
void bench_set_chunk(uint64_t draws, uint64_t bytes, uint64_t us);

}
}
