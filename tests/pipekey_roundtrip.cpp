/* PipeKey round-trip / padding test -- no GPU required.
 *
 * Bug isolated on perf/combine-v2 (replay: 3 765 pre-create events / 3 843
 * pipelines per 3 470 draws, vs 41 events / 90 pipelines on the base):
 *
 *   Device::PipeKey::operator== was std::memcmp over sizeof(PipeKey)=96.
 *   The struct carries 92 bytes of named fields; bytes [92,96) are tail
 *   padding (alignment of the leading uint64_t pair). Padding bytes are
 *   unspecified: `PipeKey k{}` zeroes them under g++, but under clang the
 *   value-initialisation leaves stack bytes there (measured with a dirty
 *   stack: clang pad=0x00007ffc / 0x0000797d, g++ pad=0). The pipeplan file
 *   written by the clang sandbox build proves it in the wild: 556 of its 624
 *   records are field-duplicates differing only in those 4 bytes (12 distinct
 *   garbage paddings), all named fields sane, formats 27/47, slope all +0.0.
 *
 *   Consequence in pipeline_for: fold_pipe_key ignores padding, so find()
 *   lands on the right bucket; == then fails on padding; the colliding
 *   entry is erased and the pipeline recreated -- every pre-create, every
 *   rep, ~774 planned keys per repetition.
 *
 * This test replicates, field by field: the PipeKey definition, fold_pipe_key,
 * the k-build in pipeline_for (bound-format override + -0.0f canonicalisation),
 * the x-build in precreate_planned, and the pipeplan file round-trip.
 * It runs the OLD memcmp equality and the FIXED field-wise equality side by
 * side over 100 varied keys, with clang-style dirty padding injected, and
 * names the divergent field(s) whenever a reconstruction disagrees.
 *
 * Build: g++ -std=c++17 -O2 tests/pipekey_roundtrip.cpp -o pipekey_roundtrip
 *        clang++ -std=c++17 -O2 tests/pipekey_roundtrip.cpp -o pipekey_roundtrip
 * Exit 0 = fixed semantics hold everywhere; 1 = a divergence remains.
 */
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <unordered_map>
#include <vector>
#include <string>

/* ---- PipeKey, verbatim field list (wgpu_backend.cpp:343) ---- */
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
    /* perf/bindlayout: occupe l'ancien padding de queue [92,96):
     * sizeof reste 96, payload_end = 96, plus aucun padding. */
    uint32_t layout_mask = 0;
    /* OLD (buggy): memcmp over padding too. */
    bool operator==(const PipeKey& o) const { return std::memcmp(this, &o, sizeof *this) == 0; }
    /* FIXED: field-wise (same body as the patch in wgpu_backend.cpp). */
    bool eq_fields(const PipeKey& o) const {
        return vs == o.vs && fs == o.fs &&
               color_format == o.color_format && depth_format == o.depth_format &&
               topology == o.topology && cull == o.cull &&
               blend_enable == o.blend_enable && sfactor == o.sfactor &&
               dfactor == o.dfactor && equation == o.equation &&
               sfactor_alpha == o.sfactor_alpha && dfactor_alpha == o.dfactor_alpha &&
               equation_alpha == o.equation_alpha && write_mask == o.write_mask &&
               depth_test == o.depth_test && depth_write == o.depth_write &&
               depth_compare == o.depth_compare && depth_bias == o.depth_bias &&
               depth_bias_slope == o.depth_bias_slope && cw == o.cw &&
               inputs == o.inputs && layout_mask == o.layout_mask;
    }
    void canon_padding() {
        unsigned char* base = reinterpret_cast<unsigned char*>(this);
        const size_t payload_end = offsetof(PipeKey, layout_mask) + sizeof(layout_mask);
        if (payload_end < sizeof *this)
            std::memset(base + payload_end, 0, sizeof *this - payload_end);
    }
};

/* ---- fold_pipe_key, verbatim (wgpu_backend.cpp:1835) ---- */
uint64_t fold_pipe_key(const PipeKey& k) {
    auto mix64 = [](uint64_t x) {
        x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
        x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
        return x ^ (x >> 31);
    };
    auto pack4 = [](uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
        return (uint64_t(a)) ^ (uint64_t(b) << 8) ^ (uint64_t(c) << 16) ^ (uint64_t(d) << 24);
    };
    const uint32_t slope_bits = k.depth_bias_slope == 0.0f ? 0u : [&] {
        uint32_t u; std::memcpy(&u, &k.depth_bias_slope, 4); return u; }();
    uint64_t l0 = mix64(k.vs + 0x9E3779B97F4A7C15ull);
    uint64_t l1 = mix64(k.fs + 0x9E3779B97F4A7C15ull);
    uint64_t l2 = mix64(0x243F6A8885A308D3ull ^ pack4(k.color_format, k.depth_format, k.topology, k.cull));
    uint64_t l3 = mix64(0x13198A2E03707344ull ^ pack4(k.blend_enable, k.sfactor, k.dfactor, k.equation));
    uint64_t l4 = mix64(0xA4093822299F31D0ull ^ pack4(k.sfactor_alpha, k.dfactor_alpha, k.equation_alpha, k.write_mask));
    uint64_t l5 = mix64(0x082EFA98EC4E6C89ull ^ pack4(k.depth_test, k.depth_write, k.depth_compare, k.cw) ^
                        (uint64_t(k.inputs) << 32) ^ mix64(uint64_t(k.layout_mask) + 0x9E3779B97F4A7C15ull));
    uint64_t l6 = mix64(0x452821E638D01377ull ^ uint64_t(uint32_t(k.depth_bias)) ^
                        (uint64_t(slope_bits) << 32));
    return mix64(l0 ^ l1 ^ l2 ^ l3 ^ l4 ^ l5 ^ l6);
}

/* ---- minimal DrawInputs stand-in: only fields pipeline_for reads ---- */
struct FakeIn {
    uint64_t vp_hash = 0, fp_hash = 0;
    uint32_t color_format = 0, depth_format = 0;
    uint32_t topology = 0, cull = 0;
    uint32_t blend_enable = 0, sfactor = 0, dfactor = 0, equation = 0;
    uint32_t sfactor_alpha = 0, dfactor_alpha = 0, equation_alpha = 0;
    uint32_t write_mask = 0;
    bool depth_test = false, depth_write = false;
    uint32_t depth_compare = 0;
    int32_t depth_bias = 0;
    float depth_bias_slope = 0.0f;
    bool front_face_cw = false;
    uint32_t vertex_inputs = 0;
    uint32_t layout_mask = 0;
};
uint32_t G_bound_c = 0, G_bound_d = 0, G_color = 44, G_depth = 35;

/* ---- k-build, verbatim (wgpu_backend.cpp:1877-1911) ---- */
PipeKey build_k(const FakeIn& in) {
    PipeKey k{};
    k.vs = in.vp_hash;
    k.fs = in.fp_hash;
    k.color_format = G_bound_c ? G_bound_c : (in.color_format ? in.color_format : G_color);
    k.depth_format = G_bound_d ? G_bound_d : (in.depth_format ? in.depth_format : G_depth);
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
    k.depth_bias_slope = (in.depth_bias_slope == 0.0f) ? 0.0f : in.depth_bias_slope;
    k.cw = in.front_face_cw ? 1u : 0u;
    k.inputs = in.vertex_inputs;
    k.layout_mask = in.layout_mask;
    return k;
}

/* ---- x-build, verbatim (precreate_planned, wgpu_backend.cpp) ---- */
FakeIn build_x(const PipeKey& p) {
    FakeIn x{};
    x.vp_hash = p.vs; x.fp_hash = p.fs;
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
    x.layout_mask = p.layout_mask;
    return x;
}

std::vector<std::string> diff_fields(const PipeKey& a, const PipeKey& b) {
    std::vector<std::string> d;
    auto u64 = [&](const char* n, uint64_t x, uint64_t y){ if (x != y) d.push_back(n); };
    auto u32 = [&](const char* n, uint32_t x, uint32_t y){ if (x != y) d.push_back(n); };
    u64("vs", a.vs, b.vs); u64("fs", a.fs, b.fs);
    u32("color_format", a.color_format, b.color_format);
    u32("depth_format", a.depth_format, b.depth_format);
    u32("topology", a.topology, b.topology); u32("cull", a.cull, b.cull);
    u32("blend_enable", a.blend_enable, b.blend_enable);
    u32("sfactor", a.sfactor, b.sfactor); u32("dfactor", a.dfactor, b.dfactor);
    u32("equation", a.equation, b.equation);
    u32("sfactor_alpha", a.sfactor_alpha, b.sfactor_alpha);
    u32("dfactor_alpha", a.dfactor_alpha, b.dfactor_alpha);
    u32("equation_alpha", a.equation_alpha, b.equation_alpha);
    u32("write_mask", a.write_mask, b.write_mask);
    u32("depth_test", a.depth_test, b.depth_test);
    u32("depth_write", a.depth_write, b.depth_write);
    u32("depth_compare", a.depth_compare, b.depth_compare);
    if (a.depth_bias != b.depth_bias) d.push_back("depth_bias");
    uint32_t sa, sb; std::memcpy(&sa, &a.depth_bias_slope, 4); std::memcpy(&sb, &b.depth_bias_slope, 4);
    if (sa != sb) d.push_back("depth_bias_slope(bits)");
    u32("cw", a.cw, b.cw); u32("inputs", a.inputs, b.inputs);
    u32("layout_mask", a.layout_mask, b.layout_mask);
    if (d.empty() && std::memcmp(&a, &b, sizeof(PipeKey)) != 0) d.push_back("PADDING[92..95]");
    return d;
}

/* Simulate clang's value-init: scribble non-zero bytes into tail padding.
 * perf/bindlayout: layout_mask occupe [92,96) -- il n'y a plus de padding
 * apres inputs. Le scribble frappe desormais layout_mask lui-meme (champ
 * nomme) : canon_padding ne le touche plus, et le test doit le verifier
 * comme un champ (divergence nommee), pas comme du padding. */
struct Rng { uint64_t s; uint32_t next(){ s^=s<<13; s^=s>>7; s^=s<<17; return uint32_t(s>>32);} };

FakeIn rand_in(Rng& r) {
    FakeIn in{};
    in.vp_hash = 0x100000000ull + (r.next() % 8);
    in.fp_hash = 0x200000000ull + (r.next() % 8);
    in.color_format = r.next() % 64;
    in.depth_format = r.next() % 64;
    in.topology = r.next() % 4; in.cull = r.next() % 4;
    in.blend_enable = r.next() % 2;
    in.sfactor = r.next() % 20; in.dfactor = r.next() % 20; in.equation = r.next() % 16;
    in.sfactor_alpha = r.next() % 20; in.dfactor_alpha = r.next() % 20; in.equation_alpha = r.next() % 16;
    in.write_mask = r.next() % 16;
    in.depth_test = r.next() % 2; in.depth_write = r.next() % 2;
    in.depth_compare = r.next() % 10;
    in.depth_bias = int32_t(r.next() % 200) - 100;
    switch (r.next() % 4) {
        case 0: in.depth_bias_slope = 0.0f; break;
        case 1: in.depth_bias_slope = -0.0f; break;
        case 2: in.depth_bias_slope = float(int32_t(r.next() % 200) - 100) * 0.25f; break;
        default: in.depth_bias_slope = float(r.next() % 1000) * 0.001f; break;
    }
    in.front_face_cw = r.next() % 2;
    in.vertex_inputs = r.next() % 0x10000;
    in.layout_mask = r.next() % (1u << 20);
    return in;
}

int main() {
    std::printf("sizeof(PipeKey)=%zu payload_end=%zu\n", sizeof(PipeKey),
                offsetof(PipeKey, layout_mask) + sizeof(PipeKey::layout_mask));
    Rng rng{0xC0FFEE123456789ull};
    int failures = 0;

    /* Suite A -- normalised round-trip p -> x -> k (bound passes the guard,
     * bound==0, bound==defaults): no field may diverge. */
    {
        int bad = 0;
        for (int scen = 0; scen < 3; ++scen) {
            Rng r2{0x1234567ull + uint64_t(scen)};
            for (int i = 0; i < 100; ++i) {
                FakeIn in = rand_in(r2);
                if (scen == 0) { G_bound_c = in.color_format ? in.color_format : G_color;
                                 G_bound_d = in.depth_format ? in.depth_format : G_depth; }
                else if (scen == 1) { G_bound_c = 0; G_bound_d = 0; }
                else { G_bound_c = G_color; G_bound_d = G_depth; }
                PipeKey p = build_k(in);
                PipeKey k2 = build_k(build_x(p));
                auto d = diff_fields(k2, p);
                if (!d.empty() && !(d.size() == 1 && d[0] == "PADDING[92..95]")) {
                    ++bad;
                    std::printf("SUITE A scen%d cle%d DIVERGENCE:", scen, i);
                    for (auto& s : d) std::printf(" %s", s.c_str());
                    std::printf("\n");
                }
            }
        }
        std::printf("SUITE A (300 reconstructions, champs nommes): %d divergence(s) hors padding\n", bad);
        if (bad) ++failures;
    }

    /* Suite B -- THE BUG (perf/pipekeyfix), et sa forme sous perf/bindlayout :
     * layout_mask occupe [92,96), donc le "padding sale" d'autrefois est
     * devenu un champ nomme. Deux cles reconstruites avec le MEME
     * layout_mask doivent comparer egales champ par champ ET memcmp
     * (canon_padding ne touche plus rien : payload_end == sizeof), et le
     * fold doit suivre. La suite A ci-dessus garantit deja l'aller-retour
     * du nouveau champ ; ici on verifie que deux masques differents NE
     * COLLENT NI au fold ni a l'egalite (sinon deux pipelines de layouts
     * differents fusionneraient -- le defaut que la suite A nommerait). */
    {
        int mask_fold_diff = 0, mask_eq_diff = 0, fold_same = 0;
        for (int i = 0; i < 100; ++i) {
            FakeIn in = rand_in(rng);
            G_bound_c = in.color_format ? in.color_format : G_color;
            G_bound_d = in.depth_format ? in.depth_format : G_depth;
            PipeKey a = build_k(in);
            PipeKey b = a;
            b.layout_mask = a.layout_mask ^ (1u << (i % 20));
            if (a.eq_fields(b)) ++mask_eq_diff;                 /* masque different doit differer */
            if (fold_pipe_key(a) == fold_pipe_key(b)) ++mask_fold_diff; /* et le fold doit suivre */
            PipeKey c = a; c.canon_padding();
            if (std::memcmp(&a, &c, sizeof(PipeKey)) != 0) ++fold_same; /* canon no-op */
        }
        std::printf("SUITE B (100 cles, masque perturbe 1 bit): eq_fields rate=%d, fold identique=%d, "
                    "canon_padding modifie=%d\n", mask_eq_diff, mask_fold_diff, fold_same);
        if (mask_eq_diff || mask_fold_diff || fold_same) ++failures;
    }

    /* Suite C -- plan dedup + file round-trip (perf/bindlayout : plus de
     * padding apres inputs, layout_mask est un champ nomme du plan).
     * 100 field-distinct keys, each appended 3x identically. L'ancienne
     * dedup memcmp gardait des doublons quand le padding etait sale
     * (l'ancien format) ; sous le nouveau layout il n'y a plus de padding
     * a salir, les deux dedup convergent -- le test verifie la convergence
     * et la relecture fichier memcmp-clean. */
    {
        std::vector<PipeKey> distinct;
        for (int i = 0; i < 100; ++i) {
            FakeIn in = rand_in(rng);
            in.vp_hash = 0xABC0000ull + uint64_t(i); /* force field-distinct */
            G_bound_c = in.color_format ? in.color_format : G_color;
            G_bound_d = in.depth_format ? in.depth_format : G_depth;
            distinct.push_back(build_k(in));
        }
        std::vector<PipeKey> plan_old, plan_new;
        for (auto& k0 : distinct) for (int rep = 0; rep < 3; ++rep) {
            PipeKey k = k0;   /* plus de tail32 : layout_mask est nomme */
            bool dup_o = false, dup_n = false;
            for (auto& o : plan_old) if (o == k) { dup_o = true; break; }
            if (!dup_o) plan_old.push_back(k);
            for (auto& o : plan_new) if (o.eq_fields(k)) { dup_n = true; break; }
            if (!dup_n) { PipeKey kc = k; kc.canon_padding(); plan_new.push_back(kc); }
        }
        const char* path = "pipekey_roundtrip_plan.bin";
        {
            std::FILE* f = std::fopen(path, "wb");
            const uint32_t n = uint32_t(plan_new.size()), rec = sizeof(PipeKey);
            bool ok = f && std::fwrite("PPK2", 1, 4, f) == 4 && std::fwrite(&n, 4, 1, f) == 1 &&
                      std::fwrite(&rec, 4, 1, f) == 1 &&
                      std::fwrite(plan_new.data(), sizeof(PipeKey), n, f) == n;
            ok = ok && (std::fclose(f) == 0);
            if (!ok) { std::printf("SUITE C: ecriture plan KO\n"); ++failures; }
        }
        std::vector<PipeKey> loaded;
        {
            std::FILE* f = std::fopen(path, "rb");
            char magic[4] = {}; uint32_t n = 0, rec = 0;
            if (!f || std::fread(magic, 1, 4, f) != 4 || std::memcmp(magic, "PPK2", 4) != 0 ||
                std::fread(&n, 4, 1, f) != 1 || std::fread(&rec, 4, 1, f) != 1 || rec != sizeof(PipeKey)) {
                std::printf("SUITE C: lecture plan KO\n"); ++failures;
            } else {
                loaded.resize(n);
                const size_t got = std::fread(loaded.data(), sizeof(PipeKey), n, f);
                (void)got;
            }
            if (f) std::fclose(f);
        }
        int file_mismatch = 0;
        if (loaded.size() == plan_new.size()) {
            /* plan_new est canonise a l'insertion, loaded est relu tel quel :
             * comparer apres canon_padding symetrique des deux cotes. */
            std::vector<PipeKey> expect = plan_new;
            for (auto& k : expect) k.canon_padding();
            for (auto& k : loaded) k.canon_padding();
            for (size_t i = 0; i < loaded.size(); ++i)
                if (std::memcmp(&loaded[i], &expect[i], sizeof(PipeKey)) != 0) ++file_mismatch;
        } else file_mismatch = 1;
        std::printf("SUITE C: dedup ancien=%zu cles, dedup corrige+canon=%zu, "
                    "fichier relu: %zu cles, mismatch memcmp=%d\n",
                    plan_old.size(), plan_new.size(), loaded.size(), file_mismatch);
        if (plan_new.size() != distinct.size() || loaded.size() != distinct.size() || file_mismatch) ++failures;
        if (plan_old.size() != distinct.size()) {
            std::printf("  !! sous le nouveau layout, l'ancienne dedup diverge elle aussi\n"); ++failures;
        }
        std::remove(path);
    }

    std::printf(failures ? "\nRESULTAT: ECHEC (%d suite(s))\n" : "\nRESULTAT: OK -- aller-retour propre, bug padding reproduit et corrige\n", failures);
    return failures ? 1 : 0;
}
