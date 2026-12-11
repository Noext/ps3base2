/* ps3base -- no HLE handler may be registered twice.
 *
 * HLE_FUNC(module, name) registers into a std::map keyed by "module::name", and
 * the assignment is `registry()[key] = fn`: the LAST registration wins. Two
 * macros on one key therefore compile, link and run -- with the winner decided
 * by static-initialisation order across translation units, which is to say by
 * the order the linker happened to lay the object files out.
 *
 * That is not hypothetical. np.cpp carried ten sceNpTrophy handlers written in an
 * earlier session while sceNpTrophy.cpp carried the real ones: eight were the
 * same functions. Which set answered a given call depended on link order, and
 * the stubs would have answered sceNpTrophyInit with CELL_OK without ever
 * calling manager().init(), so the real GetRequiredDiskSpace would then have
 * returned NOT_INITIALIZED. np.cpp's own comment records the same collision for
 * sceNpCommerce2, fixed there by moving the handlers out; sceNpTrophy was
 * missed.
 *
 * This test is the general form of that fix: scan every HLE source, collect the
 * (module, name) pairs, and fail on a repeat. It needs no guest and no build of
 * the handlers -- the registration is in the source.
 */
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

int g_fail = 0;

/* Crude and sufficient: HLE_FUNC(module, name) always has this shape. */
void scan(const std::string& path, const std::string& text,
          std::map<std::string, std::vector<std::string>>& seen) {
    const std::string key = "HLE_FUNC(";
    for (size_t i = text.find(key); i != std::string::npos; i = text.find(key, i + 1)) {
        size_t p = i + key.size();
        size_t comma = text.find(',', p);
        if (comma == std::string::npos) continue;
        size_t close = text.find(')', comma);
        if (close == std::string::npos) continue;
        std::string mod = text.substr(p, comma - p);
        std::string fn = text.substr(comma + 1, close - comma - 1);
        auto trim = [](std::string s) {
            size_t a = s.find_first_not_of(" \t\n\r");
            size_t b = s.find_last_not_of(" \t\n\r");
            return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
        };
        mod = trim(mod);
        fn = trim(fn);
        if (mod.empty() || fn.empty()) continue;
        seen[mod + "::" + fn].push_back(fs::path(path).filename().string());
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: hle_unique <source-dir>\n"); return 2; }
    const fs::path dir = fs::path(argv[1]) / "runtime" / "src" / "hle";
    std::map<std::string, std::vector<std::string>> seen;
    int files = 0;
    for (const auto& e : fs::directory_iterator(dir)) {
        if (e.path().extension() != ".cpp") continue;
        std::ifstream in(e.path());
        if (!in) continue;
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        scan(e.path().string(), text, seen);
        files++;
    }
    if (!files) { std::printf("FAIL: no HLE sources under %s\n", dir.string().c_str()); return 1; }

    int dups = 0;
    for (const auto& [key, where] : seen) {
        if (where.size() < 2) continue;
        std::printf("FAIL: %s is registered %zu times:", key.c_str(), where.size());
        for (const auto& w : where) std::printf(" %s", w.c_str());
        std::printf("\n");
        dups++;
    }
    if (dups) { std::printf("%d duplicate handler(s)\n", dups); return 1; }
    std::printf("ok: %zu handlers, no duplicates, across %d files\n", seen.size(), files);
    return 0;
}