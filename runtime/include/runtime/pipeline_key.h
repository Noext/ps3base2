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

/* ------------------------------------------------------------------ */
/* Incremental (additive) hash                                         */
/*                                                                     */
/* The old hash_key ran FNV-1a over all sizeof(PipelineKey) bytes on   */
/* every lookup: a serial multiply chain over data that mostly did not */
/* change between two draws. RSX state changes one method at a time    */
/* (rsx_renderer.cpp method(), g_regs[...] = arg), so the hash is now  */
/* a sum over fields:                                                  */
/*                                                                     */
/*   raw(k) = sum_i  mix64(word_i(k) ^ SALT_i)        (mod 2^64)       */
/*   hash   = murmur3_fmix64(raw)                                     */
/*                                                                     */
/* Changing one field subtracts its old contribution and adds the new  */
/* one: O(1) per method write, O(1) per draw (the fmix is applied once */
/* at read time, not stored). raw() is exactly order-independent:      */
/* addition commutes, so any sequence of single-field updates that     */
/* lands on the same key yields the same raw() -- that is the parity   */
/* property tests/pipeline_key_hash.cpp checks on long random walks    */
/* against a full recomputation.                                       */
/*                                                                     */
/* This is NOT bit-identical to the old FNV-1a hash_key. Nothing keys  */
/* on the numeric value across runs (PipelineCache::find re-checks the */
/* full key with memcmp, rsx_renderer.cpp re-checks PipeKey in a map), */
/* so the value only needs to be stable within one process.            */
/*                                                                     */
/* Collisions / cancellation: a pure sum cancels if two fields trade   */
/* contributions (a.field += d, b.field -= d). Three defences, all     */
/* cheap enough to stay inside the draw loop: (1) every field has its  */
/* own salt (distinct odd constant per field), so equal values in two  */
/* fields do not contribute equally; (2) each contribution is passed   */
/* through splitmix64 finalisation -- a bijection on uint64 -- so a    */
/* trade must collide in the mixed space, not in raw enum space;       */
/* (3) the caller always resolves a hash hit with a full memcmp of the */
/* key (PipelineCache::slot_for, std::map<PipeKey>), so a residual     */
/* 64-bit collision costs an extra probe, never a wrong pipeline.     */
/*                                                                     */
/* word_i is a PACKED value, built from the named fields only.       */
/* Padding bytes never enter the hash, so two keys equal by field     */
/* values hash equal regardless of padding -- strictly safer than     */
/* the old byte-wise FNV over sizeof, which folded padding in.       */
/* PipelineKey::operator== is still memcmp and still distinguishes     */
/* padding, which is why both callers zero-initialise their keys     */
/* (PipelineKey k{} rsx_renderer.cpp:3982, Device::PipeKey k{}        */
/* wgpu_backend.cpp:1258); that costs at most a cache probe.          */
/* ------------------------------------------------------------------ */

namespace detail {

inline uint64_t mix64(uint64_t x) {          /* splitmix64 finaliser: bijection */
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

inline uint64_t fmix64(uint64_t x) {         /* murmur3 finaliser: bijection */
    x ^= x >> 33; x *= 0xFF51AFD7ED558CCDull;
    x ^= x >> 33; x *= 0xC4CEB9FE1A85EC53ull;
    x ^= x >> 33;
    return x;
}

inline uint64_t field_contrib(uint64_t salt, uint64_t word) {
    return mix64(word ^ salt) - mix64(salt);  /* 0 for word==0: see KeyBuilder */
}

/* One salt per field ordinal. Odd, distinct, arbitrary: any collision
 * between two salts would only weaken defence (1) above, it cannot
 * break parity, which holds for ANY fixed salts. */
inline uint64_t field_salt(unsigned field) {
    uint64_t s = 0xA0761D6478BD642Full + 0x9E3779B97F4A7C15ull * (uint64_t(field) + 1);
    return s | 1u;
}

}  // namespace detail

/* Field ordinals for PipelineKey (see the builders below for which
 * named member each ordinal packs). */
enum PipelineField : unsigned {
    PF_BLEND = 0,
    PF_DEPTH_STENCIL = 1,
    PF_TOPOLOGY = 2,
    PF_CULL = 3,
    PF_FRONT_FACE = 4,
    PF_COLOR_FORMAT = 5,
    PF_COUNT = 6,
};

/* The 21 PipelineKey fields, in declaration order, each zero-extended
 * into its own uint64 word. Kept in one place so the builder, the full
 * hash and the incremental hash cannot drift apart. */
inline uint64_t pipeline_field_word(const PipelineKey& k, unsigned field) {
    switch (field) {
    case PF_BLEND:
        return uint64_t(k.blend.enabled) |
               (uint64_t(uint8_t(k.blend.src_color)) << 8) |
               (uint64_t(uint8_t(k.blend.dst_color)) << 16) |
               (uint64_t(uint8_t(k.blend.color_op)) << 24) |
               (uint64_t(uint8_t(k.blend.src_alpha)) << 32) |
               (uint64_t(uint8_t(k.blend.dst_alpha)) << 40) |
               (uint64_t(uint8_t(k.blend.alpha_op)) << 48) |
               (uint64_t(k.blend.write_mask) << 56);
    case PF_DEPTH_STENCIL:
        return uint64_t(k.depth_stencil.depth_test) |
               (uint64_t(k.depth_stencil.depth_write) << 1) |
               (uint64_t(uint8_t(k.depth_stencil.depth_compare)) << 8) |
               (uint64_t(k.depth_stencil.stencil_test) << 16) |
               (uint64_t(k.depth_stencil.stencil_read_mask) << 24) |
               (uint64_t(k.depth_stencil.stencil_write_mask) << 32) |
               (uint64_t(uint8_t(k.depth_stencil.front_compare)) << 40) |
               (uint64_t(uint8_t(k.depth_stencil.front_fail)) << 48) |
               (uint64_t(uint8_t(k.depth_stencil.front_depth_fail)) << 56);
        /* NOTE: PF_DEPTH_STENCIL packs only 9 of the 14 DepthStencilState
         * members; the remaining five (front_pass, back_compare,
         * back_fail, back_depth_fail, back_pass) overflow one word and
         * live in PF_DEPTH_STENCIL_HI below. */
    case PF_TOPOLOGY:     return uint64_t(uint8_t(k.topology));
    case PF_CULL:         return uint64_t(uint8_t(k.cull));
    case PF_FRONT_FACE:   return uint64_t(uint8_t(k.front_face));
    case PF_COLOR_FORMAT: return uint64_t(uint8_t(k.color_format));
    default: return 0;
    }
}

/* Second word of DepthStencilState (see the note above). Its ordinal
 * sits after PF_COLOR_FORMAT so PF_COUNT stays a contiguous range. */
constexpr unsigned PF_DEPTH_STENCIL_HI = PF_COUNT;
constexpr unsigned PF_TOTAL = PF_COUNT + 1;

inline uint64_t pipeline_field_word2(const PipelineKey& k, unsigned field) {
    if (field == PF_DEPTH_STENCIL_HI)
        return uint64_t(uint8_t(k.depth_stencil.front_pass)) |
               (uint64_t(uint8_t(k.depth_stencil.back_compare)) << 8) |
               (uint64_t(uint8_t(k.depth_stencil.back_fail)) << 16) |
               (uint64_t(uint8_t(k.depth_stencil.back_depth_fail)) << 24) |
               (uint64_t(uint8_t(k.depth_stencil.back_pass)) << 32);
    return pipeline_field_word(k, field);
}

/* Full recomputation: the definition every incremental update must
 * match bit for bit. raw = sum of per-field contributions (mod 2^64). */
inline uint64_t pipeline_hash_raw(const PipelineKey& k) {
    uint64_t raw = 0;
    for (unsigned f = 0; f < PF_TOTAL; f++)
        raw += detail::field_contrib(detail::field_salt(f), pipeline_field_word2(k, f));
    return raw;
}

inline uint64_t hash_key(const PipelineKey& k) {
    return detail::fmix64(pipeline_hash_raw(k));
}

/* Incremental builder: holds the current PipelineKey plus its raw sum.
 * set_*() subtracts the field's old contribution and adds the new one
 * (O(1)); write() is the RSX-method entry point: it applies one field
 * write and returns true when the value actually changed, so a method
 * that rewrites the same value costs one comparison and no arithmetic. */
class PipelineKeyBuilder {
public:
    PipelineKeyBuilder() { reset(PipelineKey{}); }
    explicit PipelineKeyBuilder(const PipelineKey& k) { reset(k); }

    void reset(const PipelineKey& k) {           /* O(fields): full build */
        key_ = k;
        raw_ = pipeline_hash_raw(k);
    }

    const PipelineKey& key() const { return key_; }
    uint64_t raw() const { return raw_; }
    uint64_t hash() const { return detail::fmix64(raw_); }  /* one fmix, per draw */

    /* Single-field update by the named accessors (preferred): */
    PipelineKeyBuilder& set_blend(const BlendState& v) {
        return replace(PF_BLEND, [&] { key_.blend = v; });
    }
    PipelineKeyBuilder& set_depth_stencil(const DepthStencilState& v) {
        const uint64_t ow_lo = pipeline_field_word2(key_, PF_DEPTH_STENCIL);
        const uint64_t ow_hi = pipeline_field_word2(key_, PF_DEPTH_STENCIL_HI);
        key_.depth_stencil = v;   /* both words change together */
        const uint64_t nw_lo = pipeline_field_word2(key_, PF_DEPTH_STENCIL);
        const uint64_t nw_hi = pipeline_field_word2(key_, PF_DEPTH_STENCIL_HI);
        if (nw_lo != ow_lo) apply_word(PF_DEPTH_STENCIL, ow_lo, nw_lo);
        if (nw_hi != ow_hi) apply_word(PF_DEPTH_STENCIL_HI, ow_hi, nw_hi);
        return *this;
    }
    PipelineKeyBuilder& set_topology(Topology v) {
        return replace(PF_TOPOLOGY, [&] { key_.topology = v; });
    }
    PipelineKeyBuilder& set_cull(CullMode v) {
        return replace(PF_CULL, [&] { key_.cull = v; });
    }
    PipelineKeyBuilder& set_front_face(FrontFace v) {
        return replace(PF_FRONT_FACE, [&] { key_.front_face = v; });
    }
    PipelineKeyBuilder& set_color_format(Format v) {
        return replace(PF_COLOR_FORMAT, [&] { key_.color_format = v; });
    }

    /* Group-level update by ordinal (PF_*): subtract old, add new.
     * DepthStencilState spans two words (PF_DEPTH_STENCIL /
     * PF_DEPTH_STENCIL_HI): writing either ordinal reapplies both, so a
     * change confined to the high word is never silently dropped. */
    bool write(unsigned field, const PipelineKey& changed) {
        if (field >= PF_TOTAL) return false;
        if (field == PF_DEPTH_STENCIL || field == PF_DEPTH_STENCIL_HI) {
            const uint64_t ow_lo = pipeline_field_word2(key_, PF_DEPTH_STENCIL);
            const uint64_t ow_hi = pipeline_field_word2(key_, PF_DEPTH_STENCIL_HI);
            const uint64_t nw_lo = pipeline_field_word2(changed, PF_DEPTH_STENCIL);
            const uint64_t nw_hi = pipeline_field_word2(changed, PF_DEPTH_STENCIL_HI);
            if (nw_lo == ow_lo && nw_hi == ow_hi) return false;
            if (nw_lo != ow_lo) apply_word(PF_DEPTH_STENCIL, ow_lo, nw_lo);
            if (nw_hi != ow_hi) apply_word(PF_DEPTH_STENCIL_HI, ow_hi, nw_hi);
            key_.depth_stencil = changed.depth_stencil;
            return true;
        }
        const uint64_t nw = pipeline_field_word2(changed, field);
        const uint64_t ow = pipeline_field_word2(key_, field);
        if (nw == ow) return false;
        apply_word(field, ow, nw);
        assign_field(field, changed);
        return true;
    }

private:
    template <typename Fn>
    PipelineKeyBuilder& replace(unsigned field, Fn&& assign) {
        const uint64_t ow = pipeline_field_word2(key_, field);
        assign();
        const uint64_t nw = pipeline_field_word2(key_, field);
        if (nw != ow) apply_word(field, ow, nw);
        return *this;
    }
    void apply_word(unsigned field, uint64_t old_word, uint64_t new_word) {
        const uint64_t salt = detail::field_salt(field);
        raw_ += detail::field_contrib(salt, new_word) - detail::field_contrib(salt, old_word);
    }
    void assign_field(unsigned field, const PipelineKey& src) {
        switch (field) {
        case PF_BLEND: key_.blend = src.blend; break;
        case PF_DEPTH_STENCIL:
        case PF_DEPTH_STENCIL_HI: key_.depth_stencil = src.depth_stencil; break;
        case PF_TOPOLOGY: key_.topology = src.topology; break;
        case PF_CULL: key_.cull = src.cull; break;
        case PF_FRONT_FACE: key_.front_face = src.front_face; break;
        case PF_COLOR_FORMAT: key_.color_format = src.color_format; break;
        default: break;
        }
    }
    PipelineKey key_{};
    uint64_t raw_ = 0;
};

}  // namespace wgpu
}  // namespace gpu
