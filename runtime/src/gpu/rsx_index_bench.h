#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

/* Draw-index + vertex-attribute decode kernels, extracted verbatim from
 * rsx_renderer.cpp (build_indices, expand, decode_attribute, decode_run)
 * so they can be parity-tested and micro-benchmarked without linking the
 * 6000-line renderer TU (Vulkan handles, vm::, g_regs...).
 *
 * "old" = the pre-optimisation code at 04734e67, copied statement for
 * statement. "new" = the fused/AVX2 implementation rsx_renderer.cpp now
 * calls. The parity test compares them on exhaustive small cases plus
 * randomised large ones; the bench measures both on the same buffers in
 * the same minute. Nothing here knows about a game.
 *
 * Topologies use the RSX g_prim numbering:
 *   1 points, 2 line list, 3 line strip, 4 line loop, 5 triangle list,
 *   6/9 triangle strip, 7/10 triangle fan, 8 quad list.
 * RESTART is the sentinel build_indices inserts between index ranges;
 * expand() splits segments on it and re-emits it for strip/fan/loop.
 */

#if defined(__wasm__)

/* Same shim as rsx_renderer.cpp: wasm32 has no x86 intrinsics, but the
 * build passes -msimd128/-mssse3/-msse4.1, so <emmintrin.h> provides the
 * __m128i loads and _mm256_* does not exist. Only the SSE "new" path is
 * used on wasm; the AVX2 path is x86-64-v3 (the build's -march). */
#include <emmintrin.h>
#include <tmmintrin.h>
#include <smmintrin.h>
#define RSXIDX_NO_AVX2 1
#else
#include <immintrin.h>
#endif

namespace rsxidx {
constexpr uint32_t RESTART = 0xFFFFFFFFu;

/* ---------- copied from rsx_renderer.cpp (pre-optimisation) ---------- */

inline float half_to_float_old(uint16_t h) {
#if defined(__wasm__)
    const uint32_t sign = uint32_t(h & 0x8000u) << 16;
    uint32_t exp = (h >> 10) & 0x1Fu;
    uint32_t mant = h & 0x3FFu;
    uint32_t bits;
    if (exp == 0) {
        if (mant == 0) bits = sign;
        else {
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

inline void decode_attribute_old(uint32_t type, uint32_t size, const uint8_t* p, float* out) {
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
        for (uint32_t i = 0; i < size; i++) out[i] = half_to_float_old(uint16_t((p[i * 2] << 8) | p[i * 2 + 1]));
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

enum class Topo { Points, LineList, LineStrip, LineLoop, TriList, TriStrip, TriFan, Unknown };

inline Topo expand_old(uint32_t prim, const std::vector<uint32_t>& in, std::vector<uint32_t>& out, bool& restart) {
    restart = false;
    out.clear();
    const uint32_t* d = in.data();
    size_t n = in.size(), pos = 0;
    auto next = [&](size_t& b, size_t& e) {
        while (pos < n && d[pos] == RESTART) pos++;
        if (pos >= n) return false;
        b = pos;
        while (pos < n && d[pos] != RESTART) pos++;
        e = pos;
        return true;
    };
    auto append = [&](size_t b, size_t e, bool keep_restart) {
        if (e <= b) return;
        if (!out.empty() && keep_restart) {
            out.push_back(RESTART);
            restart = true;
        }
        out.insert(out.end(), d + b, d + e);
    };
    size_t b, e;
    switch (prim) {
    case 1:
        out.reserve(n);
        while (next(b, e)) append(b, e, false);
        return Topo::Points;
    case 2:
        out.reserve(n);
        while (next(b, e)) append(b, b + ((e - b) & ~size_t(1)), false);
        return Topo::LineList;
    case 3:
        out.reserve(n + n / 2 + 2);
        while (next(b, e)) {
            append(b, e, true);
            if (e - b > 1) out.push_back(d[b]);
        }
        return Topo::LineStrip;
    case 4:
        out.reserve(n);
        while (next(b, e)) append(b, e, true);
        return Topo::LineLoop;
    case 5:
        out.reserve(n);
        while (next(b, e)) append(b, e - (e - b) % 3, false);
        return Topo::TriList;
    case 6: case 9:
        out.reserve(n);
        while (next(b, e)) append(b, e, true);
        return Topo::TriStrip;
    case 7: case 10:
        out.reserve(n);
        while (next(b, e)) append(b, e, true);
        return Topo::TriFan;
    case 8:
        out.reserve(n + n / 2);
        while (next(b, e)) {
            for (size_t i = b; i + 3 < e; i += 4) {
                uint32_t q[6] = {d[i], d[i + 1], d[i + 2], d[i + 2], d[i + 3], d[i]};
                out.insert(out.end(), q, q + 6);
            }
        }
        return Topo::TriList;
    default: return Topo::Unknown;
    }
}

/* Old indexed build: guest memory (big-endian u16/u32) -> raw u32 with
 * RESTART sentinels between ranges. src already points at ea + first*2
 * (u16) or ea + first*4 (u32); a runtime needs one of these per range. */
inline void build_range_old(const uint8_t* src, uint32_t count, bool u16, bool restart, uint32_t restart_value,
                            uint32_t base_index, std::vector<uint32_t>& raw) {
    if (!raw.empty()) raw.push_back(RESTART);
    size_t at = raw.size();
    raw.resize(at + count);
    uint32_t* dst = raw.data() + at;
    if (u16) {
        for (uint32_t n = 0; n < count; n++) {
            uint16_t w;
            std::memcpy(&w, src + n * 2, 2);
            uint32_t v = __builtin_bswap16(w);
            dst[n] = restart && v == restart_value ? RESTART : (v + base_index) & 0xFFFFF;
        }
    } else {
        for (uint32_t n = 0; n < count; n++) {
            uint32_t w;
            std::memcpy(&w, src + n * 4, 4);
            uint32_t v = __builtin_bswap32(w);
            dst[n] = restart && v == restart_value ? RESTART : (v + base_index) & 0xFFFFF;
        }
    }
}

/* Inline-array indices: identity 0..count-1 pushed one by one. */
inline void build_inline_old(uint32_t count, std::vector<uint32_t>& raw) {
    for (uint32_t i = 0; i < count; i++) raw.push_back(i);
}

/* Non-indexed ranges: first+n, RESTART between ranges. */
inline void build_nonindexed_old(const std::vector<std::pair<uint32_t, uint32_t>>& ranges,
                                 std::vector<uint32_t>& raw) {
    for (auto [first, count] : ranges) {
        if (!raw.empty()) raw.push_back(RESTART);
        for (uint32_t n = 0; n < count; n++) raw.push_back(first + n);
    }
}

/* Ring upload in draw(): memcpy(indices -> ring). Counted in the bench as
 * its own pass; the new path writes the ring directly. */
inline void ring_copy_old(const std::vector<uint32_t>& indices, uint32_t* dst) {
    std::memcpy(dst, indices.data(), indices.size() * 4);
}

/* Scalar min/max over expanded indices (draw() lines 3492-3499). */
inline void vminmax_old(const uint32_t* ip, size_t n, uint32_t& vmin, uint32_t& vmax) {
    for (size_t i = 0; i < n; i++) {
        uint32_t v = ip[i];
        vmin = v < vmin ? v : vmin;
        vmax = v == RESTART ? vmax : (v > vmax ? v : vmax);
    }
}

/* ---------- copied SSE decode_run (pre-optimisation) ---------- */

template <uint32_t Bytes>
inline __m128i load_attr_old(const uint8_t* p) {
    if constexpr (Bytes == 16) return _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
    else if constexpr (Bytes == 8) return _mm_loadl_epi64(reinterpret_cast<const __m128i*>(p));
    else if constexpr (Bytes == 4) {
        int32_t v;
        std::memcpy(&v, p, 4);
        return _mm_cvtsi32_si128(v);
    } else {
        alignas(16) uint8_t t[16] = {};
        std::memcpy(t, p, Bytes);
        return _mm_load_si128(reinterpret_cast<const __m128i*>(t));
    }
}

template <uint32_t Size>
inline __m128 keep_lanes_old(__m128 v) {
    const __m128 def = _mm_setr_ps(0.0f, 0.0f, 0.0f, 1.0f);
    if constexpr (Size >= 4) return v;
#if defined(__wasm__)
    else {
        alignas(16) float d[4], s2[4], r[4];
        std::memcpy(d, &def, 16);
        std::memcpy(s2, &v, 16);
        for (uint32_t i = 0; i < 4; i++) r[i] = ((1u << Size) - 1u) & (1u << i) ? s2[i] : d[i];
        __m128 out;
        std::memcpy(&out, r, 16);
        return out;
    }
#else
    else return _mm_blend_ps(def, v, (1 << Size) - 1);
#endif
}

template <uint32_t Type, uint32_t Size>
inline void decode_run_old(const uint8_t* p, uint32_t stride, uint32_t count, float* out) {
    const __m128i swap32 = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
    const __m128i swap16 = _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14);
    for (uint32_t v = 0; v < count; v++, p += stride, out += 4) {
        __m128 f;
        if constexpr (Type == 2) {
            __m128i x = load_attr_old<Size * 4>(p);
            f = _mm_castsi128_ps(_mm_shuffle_epi8(x, swap32));
        } else if constexpr (Type == 1) {
            __m128i x = _mm_cvtepi16_epi32(_mm_shuffle_epi8(load_attr_old<Size * 2>(p), swap16));
            f = _mm_div_ps(_mm_add_ps(_mm_cvtepi32_ps(x), _mm_set1_ps(0.5f)), _mm_set1_ps(32767.5f));
        } else if constexpr (Type == 3) {
#if defined(__wasm__)
            {
                __m128i x = _mm_shuffle_epi8(load_attr_old<Size * 2>(p), swap16);
                alignas(16) uint16_t hs[8];
                std::memcpy(hs, &x, 16);
                float q[4] = {half_to_float_old(hs[0]), half_to_float_old(hs[1]),
                              half_to_float_old(hs[2]), half_to_float_old(hs[3])};
                std::memcpy(&f, q, 16);
            }
#else
            f = _mm_cvtph_ps(_mm_shuffle_epi8(load_attr_old<Size * 2>(p), swap16));
#endif
        } else {
            __m128i x = _mm_cvtepu8_epi32(load_attr_old<Size>(p));
            f = _mm_div_ps(_mm_cvtepi32_ps(x), _mm_set1_ps(255.0f));
        }
        _mm_storeu_ps(out, keep_lanes_old<Size>(f));
    }
}

template <uint32_t Type>
inline bool decode_typed_old(uint32_t size, const uint8_t* p, uint32_t stride, uint32_t count, float* out) {
    switch (size) {
    case 1: decode_run_old<Type, 1>(p, stride, count, out); return true;
    case 2: decode_run_old<Type, 2>(p, stride, count, out); return true;
    case 3: decode_run_old<Type, 3>(p, stride, count, out); return true;
    case 4: decode_run_old<Type, 4>(p, stride, count, out); return true;
    default: return false;
    }
}

inline void decode_vertices_old(uint32_t type, uint32_t size, const uint8_t* p, uint32_t stride, uint32_t count, float* out) {
    bool done = false;
    switch (type) {
    case 1: done = decode_typed_old<1>(size, p, stride, count, out); break;
    case 2: done = decode_typed_old<2>(size, p, stride, count, out); break;
    case 3: done = decode_typed_old<3>(size, p, stride, count, out); break;
    case 4: done = decode_typed_old<4>(size, p, stride, count, out); break;
    default: break;
    }
    if (done) return;
    for (uint32_t v = 0; v < count; v++, p += stride, out += 4) decode_attribute_old(type, size, p, out);
}

/* ---------- NEW implementation (mirrors the renderer patch) ---------- */

/* One fused indexed pass: guest big-endian indices -> expanded output in a
 * single write per index, min/max folded in. Returns the output count, or
 * 0 when the draw is unusable (empty, or a primitive family that cannot
 * cover the range). Segments are split on decoded restart values and on
 * the RESTART sentinels build_indices inserted between ranges; the two
 * are indistinguishable downstream, so they share one implementation. */
inline uint32_t convert_indices_new(const uint8_t* src_base, uint32_t span, bool u16,
                                    bool restart, uint32_t restart_value, uint32_t base_index,
                                    uint32_t prim, uint32_t* dst, uint32_t dst_cap,
                                    uint32_t& vmin, uint32_t& vmax, bool& restart_out, Topo& topo) {
    (void)dst_cap;
    restart_out = false;
    vmin = ~0u;
    vmax = 0;
    topo = Topo::Unknown;
    switch (prim) {
    case 1: topo = Topo::Points; break;
    case 2: topo = Topo::LineList; break;
    case 3: topo = Topo::LineStrip; break;
    case 4: topo = Topo::LineLoop; break;
    case 5: topo = Topo::TriList; break;
    case 6: case 9: topo = Topo::TriStrip; break;
    case 7: case 10: topo = Topo::TriFan; break;
    case 8: topo = Topo::TriList; break;
    default: return 0;
    }
    if (!span) return 0;
    uint32_t o = 0;
    auto emit = [&](uint32_t v, bool is_restart) {
        dst[o++] = is_restart ? RESTART : v;
        if (!is_restart) {
            if (v < vmin) vmin = v;
            if (v > vmax) vmax = v;
        }
    };
    auto finish = [&](Topo t) -> uint32_t { topo = t; return o; };
    /* Segment iterator: skips sentinels, yields (begin,len) half-open. */
    struct Seg { uint32_t b, e; };
    auto read_at = [&](uint32_t off) -> uint32_t {
        if (u16) {
            uint16_t w;
            std::memcpy(&w, src_base + size_t(off) * 2, 2);
            return __builtin_bswap16(w);
        }
        uint32_t w;
        std::memcpy(&w, src_base + size_t(off) * 4, 4);
        return __builtin_bswap32(w);
    };
    /* AVX2 fast path for the dominant case: one range, prim 5/6, u16, no
     * restart value present. Falls back to the scalar segment path when a
     * restart value appears (same trick as fast_indices in the renderer,
     * which was dropped when this fused pass replaced it). */
#if !defined(RSXIDX_NO_AVX2)
    if (u16 && (prim == 5 || prim == 6) && !restart) {
        const uint32_t n = prim == 5 ? span - span % 3 : span;
        const __m256i swap = _mm256_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14, 1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14);
        const __m256i vbase = _mm256_set1_epi32(int32_t(base_index)), mask = _mm256_set1_epi32(0xFFFFF);
        __m256i lo_min = _mm256_set1_epi32(-1), hi_max = _mm256_setzero_si256();
        uint32_t i = 0;
        for (; i + 16 <= n; i += 16) {
            __m256i x = _mm256_shuffle_epi8(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(src_base + i * 2)), swap);
            __m256i a = _mm256_cvtepu16_epi32(_mm256_castsi256_si128(x));
            __m256i b = _mm256_cvtepu16_epi32(_mm256_extracti128_si256(x, 1));
            a = _mm256_and_si256(_mm256_add_epi32(a, vbase), mask);
            b = _mm256_and_si256(_mm256_add_epi32(b, vbase), mask);
            lo_min = _mm256_min_epu32(lo_min, _mm256_min_epu32(a, b));
            hi_max = _mm256_max_epu32(hi_max, _mm256_max_epu32(a, b));
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i), a);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i + 8), b);
        }
        alignas(32) uint32_t mn[8], mx[8];
        _mm256_store_si256(reinterpret_cast<__m256i*>(mn), lo_min);
        _mm256_store_si256(reinterpret_cast<__m256i*>(mx), hi_max);
        uint32_t lo = ~0u, hi = 0;
        for (uint32_t k = 0; k < 8; k++) {
            if (mn[k] < lo) lo = mn[k];
            if (mx[k] > hi) hi = mx[k];
        }
        for (; i < n; i++) {
            uint16_t w;
            std::memcpy(&w, src_base + i * 2, 2);
            uint32_t v = (__builtin_bswap16(w) + base_index) & 0xFFFFF;
            dst[i] = v;
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
        o = n;
        vmin = lo;
        vmax = hi;
        return finish(prim == 5 ? Topo::TriList : Topo::TriStrip);
    }
#endif
    auto emit_range = [&](uint32_t b, uint32_t e, bool keep_restart) {
        uint32_t len = e - b;
        if (prim == 5) len -= len % 3;
        else if (prim == 2) len &= ~1u;
        else if (prim == 8) len -= len % 4;
        if (!len) return;
        if (o && keep_restart) { dst[o++] = RESTART; restart_out = true; }
        if (prim == 8) {
            auto conv = [&](uint32_t off) { return (read_at(off) + base_index) & 0xFFFFF; };
            for (uint32_t i = b; i < b + len; i += 4) {
                emit(conv(i), false);
                emit(conv(i + 1), false);
                emit(conv(i + 2), false);
                emit(conv(i + 2), false);
                emit(conv(i + 3), false);
                emit(conv(i), false);
            }
            return;
        }
        for (uint32_t i = b; i < b + len; i++) {
            uint32_t v = read_at(i);
            if (restart && v == restart_value) {
                /* handled by the segment splitter below; unreachable here */
                emit(0, true);
            } else
                emit((v + base_index) & 0xFFFFF, false);
        }
    };
    {
        uint32_t pos = 0;
        bool first_seg = true;
        while (pos < span) {
            /* skip restart values (segment boundaries) */
            while (pos < span && restart && read_at(pos) == restart_value) pos++;
            if (pos >= span) break;
            uint32_t b = pos;
            while (pos < span && !(restart && read_at(pos) == restart_value)) pos++;
            uint32_t e = pos;
            bool keep = (prim == 3 || prim == 4 || prim == 6 || prim == 9 || prim == 7 || prim == 10);
            if (prim == 3) {
                emit_range(b, e, keep && !first_seg);
                if (e - b > 1) {
                    uint32_t v = read_at(b);
                    emit((v + base_index) & 0xFFFFF, false);
                }
            } else {
                emit_range(b, e, keep && !first_seg);
            }
            first_seg = false;
        }
    }
    return o;
}

/* Raw-mode twin: input is already-decoded u32 indices (inline identity,
 * ARRAY_ELEMENT arrays, or the raw vector when the guest memory was
 * unreadable and build_indices bailed -- caller never reaches here then).
 * src must be the raw vector build_indices would have produced. */
inline uint32_t convert_raw_new(const uint32_t* src, uint32_t n, uint32_t prim,
                                uint32_t* dst, uint32_t dst_cap, uint32_t& vmin, uint32_t& vmax,
                                bool& restart_out, Topo& topo) {
    (void)dst_cap;
    restart_out = false;
    vmin = ~0u;
    vmax = 0;
    topo = Topo::Unknown;
    switch (prim) {
    case 1: topo = Topo::Points; break;
    case 2: topo = Topo::LineList; break;
    case 3: topo = Topo::LineStrip; break;
    case 4: topo = Topo::LineLoop; break;
    case 5: topo = Topo::TriList; break;
    case 6: case 9: topo = Topo::TriStrip; break;
    case 7: case 10: topo = Topo::TriFan; break;
    case 8: topo = Topo::TriList; break;
    default: return 0;
    }
    if (!n) return 0;
    uint32_t o = 0;
    auto emit = [&](uint32_t v) {
        dst[o++] = v;
        if (v != RESTART) {
            if (v < vmin) vmin = v;
            if (v > vmax) vmax = v;
        }
    };
    uint32_t pos = 0;
    bool first_seg = true;
    while (pos < n) {
        while (pos < n && src[pos] == RESTART) pos++;
        if (pos >= n) break;
        uint32_t b = pos;
        while (pos < n && src[pos] != RESTART) pos++;
        uint32_t e = pos;
        uint32_t len = e - b;
        if (prim == 5) len -= len % 3;
        else if (prim == 2) len &= ~1u;
        else if (prim == 8) len -= len % 4;
        bool keep = (prim == 3 || prim == 4 || prim == 6 || prim == 9 || prim == 7 || prim == 10);
        if (len) {
            if (o && keep) { dst[o++] = RESTART; restart_out = true; }
            if (prim == 3) {
                for (uint32_t i = b; i < b + len; i++) emit(src[i]);
                if (len > 1) emit(src[b]);
            } else if (prim == 8) {
                for (uint32_t i = b; i < b + len; i += 4) {
                    emit(src[i]); emit(src[i + 1]); emit(src[i + 2]);
                    emit(src[i + 2]); emit(src[i + 3]); emit(src[i]);
                }
            } else {
                for (uint32_t i = b; i < b + len; i++) emit(src[i]);
            }
        }
        first_seg = false;
    }
    (void)first_seg;
    return o;
}

/* Type-5 attribute (signed 16-bit, unnormalised) in the SSE run: the old
 * decode_run had no case 5, so type 5 fell back to scalar decode_attribute
 * per vertex. Same formulas, vectorised. */
template <uint32_t Size>
inline void decode_run5_new(const uint8_t* p, uint32_t stride, uint32_t count, float* out) {
    const __m128i swap16 = _mm_setr_epi8(1, 0, 3, 2, 5, 4, 7, 6, 9, 8, 11, 10, 13, 12, 15, 14);
    for (uint32_t v = 0; v < count; v++, p += stride, out += 4) {
        /* Size 3 = 6 bytes: load_attr's generic path copies to a stack
         * buffer per vertex (measured 5x slower than scalar). A single
         * 8-byte loadl reads 2 bytes past the attribute; harmless when
         * the caller guarantees the padded guest buffer (draw() reads
         * through vm:: with readable() checked to attribute_bytes, and
         * only lanes 0..2 are kept), and it keeps the hot loop branchless. */
        __m128i raw = Size == 3 ? _mm_loadl_epi64(reinterpret_cast<const __m128i*>(p))
                                : load_attr_old<Size * 2>(p);
        __m128i x = _mm_cvtepi16_epi32(_mm_shuffle_epi8(raw, swap16));
        _mm_storeu_ps(out, keep_lanes_old<Size>(_mm_cvtepi32_ps(x)));
    }
}

inline void decode_vertices_new(uint32_t type, uint32_t size, const uint8_t* p, uint32_t stride, uint32_t count, float* out) {
    bool done = false;
    if (size >= 1 && size <= 4) {
        switch (type) {
        case 1: decode_typed_old<1>(size, p, stride, count, out); done = true; break;
        case 2: decode_typed_old<2>(size, p, stride, count, out); done = true; break;
        case 3: decode_typed_old<3>(size, p, stride, count, out); done = true; break;
        case 4: decode_typed_old<4>(size, p, stride, count, out); done = true; break;
        case 5:
            switch (size) {
            case 1: decode_run5_new<1>(p, stride, count, out); break;
            case 2: decode_run5_new<2>(p, stride, count, out); break;
            case 3: decode_run5_new<3>(p, stride, count, out); break;
            case 4: decode_run5_new<4>(p, stride, count, out); break;
            }
            done = true;
            break;
        default: break;
        }
    }
    if (done) return;
    for (uint32_t v = 0; v < count; v++, p += stride, out += 4) decode_attribute_old(type, size, p, out);
}

/* Bswap32 of the whole inline stream with SSE: the old code did one
 * __builtin_bswap32 + memcpy per word. */
inline void bswap_stream_new(const uint32_t* src, uint8_t* dst, size_t words) {
    const __m128i swap32 = _mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12);
    size_t i = 0;
    for (; i + 4 <= words; i += 4) {
        __m128i x = _mm_loadu_si128(reinterpret_cast<const __m128i*>(src + i));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i * 4), _mm_shuffle_epi8(x, swap32));
    }
    for (; i < words; i++) {
        uint32_t v = __builtin_bswap32(src[i]);
        std::memcpy(dst + i * 4, &v, 4);
    }
}

inline void bswap_stream_old(const uint32_t* src, uint8_t* dst, size_t words) {
    for (size_t i = 0; i < words; i++) {
        uint32_t v = __builtin_bswap32(src[i]);
        std::memcpy(dst + i * 4, &v, 4);
    }
}

}  // namespace rsxidx
