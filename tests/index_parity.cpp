/* Index/attribute parity: old (04734e67 verbatim) vs new fused kernels.
 * Exhaustive small cases + deterministic randomised large ones.
 * Covers: prims 1..10, restart values present/absent, u16/u32, base_index,
 * inline identity, non-indexed ranges, ARRAY_ELEMENT, and every attribute
 * type 0..7 x size 0..5 including type 5 (which the old SSE run lacked).
 * Exits non-zero on the first mismatch, with the failing parameters. */
#include "gpu/rsx_index_bench.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <utility>
#include <vector>

using namespace rsxidx;

static int g_fail = 0;
static void fail(const char* what, const char* extra) {
    if (++g_fail <= 20) std::printf("FAIL %s %s\n", what, extra);
    if (g_fail > 20) std::exit(1);
}

static Topo to_topo(int vk) {
    /* expand_old returns our Topo directly; this keeps the mapping explicit. */
    switch (vk) {
    case 0: return Topo::Points;
    case 1: return Topo::LineList;
    case 2: return Topo::LineStrip;
    case 3: return Topo::LineLoop;
    case 4: return Topo::TriList;
    case 5: return Topo::TriStrip;
    case 6: return Topo::TriFan;
    default: return Topo::Unknown;
    }
}

static void check_vec(const char* what, const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
    if (a != b) {
        char buf[256];
        std::snprintf(buf, sizeof buf, "size %zu vs %zu", a.size(), b.size());
        fail(what, buf);
        size_t n = std::min(a.size(), b.size());
        for (size_t i = 0; i < n; i++)
            if (a[i] != b[i]) {
                std::printf("  first diff at %zu: old %08x new %08x\n", i, a[i], b[i]);
                break;
            }
    }
}

/* Old full pipeline for an indexed draw: build_range_old per range, then
 * expand. Returns expanded indices + restart flag + topo. */
static void old_indexed(uint32_t prim, bool u16, bool restart_on, uint32_t restart_value,
                        uint32_t base_index, const uint8_t* guest, uint32_t span,
                        std::vector<uint32_t>& out, bool& restart, Topo& topo) {
    std::vector<uint32_t> raw;
    build_range_old(guest, span, u16, restart_on, restart_value, base_index, raw);
    topo = expand_old(prim, raw, out, restart);
}

/* New full pipeline: single fused pass straight to the output buffer. */
static void new_indexed(uint32_t prim, bool u16, bool restart_on, uint32_t restart_value,
                        uint32_t base_index, const uint8_t* guest, uint32_t span,
                        std::vector<uint32_t>& out, bool& restart, Topo& topo,
                        uint32_t& vmin, uint32_t& vmax) {
    static thread_local std::vector<uint32_t> buf;
    buf.resize(size_t(span) * 2 + 16);
    uint32_t n = convert_indices_new(guest, span, u16, restart_on, restart_value, base_index,
                                     prim, buf.data(), uint32_t(buf.size()), vmin, vmax, restart, topo);
    out.assign(buf.begin(), buf.begin() + n);
}

static void run_indexed_case(uint32_t prim, bool u16, bool restart_on, uint32_t restart_value,
                             uint32_t base_index, const std::vector<uint32_t>& vals, bool check_minmax) {
    static int case_no = 0;
    const int my_case = case_no++;
    std::vector<uint8_t> guest;
    if (u16) {
        guest.resize(vals.size() * 2);
        for (size_t i = 0; i < vals.size(); i++) {
            uint16_t w = __builtin_bswap16(uint16_t(vals[i]));
            std::memcpy(&guest[i * 2], &w, 2);
        }
    } else {
        guest.resize(vals.size() * 4);
        for (size_t i = 0; i < vals.size(); i++) {
            uint32_t w = __builtin_bswap32(vals[i]);
            std::memcpy(&guest[i * 4], &w, 4);
        }
    }
    std::vector<uint32_t> a, b;
    bool ra = false, rb = false;
    Topo ta, tb;
    old_indexed(prim, u16, restart_on, restart_value, base_index, guest.data(), uint32_t(vals.size()), a, ra, ta);
    uint32_t vmin = ~0u, vmax = 0;
    new_indexed(prim, u16, restart_on, restart_value, base_index, guest.data(), uint32_t(vals.size()), b, rb, tb, vmin, vmax);
    if (ta != tb) {
        char buf[128];
        std::snprintf(buf, sizeof buf, "prim %u old %d new %d outsize %zu", prim, int(ta), int(tb), a.size());
        fail("topo mismatch", buf);
    }
    if (ra != rb) {
        char buf[128];
        std::snprintf(buf, sizeof buf, "prim %u restart %d vs %d", prim, ra, rb);
        fail("restart flag", buf);
    }
    check_vec("indexed", a, b);
    if (check_minmax && !a.empty()) {
        uint32_t lo = ~0u, hi = 0;
        vminmax_old(a.data(), a.size(), lo, hi);
        if (lo != vmin || hi != vmax) {
            char buf[256];
            std::snprintf(buf, sizeof buf, "case %d prim %u u16 %d restart %d rv %u base %u n %zu minmax old [%u,%u] new [%u,%u]", my_case, prim, u16, restart_on, restart_value, base_index, vals.size(), lo, hi, vmin, vmax);
            fail("minmax", buf);
            if (g_fail <= 3) {
                std::printf("  vals:");
                for (size_t i = 0; i < vals.size() && i < 40; i++) std::printf(" %u", vals[i]);
                std::printf("\n  old out:");
                for (size_t i = 0; i < a.size() && i < 40; i++) std::printf(" %u", a[i]);
                std::printf("\n  new out:");
                for (size_t i = 0; i < b.size() && i < 40; i++) std::printf(" %u", b[i]);
                std::printf("\n");
            }
        }
    }
}

static void run_raw_case(uint32_t prim, const std::vector<uint32_t>& raw, bool via_inline) {
    std::vector<uint32_t> a;
    bool ra = false;
    Topo ta = expand_old(prim, raw, a, ra);
    std::vector<uint32_t> b(raw.size() * 2 + 16);
    uint32_t vmin = ~0u, vmax = 0;
    bool rb = false;
    Topo tb;
    uint32_t n = convert_raw_new(raw.data(), uint32_t(raw.size()), prim, b.data(), uint32_t(b.size()), vmin, vmax, rb, tb);
    b.resize(n);
    if (ta != tb) fail("raw topo", "");
    if (ra != rb) {
        char buf[128];
        std::snprintf(buf, sizeof buf, "prim %u raw restart %d vs %d via_inline=%d", prim, ra, rb, via_inline);
        fail("raw restart flag", buf);
    }
    check_vec(via_inline ? "inline-raw" : "raw", a, b);
}

int main() {
    /* ---- exhaustive small indexed cases ---- */
    const uint32_t restart_vals[] = {0xFFFFu, 3u, 0u};
    const uint32_t bases[] = {0u, 5u, 0x1234u};
    const bool u16s[] = {true, false};
    for (uint32_t prim = 1; prim <= 10; prim++) {
        for (uint32_t n = 0; n <= 9; n++) {
            std::vector<uint32_t> vals;
            for (uint32_t i = 0; i < n; i++) vals.push_back(i);
            for (bool u16 : u16s)
                for (uint32_t rv : restart_vals)
                    for (uint32_t base : bases)
                        for (int ron = 0; ron < 2; ron++) {
                            if (u16 && rv > 0xFFFF) continue;
                            run_indexed_case(prim, u16, ron != 0, rv, base, vals, true);
                        }
        }
        /* values containing the restart value at every position */
        for (uint32_t pos = 0; pos < 8; pos++) {
            std::vector<uint32_t> vals;
            for (uint32_t i = 0; i < 8; i++) vals.push_back(i == pos ? 0xFFFFu : i);
            for (bool u16 : u16s)
                for (uint32_t ron = 0; ron < 2; ron++)
                    run_indexed_case(prim, u16, ron != 0, 0xFFFFu, 7, vals, true);
        }
        /* repeated values (degenerate triangles) */
        {
            std::vector<uint32_t> vals = {4, 4, 4, 2, 2, 9, 9, 9, 4};
            for (bool u16 : u16s) run_indexed_case(prim, u16, true, 0xFFFFu, 3, vals, true);
        }
    }
    /* prims outside 1..10 must fail identically */
    for (uint32_t prim : {0u, 11u, 255u}) {
        std::vector<uint32_t> vals = {0, 1, 2, 3};
        run_indexed_case(prim, true, false, 0xFFFFu, 0, vals, false);
    }
    /* restart value > 0xFFFF with u16: restart disabled in old code */
    {
        std::vector<uint32_t> vals = {1, 2, 3, 4};
        run_indexed_case(6, true, true, 0x1FFFFu, 0, vals, true);
        run_indexed_case(6, false, true, 0x1FFFFu, 0, vals, true);
    }

    /* ---- non-indexed ranges + inline identity (raw path) ---- */
    for (uint32_t prim = 1; prim <= 10; prim++) {
        for (uint32_t cnt = 0; cnt <= 8; cnt++) {
            std::vector<uint32_t> raw;
            build_inline_old(cnt, raw);
            run_raw_case(prim, raw, true);
            /* two sequential ranges -> RESTART between them */
            std::vector<std::pair<uint32_t, uint32_t>> ranges = {{0, cnt}, {0, cnt}};
            std::vector<uint32_t> raw2;
            build_nonindexed_old(ranges, raw2);
            run_raw_case(prim, raw2, false);
            /* ARRAY_ELEMENT-style raw vector with an embedded sentinel */
            std::vector<uint32_t> raw3;
            for (uint32_t i = 0; i < cnt; i++) raw3.push_back(i + 10);
            if (cnt > 2) raw3[cnt / 2] = RESTART;
            run_raw_case(prim, raw3, false);
            /* leading/trailing sentinels */
            std::vector<uint32_t> raw4 = {RESTART};
            for (uint32_t i = 0; i < cnt; i++) raw4.push_back(i);
            raw4.push_back(RESTART);
            run_raw_case(prim, raw4, false);
        }
    }

    /* ---- randomised large cases (realistic draw sizes) ---- */
    std::mt19937 rng(12345);
    for (int trial = 0; trial < 400; trial++) {
        uint32_t prim = 1 + rng() % 10;
        uint32_t n = rng() % 3000;
        uint32_t maxv = 1 + rng() % 5000;
        std::vector<uint32_t> vals(n);
        for (auto& v : vals) v = rng() % maxv;
        uint32_t rv = rng() % 4 == 0 ? uint32_t(rng() % maxv) : 0xFFFFu;
        bool u16 = (rng() & 1) != 0;
        if (u16 && rv > 0xFFFF) rv = 0xFFFF;
        run_indexed_case(prim, u16, rng() & 1, rv, rng() % 1000, vals, true);
    }
    for (int trial = 0; trial < 200; trial++) {
        uint32_t prim = 1 + rng() % 10;
        uint32_t n = rng() % 3000;
        std::vector<uint32_t> raw(n);
        for (auto& v : raw) v = rng() % 8 == 0 ? RESTART : rng() % 5000;
        run_raw_case(prim, raw, false);
    }

    /* ---- multi-range indexed draws (renderer adapter semantics) ----
     * Old: build_indices inserts RESTART between ranges, expand joins
     * strip/fan/loop segments with one sentinel. New: per-range fused
     * conversion joined the same way. Replicated here exactly as
     * build_indices_fused does it. */
    for (uint32_t prim : {1u, 3u, 5u, 6u, 7u, 8u}) {
        std::vector<std::vector<uint32_t>> ranges = {{0, 1, 2, 3, 4}, {10, 11, 12}, {}, {20, 21, 22, 23}};
        std::vector<uint8_t> guest;
        for (auto& r : ranges) for (uint32_t v : r) { uint16_t w = __builtin_bswap16(uint16_t(v)); guest.resize(guest.size() + 2); std::memcpy(&guest[guest.size() - 2], &w, 2); }
        /* old pipeline */
        std::vector<uint32_t> raw;
        {
            uint32_t off = 0;
            for (auto& r : ranges) {
                if (!r.empty()) build_range_old(guest.data() + off * 2, uint32_t(r.size()), true, false, 0xFFFF, 0, raw);
                off += uint32_t(r.size());
            }
        }
        std::vector<uint32_t> a;
        bool ra = false;
        Topo ta = expand_old(prim, raw, a, ra);
        /* new pipeline (mirrors build_indices_fused range join) */
        std::vector<uint32_t> b;
        {
            std::vector<uint32_t> buf(4096);
            uint32_t written = 0;
            bool restart_out = false;
            bool pending = false;
            rsxidx::Topo t = Topo::Unknown;
            uint32_t off = 0;
            for (auto& r : ranges) {
                if (r.empty()) continue;
                uint32_t vlo = ~0u, vhi = 0;
                bool rrst = false;
                rsxidx::Topo rt;
                uint32_t join = (written && pending) ? 1 : 0;
                if (join) { buf[written] = RESTART; restart_out = true; }
                uint32_t n = convert_indices_new(guest.data() + off * 2, uint32_t(r.size()), true, false, 0xFFFF, 0, prim, buf.data() + written + join, 4096 - written - join, vlo, vhi, rrst, rt);
                if (n) {
                    written += join + n;
                    pending = (rt == Topo::TriStrip || rt == Topo::TriFan || rt == Topo::LineStrip || rt == Topo::LineLoop);
                    if (rrst) restart_out = true;
                    t = rt;
                }
                off += uint32_t(r.size());
            }
            b.assign(buf.begin(), buf.begin() + written);
            (void)t; (void)restart_out;
        }
        if (ta == Topo::Unknown || a.empty()) continue;
        check_vec("multi-range indexed", a, b);
    }

    /* ---- attribute decode parity (bit-exact on floats via memcmp) ---- */
    std::mt19937 arng(999);
    std::vector<uint8_t> abuf(256 * 32 + 64);
    for (auto& byte : abuf) byte = uint8_t(arng());
    for (uint32_t type = 0; type < 8; type++) {
        for (uint32_t size = 0; size <= 5; size++) {
            for (uint32_t stride_trial = 0; stride_trial < 3; stride_trial++) {
                uint32_t stride = stride_trial == 0 ? 0 : (size * 2 + 4);
                if (type == 2) stride = stride_trial == 0 ? 0 : size * 4 + 8;
                uint32_t count = 1 + arng() % 200;
                std::vector<float> a(count * 4), b(count * 4);
                /* decode_vertices reads stride>=1 in practice; stride 0 -> use 16 */
                uint32_t st = stride ? stride : 16;
                decode_vertices_old(type, size, abuf.data(), st, count, a.data());
                decode_vertices_new(type, size, abuf.data(), st, count, b.data());
                if (std::memcmp(a.data(), b.data(), count * 4 * 4) != 0) {
                    char buf[128];
                    std::snprintf(buf, sizeof buf, "type %u size %u stride %u", type, size, st);
                    fail("attr decode", buf);
                    for (uint32_t i = 0; i < count * 4; i++)
                        if (std::memcmp(&a[i], &b[i], 4) != 0) {
                            std::printf("  elem %u: old %a new %a\n", i, a[i], b[i]);
                            break;
                        }
                }
            }
        }
    }
    /* type 5 specifically with wide values (negative 16-bit) */
    for (uint32_t size = 1; size <= 4; size++) {
        std::vector<uint8_t> buf(size * 2 * 64, 0);
        for (size_t i = 0; i < buf.size(); i += 2) {
            int16_t v = int16_t(arng());
            uint16_t w = __builtin_bswap16(uint16_t(v));
            std::memcpy(&buf[i], &w, 2);
        }
        std::vector<float> a(64 * 4), b(64 * 4);
        decode_vertices_old(5, size, buf.data(), size * 2, 64, a.data());
        decode_vertices_new(5, size, buf.data(), size * 2, 64, b.data());
        if (std::memcmp(a.data(), b.data(), 64 * 4 * 4) != 0) fail("attr type5 wide", "");
    }

    /* ---- bswap stream parity ---- */
    for (size_t words : {size_t(0), size_t(1), size_t(3), size_t(4), size_t(5), size_t(100), size_t(4096)}) {
        std::vector<uint32_t> src(words);
        for (auto& w : src) w = arng();
        std::vector<uint8_t> a(words * 4), b(words * 4);
        bswap_stream_old(src.data(), a.data(), words);
        bswap_stream_new(src.data(), b.data(), words);
        if (a != b) fail("bswap stream", "");
    }

    if (g_fail) {
        std::printf("index_parity: %d FAILURES\n", g_fail);
        return 1;
    }
    std::printf("index_parity: ALL OK\n");
    return 0;
}
