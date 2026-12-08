/* ps3base -- the three defects fixed in cellJpgDec's tail, pinned.
 *
 * The last four handlers of cellImageDec.cpp are the JPG mirrors of the PNG
 * ones, and they had drifted apart in three ways at once:
 *
 *   1. they answered argument errors with 0x80611201, which is
 *      CELL_PNGDEC_ERROR_HEADER -- a code from the NEIGHBOURING module. A title
 *      reading it as a PNG error would take a branch meant for the other format;
 *   2. DecodeData answered CELL_OK for a handle that was not open, telling the
 *      caller a frame had been produced (the fake success the repo forbids);
 *   3. Close answered CELL_OK without releasing the decoded image, so every
 *      open leaked an ImageHandle and its RGBA buffer.
 *
 * refs/rpcs3/.../cellJpgDec.cpp:200-203 returns CELL_JPGDEC_ERROR_FATAL when the
 * sub-handle is missing, and :95-107 releases it in Close.
 *
 * Static, like tests/sync2_contract.cpp: the handlers take a ppu::Context& and
 * the handle table is private to the translation unit.
 */
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int g_fail = 0;

void fail(const char* what, const char* detail = "") {
    std::printf("FAIL: %s%s\n", what, detail);
    ++g_fail;
}

std::string body_of(const std::string& src, const char* module, const char* fn) {
    const std::string key = std::string("HLE_FUNC(") + module + ", " + fn + ")";
    size_t at = src.find(key);
    if (at == std::string::npos) return {};
    size_t open = src.find('{', at);
    if (open == std::string::npos) return {};
    int depth = 0;
    for (size_t i = open; i < src.size(); i++) {
        if (src[i] == '{') depth++;
        else if (src[i] == '}' && --depth == 0) return src.substr(open, i - open + 1);
    }
    return {};
}

bool has(const std::string& body, const char* needle) { return body.find(needle) != std::string::npos; }

/* Comments are stripped before looking for a code. The header of ReadHeader
 * names 0x80611201 on purpose -- it records what the value used to be and why it
 * was wrong -- and a scan that counted prose would forbid the file from
 * explaining its own history. Same lesson as tools/check-error-codes.py. */
std::string strip_comments(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        if (s.compare(i, 2, "//") == 0) {
            while (i < s.size() && s[i] != '\n') i++;
        } else if (s.compare(i, 2, "/*") == 0) {
            i += 2;
            while (i + 1 < s.size() && s.compare(i, 2, "*/") != 0) i++;
            i = (i + 1 < s.size()) ? i + 2 : s.size();
        } else {
            out.push_back(s[i++]);
        }
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: jpgdec_tail <source-dir>\n"); return 2; }
    const std::string path = std::string(argv[1]) + "/runtime/src/hle/cellImageDec.cpp";
    std::ifstream in(path);
    if (!in) { std::printf("FAIL: cannot open %s\n", path.c_str()); return 1; }
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string src = ss.str();

    /* 1. No JPG handler may answer with a PNG code. Everything from
     *    cellJpgDecCreate to the end of the file is JPG territory. */
    const std::string code_src = strip_comments(src);
    const size_t jpg_at = code_src.find("HLE_FUNC(cellJpgDec, cellJpgDecCreate)");
    if (jpg_at == std::string::npos) {
        fail("cellJpgDecCreate not found");
    } else {
        const std::string jpg = code_src.substr(jpg_at);
        if (has(jpg, "0x80611201")) fail("a JPG handler still returns the PNG code 0x80611201");
    }

    /* 2. DecodeData must refuse a handle that is not open, not report success. */
    {
        const std::string b = body_of(src, "cellJpgDec", "cellJpgDecDecodeData");
        if (b.empty()) fail("cellJpgDecDecodeData not found");
        else if (!has(b, "0x80611106")) fail("DecodeData does not answer an unknown handle with FATAL");
    }

    /* 3. Close must release the handle. cellPngDecClose is the reference. */
    {
        const std::string b = body_of(src, "cellJpgDec", "cellJpgDecClose");
        if (b.empty()) fail("cellJpgDecClose not found");
        else if (!has(b, "release_image_handle")) fail("Close does not release the decoded image");
    }
    {
        const std::string b = body_of(src, "cellPngDec", "cellPngDecClose");
        if (!b.empty() && !has(b, "release_image_handle")) fail("cellPngDecClose stopped releasing -- the mirror is now wrong");
    }

    if (g_fail) { std::printf("%d check(s) failed\n", g_fail); return 1; }
    std::printf("ok: cellJpgDec tail pinned\n");
    return 0;
}