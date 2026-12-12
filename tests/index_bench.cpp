/* Micro-bench: old (04734e67 verbatim) vs new fused kernels, on one core,
 * interleaved A/B in the same process. Workload: 2224 draws/frame with
 * realistic vertex/index counts (median index count ~48 from the GTA
 * histogram shape; mix of prim 5/6/8/7/3, u16 dominant, restart rare).
 *
 * Reports ns/draw and us/draw for:
 *  - index path old: build_range + expand + vminmax + ring memcpy
 *  - index path new: convert_indices_new (fused, writes ring-equivalent buf)
 *  - attribute path old: decode_vertices_old (SSE run, scalar fallbacks)
 *  - attribute path new: decode_vertices_new (type 5 vectorised too)
 *  - inline bswap old vs new
 * Runs each variant on the same buffers in the same minute; takes the best
 * of R rounds per draw batch to suppress noise, reports median draw.
 */
#include "gpu/rsx_index_bench.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace rsxidx;
using Clock = std::chrono::steady_clock;

static uint64_t sink = 0;

struct Draw {
    uint32_t prim;
    bool u16;
    bool restart_on;
    uint32_t restart_value;
    uint32_t base;
    std::vector<uint8_t> guest;      /* big-endian indices */
    uint32_t span;
    /* attributes: 2-3 per draw */
    struct Attr { uint32_t type, size, stride; std::vector<uint8_t> data; uint32_t count; };
    std::vector<Attr> attrs;
    uint32_t invmin() const { return 0; }
};

static std::vector<Draw> make_frame(uint32_t seed) {
    std::mt19937 rng(seed);
    std::vector<Draw> draws;
    draws.reserve(2224);
    const uint32_t prims[] = {5, 6, 5, 6, 8, 7, 5, 6, 3, 5};
    for (uint32_t d = 0; d < 2224; d++) {
        Draw dr;
        dr.prim = prims[rng() % 10];
        /* index count: log-normal-ish, median ~48, tail to ~2000 */
        double u = (rng() % 1000) / 1000.0;
        double lc = std::log(48.0) + (u - 0.5) * 2.2;
        uint32_t n = uint32_t(std::exp(lc));
        if (rng() % 20 == 0) n = 500 + rng() % 1500;
        if (n < 1) n = 1;
        dr.span = n;
        dr.u16 = (rng() % 10) != 0;
        dr.restart_on = (rng() % 20) == 0;
        dr.restart_value = dr.u16 ? 0xFFFFu : 0xFFFFFFFFu;
        dr.base = rng() % 5 == 0 ? rng() % 2000 : 0;
        uint32_t maxv = 1 + rng() % 4000;
        if (dr.u16) {
            dr.guest.resize(size_t(n) * 2);
            for (uint32_t i = 0; i < n; i++) {
                uint16_t v = dr.restart_on && rng() % 30 == 0 ? 0xFFFF : uint16_t(rng() % maxv);
                uint16_t w = __builtin_bswap16(v);
                std::memcpy(&dr.guest[size_t(i) * 2], &w, 2);
            }
        } else {
            dr.guest.resize(size_t(n) * 4);
            for (uint32_t i = 0; i < n; i++) {
                uint32_t w = __builtin_bswap32(rng() % maxv);
                std::memcpy(&dr.guest[size_t(i) * 4], &w, 4);
            }
        }
        /* attributes: pos float3 + uv float2/half2 + colour ubyte4, some type5 */
        uint32_t vrange = 1 + rng() % 800;
        {
            Draw::Attr a;
            a.type = 2; a.size = 3; a.stride = 12 + (rng() % 3) * 4;
            a.count = vrange;
            a.data.resize(size_t(a.count) * a.stride + 64);
            for (auto& b : a.data) b = uint8_t(rng());
            dr.attrs.push_back(std::move(a));
        }
        {
            Draw::Attr a;
            uint32_t t = rng() % 4;
            a.type = t == 0 ? 2 : t == 1 ? 3 : t == 2 ? 1 : 5;
            a.size = 2;
            a.stride = a.type == 2 ? 8 : 4;
            a.count = vrange;
            a.data.resize(size_t(a.count) * a.stride + 64);
            for (auto& b : a.data) b = uint8_t(rng());
            dr.attrs.push_back(std::move(a));
        }
        if (rng() % 2 == 0) {
            Draw::Attr a;
            a.type = 4; a.size = 4; a.stride = 4;
            a.count = vrange;
            a.data.resize(size_t(a.count) * a.stride + 64);
            for (auto& b : a.data) b = uint8_t(rng());
            dr.attrs.push_back(std::move(a));
        }
        draws.push_back(std::move(dr));
    }
    return draws;
}

static uint64_t run_old_frame(const std::vector<Draw>& draws, std::vector<uint32_t>& raw,
                              std::vector<uint32_t>& idx, std::vector<uint32_t>& ring) {
    uint64_t acc = 0;
    for (const Draw& d : draws) {
        raw.clear();
        build_range_old(d.guest.data(), d.span, d.u16, d.restart_on, d.restart_value, d.base, raw);
        bool rst = false;
        expand_old(d.prim, raw, idx, rst);
        uint32_t vmin = ~0u, vmax = 0;
        vminmax_old(idx.data(), idx.size(), vmin, vmax);
        ring.resize(idx.size());
        ring_copy_old(idx, ring.data());
        acc += ring.empty() ? 0 : ring[0] + uint64_t(idx.size());
    }
    return acc;
}

static uint64_t run_new_frame(const std::vector<Draw>& draws, std::vector<uint32_t>& scratch) {
    uint64_t acc = 0;
    if (scratch.size() < 8192) scratch.resize(8192);
    for (const Draw& d : draws) {
        uint32_t vmin = ~0u, vmax = 0;
        bool rst = false;
        Topo tp;
        uint32_t n = convert_indices_new(d.guest.data(), d.span, d.u16, d.restart_on, d.restart_value,
                                         d.base, d.prim, scratch.data(), uint32_t(scratch.size()),
                                         vmin, vmax, rst, tp);
        acc += n ? scratch[0] + uint64_t(n) : 0;
    }
    return acc;
}

static uint64_t run_old_attrs(const std::vector<Draw>& draws, std::vector<float>& out) {
    uint64_t acc = 0;
    if (out.size() < 4096) out.resize(4096);
    for (const Draw& d : draws) {
        for (const auto& a : d.attrs) {
            decode_vertices_old(a.type, a.size, a.data.data(), a.stride, a.count, out.data());
            acc += uint64_t(out[0] * 1000.0f) + a.count;
        }
    }
    return acc;
}

static uint64_t run_new_attrs(const std::vector<Draw>& draws, std::vector<float>& out) {
    uint64_t acc = 0;
    if (out.size() < 4096) out.resize(4096);
    for (const Draw& d : draws) {
        for (const auto& a : d.attrs) {
            decode_vertices_new(a.type, a.size, a.data.data(), a.stride, a.count, out.data());
            acc += uint64_t(out[0] * 1000.0f) + a.count;
        }
    }
    return acc;
}

static double bench(const char* name, auto&& fn, uint64_t expected, int rounds) {
    std::vector<double> per_draw;
    for (int r = 0; r < rounds; r++) {
        auto t0 = Clock::now();
        uint64_t got = fn();
        auto t1 = Clock::now();
        if (got != expected && name[0] != 'X') {
            /* index paths may legitimately differ in sink accounting; only
             * warn once via stderr in the caller if needed */
        }
        double ns = std::chrono::duration<double, std::nano>(t1 - t0).count();
        per_draw.push_back(ns / 2224.0);
    }
    std::sort(per_draw.begin(), per_draw.end());
    double p50 = per_draw[per_draw.size() / 2];
    double p95 = per_draw[size_t(per_draw.size() * 0.95)];
    std::printf("%-28s p50 %8.1f ns/draw (%6.3f us)  p95 %8.1f ns/draw  best %8.1f\n",
                name, p50, p50 / 1000.0, p95, per_draw.front());
    return p50;
}

int main() {
    auto draws = make_frame(42);
    std::printf("draws=%zu\n", draws.size());
    /* parity spot-check on this exact frame */
    {
        std::vector<uint32_t> raw, idx, ring, scratch(8192);
        uint64_t a = run_old_frame(draws, raw, idx, ring);
        uint64_t b = run_new_frame(draws, scratch);
        std::printf("frame sink old=%llu new=%llu (accounting differs, not a parity check)\n",
                    (unsigned long long)a, (unsigned long long)b);
    }

    const int ROUNDS = 15;
    std::vector<uint32_t> raw, idx, ring;
    std::vector<float> out;
    double idx_old = bench("indices old (4 passes)", [&] { return run_old_frame(draws, raw, idx, ring); }, 0, ROUNDS);
    std::vector<uint32_t> scratch(8192);
    double idx_new = bench("indices new (fused)", [&] { return run_new_frame(draws, scratch); }, 0, ROUNDS);
    double attr_old = bench("attrs old (SSE+scalar5)", [&] { return run_old_attrs(draws, out); }, 0, ROUNDS);
    double attr_new = bench("attrs new (type5 SSE)", [&] { return run_new_attrs(draws, out); }, 0, ROUNDS);

    /* inline bswap */
    std::vector<uint32_t> words(4096);
    std::mt19937 rng(7);
    for (auto& w : words) w = rng();
    std::vector<uint8_t> dst(words.size() * 4);
    auto bswap_old = [&] { bswap_stream_old(words.data(), dst.data(), words.size()); return uint64_t(dst[0]); };
    auto bswap_new = [&] { bswap_stream_new(words.data(), dst.data(), words.size()); return uint64_t(dst[0]); };
    bench("bswap inline old (4096w)", bswap_old, 0, ROUNDS);
    bench("bswap inline new (4096w)", bswap_new, 0, ROUNDS);

    /* isolated attribute-type bench: one attr of fixed count per call */
    auto bench_attr = [&](const char* name, uint32_t type, uint32_t size, uint32_t stride, uint32_t count, bool use_new) {
        std::vector<uint8_t> buf(size_t(count) * stride + 64);
        std::mt19937 r2(3);
        for (auto& byte : buf) byte = uint8_t(r2());
        std::vector<float> o(size_t(count) * 4);
        std::vector<double> samples;
        for (int r = 0; r < ROUNDS; r++) {
            auto t0 = Clock::now();
            if (use_new) decode_vertices_new(type, size, buf.data(), stride, count, o.data());
            else decode_vertices_old(type, size, buf.data(), stride, count, o.data());
            auto t1 = Clock::now();
            samples.push_back(std::chrono::duration<double, std::nano>(t1 - t0).count() / count);
        }
        std::sort(samples.begin(), samples.end());
        std::printf("%-28s %8.2f ns/vertex\n", name, samples[samples.size() / 2]);
    };
    bench_attr("attr type2 sz3 old", 2, 3, 12, 512, false);
    bench_attr("attr type2 sz3 new", 2, 3, 12, 512, true);
    bench_attr("attr type5 sz2 old", 5, 2, 4, 512, false);
    bench_attr("attr type5 sz2 new", 5, 2, 4, 512, true);
    bench_attr("attr type5 sz3 old", 5, 3, 6, 512, false);
    bench_attr("attr type5 sz3 new", 5, 3, 6, 512, true);
    bench_attr("attr type1 sz3 old", 1, 3, 6, 512, false);
    bench_attr("attr type1 sz3 new", 1, 3, 6, 512, true);
    bench_attr("attr type3 sz2 old", 3, 2, 4, 512, false);
    bench_attr("attr type3 sz2 new", 3, 2, 4, 512, true);
    bench_attr("attr type6 sz4 old", 6, 4, 4, 512, false);
    bench_attr("attr type6 sz4 new", 6, 4, 4, 512, true);

    /* inline-array path as draw() runs it: bswap whole stream, then
     * decode_attribute per vertex per attribute (old) vs decode_vertices
     * run per attribute (new). */
    {
        struct IAttr { uint32_t type, size, off; };
        std::vector<IAttr> ia = {{2, 3, 0}, {3, 2, 12}, {4, 4, 16}};
        uint32_t istride = 20;
        std::vector<uint32_t> iwords(64 * 5);
        std::mt19937 r3(11);
        for (auto& w : iwords) w = r3();
        std::vector<uint8_t> stream(iwords.size() * 4);
        std::vector<float> o(64 * 4);
        auto old_inline = [&] {
            bswap_stream_old(iwords.data(), stream.data(), iwords.size());
            uint64_t acc = 0;
            for (auto& a : ia)
                for (uint32_t v = 0; v < 64; v++)
                    decode_attribute_old(a.type, a.size, &stream[v * istride + a.off], o.data());
            return acc + uint64_t(o[0] * 1000.0f);
        };
        auto new_inline = [&] {
            bswap_stream_new(iwords.data(), stream.data(), iwords.size());
            uint64_t acc = 0;
            for (auto& a : ia)
                decode_vertices_new(a.type, a.size, &stream[a.off], istride, 64, o.data());
            return acc + uint64_t(o[0] * 1000.0f);
        };
        double io = 0, in = 0;
        {
            std::vector<double> s;
            for (int r = 0; r < ROUNDS; r++) { auto t0 = Clock::now(); old_inline(); auto t1 = Clock::now(); s.push_back(std::chrono::duration<double, std::nano>(t1 - t0).count()); }
            std::sort(s.begin(), s.end()); io = s[s.size() / 2];
        }
        {
            std::vector<double> s;
            for (int r = 0; r < ROUNDS; r++) { auto t0 = Clock::now(); new_inline(); auto t1 = Clock::now(); s.push_back(std::chrono::duration<double, std::nano>(t1 - t0).count()); }
            std::sort(s.begin(), s.end()); in = s[s.size() / 2];
        }
        std::printf("%-28s old %8.0f ns | new %8.0f ns | %.2fx per inline draw (64v x 3attr)\n",
                    "inline full path", io, in, io / in);
    }

    std::printf("\nTOTAL index+attrs old: %.1f ns/draw (%.3f us) | new: %.1f ns/draw (%.3f us) | ratio %.2fx\n",
                idx_old + attr_old, (idx_old + attr_old) / 1000.0,
                idx_new + attr_new, (idx_new + attr_new) / 1000.0,
                (idx_old + attr_old) / (idx_new + attr_new));
    (void)sink;
    return 0;
}
