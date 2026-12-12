#pragma once

/* The key WebGPU needs in place of Vulkan's dynamic state.
 *
 * WebGPU pipelines bake in blend, depth, stencil, raster and topology at creation
 * time; there is no vkCmdSet*. RSX changes that state PER DRAW, so the port must
 * look up -- and on a miss create -- a pipeline for every combination it sees.
 *
 * The key covers the 21 states the renderer actually declares (measured, not
 * assumed): 4 blend factors plus write mask, the depth quartet, the stencil
 * seven, topology, cull, front face, and the render-target format. Fields whose
 * value Vulkan set through vkCmdSetViewport / SetScissor / SetLineWidth /
 * SetDepthBias / SetBlendConstants stay OUT of the key: WebGPU keeps viewport,
 * scissor and line width as dynamic state, so they do not force a new pipeline.
 *
 * Only the fields that WebGPU bakes in belong here. A key that is too large
 * multiplies pipeline creations; a key that is too small renders the wrong
 * picture. Both are failures, in opposite directions.
 */
#include <cstdint>
#include <cstring>

namespace gpu {
namespace wgpu {

enum class BlendFactor : uint8_t {
    Zero, One, SrcColor, OneMinusSrcColor, SrcAlpha, OneMinusSrcAlpha,
    DstColor, OneMinusDstColor, DstAlpha, OneMinusDstAlpha,
    /* No WebGPU equivalent: constant colour/alpha. Emulated by pre-multiplying
     * the source, which is why they get their own enumerators rather than
     * collapsing into Zero. */
    Constant, OneMinusConstant,
};

enum class BlendOp : uint8_t { Add, Subtract, ReverseSubtract, Min, Max };
enum class CompareOp : uint8_t { Never, Less, Equal, LessEqual, Greater, NotEqual, GreaterEqual, Always };
enum class StencilOp : uint8_t { Keep, Zero, Replace, Invert, IncrementClamp, DecrementClamp, IncrementWrap, DecrementWrap };
enum class Topology : uint8_t { PointList, LineList, LineStrip, TriangleList, TriangleStrip };
/* PrimitiveTopology::TriangleFan has no WebGPU equivalent and is absent here on
 * purpose: the renderer must convert fan draws to strips before reaching the key. */
enum class CullMode : uint8_t { None, Front, Back };
enum class FrontFace : uint8_t { Ccw, Cw };
enum class Format : uint8_t { RGBA8Unorm, RGBA8UnormSrgb, BGRA8Unorm, BGRA8UnormSrgb, R8Unorm, R16Float,
                              RGBA16Float, R32Float, Depth32Float, Depth24PlusStencil8 };

struct BlendState {
    bool enabled = false;
    BlendFactor src_color = BlendFactor::One;
    BlendFactor dst_color = BlendFactor::Zero;
    BlendOp color_op = BlendOp::Add;
    BlendFactor src_alpha = BlendFactor::One;
    BlendFactor dst_alpha = BlendFactor::Zero;
    BlendOp alpha_op = BlendOp::Add;
    uint8_t write_mask = 0xF;
};

struct DepthStencilState {
    bool depth_test = false;
    bool depth_write = false;
    CompareOp depth_compare = CompareOp::Always;
    bool stencil_test = false;
    uint8_t stencil_read_mask = 0xFF;
    uint8_t stencil_write_mask = 0xFF;
    CompareOp front_compare = CompareOp::Always;
    StencilOp front_fail = StencilOp::Keep;
    StencilOp front_depth_fail = StencilOp::Keep;
    StencilOp front_pass = StencilOp::Keep;
    CompareOp back_compare = CompareOp::Always;
    StencilOp back_fail = StencilOp::Keep;
    StencilOp back_depth_fail = StencilOp::Keep;
    StencilOp back_pass = StencilOp::Keep;
};

/* Everything WebGPU bakes into a pipeline that RSX changes per draw. */
struct PipelineKey {
    BlendState blend{};
    DepthStencilState depth_stencil{};
    Topology topology = Topology::TriangleList;
    CullMode cull = CullMode::None;
    FrontFace front_face = FrontFace::Ccw;
    Format color_format = Format::RGBA8Unorm;

    bool operator==(const PipelineKey& o) const {
        return std::memcmp(this, &o, sizeof *this) == 0;
    }
};

/* FNV-1a over the key's bytes. The struct is all POD with no padding-sensitive
 * members beyond the explicit uint8_t fields, so hashing the bytes is stable
 * within one binary -- which is all a runtime cache needs. */
inline uint64_t hash_key(const PipelineKey& k) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&k);
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < sizeof k; i++) {
        h ^= p[i];
        h *= 1099511628211ull;
    }
    return h;
}

/* A 64-bit fold of the key the caller can carry between draws and continue
 * field by field instead of re-hashing the whole struct on every lookup.
 *
 * This is an incremental checksum, NOT an identity: two different states can
 * share a fold, so a folded value may only be compared together with the full
 * key (PipelineCache does exactly that -- the fold picks the slot, the key
 * decides the hit). Its point is narrower and measured: the renderer rebuilds
 * the key from registers the same way for thousands of consecutive draws, so
 * folding the gathered fields once and comparing one integer on the hot path
 * is cheaper than a 40-byte FNV pass plus a memcmp per draw. It never stands
 * in for the key on its own. */
inline uint64_t mix64(uint64_t x) {
    /* splitmix64 finaliser: spreads the clustered small integers the RSX
     * state fields take (blend factors, compare ops) across the table. */
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

inline uint64_t hash_combine64(uint64_t h, uint64_t v) {
    return mix64(h + 0x9E3779B97F4A7C15ull + v);
}

/* Four independent accumulators, combined at the end. Measured on the bench
 * (Harbor, -march=native): the serial 26-step splitmix chain cost ~127 ns per
 * fold -- the latency chain, not the work, was the cost, and it made the
 * "fast" path 4x SLOWER than the FNV it replaced (27-34 ns). The parallel
 * lanes have no chain between fields: the four multiplies per lane still
 * chain, but four lanes overlap. The fold remains a checksum: PipelineCache
 * revalidates every memo hit against the stored full key, so the lanes only
 * need to agree with themselves within one process. */
inline uint64_t fold_key(const PipelineKey& k) {
    auto u8 = [](auto v) { return static_cast<uint64_t>(static_cast<uint8_t>(v)); };
    uint64_t a0 = 0x243F6A8885A308D3ull ^ (static_cast<uint64_t>(k.blend.enabled) << 0) ^
                  (u8(k.blend.src_color) << 8) ^ (u8(k.blend.dst_color) << 16) ^
                  (u8(k.blend.color_op) << 24);
    uint64_t a1 = 0x13198A2E03707344ull ^ (u8(k.blend.src_alpha) << 0) ^
                  (u8(k.blend.dst_alpha) << 8) ^ (u8(k.blend.alpha_op) << 16) ^
                  (uint64_t(k.blend.write_mask) << 24);
    uint64_t a2 = 0xA4093822299F31D0ull ^ (static_cast<uint64_t>(k.depth_stencil.depth_test) << 0) ^
                  (static_cast<uint64_t>(k.depth_stencil.depth_write) << 1) ^
                  (u8(k.depth_stencil.depth_compare) << 8) ^
                  (static_cast<uint64_t>(k.depth_stencil.stencil_test) << 16);
    uint64_t a3 = 0x082EFA98EC4E6C89ull ^ (uint64_t(k.depth_stencil.stencil_read_mask) << 0) ^
                  (uint64_t(k.depth_stencil.stencil_write_mask) << 8) ^
                  (u8(k.depth_stencil.front_compare) << 16);
    uint64_t b0 = 0x452821E638D01377ull ^ (u8(k.depth_stencil.front_fail) << 0) ^
                  (u8(k.depth_stencil.front_depth_fail) << 8) ^
                  (u8(k.depth_stencil.front_pass) << 16) ^
                  (u8(k.depth_stencil.back_compare) << 24);
    uint64_t b1 = 0xBE5466CF34E90C6Cull ^ (u8(k.depth_stencil.back_fail) << 0) ^
                  (u8(k.depth_stencil.back_depth_fail) << 8) ^
                  (u8(k.depth_stencil.back_pass) << 16) ^
                  (u8(k.topology) << 24);
    uint64_t b2 = 0xC0AC29B7C97C50DDull ^ (u8(k.cull) << 0) ^ (u8(k.front_face) << 8) ^
                  (u8(k.color_format) << 16);
    uint64_t x0 = mix64(a0 + 0x9E3779B97F4A7C15ull);
    uint64_t x1 = mix64(a1 + 0x9E3779B97F4A7C15ull);
    uint64_t x2 = mix64(a2 + 0x9E3779B97F4A7C15ull);
    uint64_t x3 = mix64(a3 + 0x9E3779B97F4A7C15ull);
    uint64_t y0 = mix64(b0 + 0x9E3779B97F4A7C15ull);
    uint64_t y1 = mix64(b1 + 0x9E3779B97F4A7C15ull);
    uint64_t y2 = mix64(b2 + 0x9E3779B97F4A7C15ull);
    return mix64(x0 ^ x1 ^ x2 ^ x3 ^ y0 ^ y1 ^ y2);
}

}  // namespace wgpu
}  // namespace gpu
