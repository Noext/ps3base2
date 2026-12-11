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
#include <cctype>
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

/* Record one (module, name) pair. The two forms below hand their arguments in
 * raw and are trimmed here, so each parser stays about its own syntax. */
void add(std::map<std::string, std::vector<std::string>>& seen,
         const std::string& path, std::string mod, std::string fn) {
    auto trim = [](std::string s) {
        size_t a = s.find_first_not_of(" \t\n\r");
        size_t b = s.find_last_not_of(" \t\n\r");
        return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    };
    mod = trim(mod);
    fn = trim(fn);
    if (mod.empty() || fn.empty()) return;
    seen[mod + "::" + fn].push_back(fs::path(path).filename().string());
}

/* HLE_FUNC(module, name) -- the body form. */
void scan_func(const std::string& line, const std::string& path,
               std::map<std::string, std::vector<std::string>>& seen) {
    const std::string key = "HLE_FUNC(";
    for (size_t i = line.find(key); i != std::string::npos; i = line.find(key, i + 1)) {
        size_t p = i + key.size();
        size_t comma = line.find(',', p);
        if (comma == std::string::npos) continue;
        size_t close = line.find(')', comma);
        if (close == std::string::npos) continue;
        add(seen, path, line.substr(p, comma - p), line.substr(comma + 1, close - comma - 1));
    }
}

/* hle::Reg var("module", "name", fn) -- the alias form np.cpp uses to register
 * sys_net's export names. `hle::Reg` with no variable name after it, or whose
 * first two arguments are not string literals, is not a registration. */
void scan_reg(const std::string& line, const std::string& path,
              std::map<std::string, std::vector<std::string>>& seen) {
    const std::string key = "hle::Reg";
    for (size_t i = line.find(key); i != std::string::npos; i = line.find(key, i + 1)) {
        size_t p = i + key.size();
        auto spaces = [&line, &p] {
            while (p < line.size() && (line[p] == ' ' || line[p] == '\t')) p++;
        };
        spaces();
        size_t id = p;
        while (p < line.size() &&
               (std::isalnum(static_cast<unsigned char>(line[p])) || line[p] == '_')) p++;
        if (p == id) continue;
        spaces();
        if (p == line.size() || line[p] != '(') continue;
        p++;
        std::string arg[2];
        bool ok = true;
        for (int a = 0; a < 2 && ok; a++) {
            spaces();
            if (p == line.size() || line[p] != '"') { ok = false; break; }
            size_t q = line.find('"', p + 1);
            if (q == std::string::npos) { ok = false; break; }
            arg[a] = line.substr(p + 1, q - p - 1);
            p = q + 1;
            if (a == 0) {
                spaces();
                if (p == line.size() || line[p] != ',') { ok = false; break; }
                p++;
            }
        }
        if (ok) add(seen, path, arg[0], arg[1]);
    }
}

/* A textual scan reads what is written, not what compiles. The case that
 * matters is a multi-line macro definition: cellCelpEnc's CELP_REFUSAL contains
 * HLE_FUNC(cellCelpEnc, export), where `export` is a parameter name, and the
 * scan counted a handler called "export" that no title can import -- 561 keys
 * against 560 registrations, and net66's module_::export before it.
 *
 * A line that ends in a backslash continues into the next, so every line from
 * the #define to the last continuation belongs to the definition: skip those
 * lines, for both registration forms. Comments are not handled here; a comment
 * that names a registration is reworded at the source (cellVdec's 507th key). */
void scan(const std::string& path, const std::string& text,
          std::map<std::string, std::vector<std::string>>& seen) {
    bool in_macro = false;
    for (size_t start = 0; start <= text.size();) {
        size_t nl = text.find('\n', start);
        const std::string line =
            text.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        size_t last = line.find_last_not_of(" \t\r");
        const bool continues = last != std::string::npos && line[last] == '\\';
        if (!in_macro && !continues) {
            scan_func(line, path, seen);
            scan_reg(line, path, seen);
        }
        in_macro = continues;
        if (nl == std::string::npos) break;
        start = nl + 1;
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