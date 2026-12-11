/* ps3base -- the crash report must show every GPR.
 *
 * The report used to print r1 to r5 and stop. A crash whose faulting pointer sat in any other
 * register gave nothing but the fault address, and six candidate explanations were eliminated one
 * run at a time because the register was never shown. It was in the context all along.
 *
 * This test reads the source, the way savedata_guards does: the cost of a wrong report is measured
 * in runs, so the guard belongs where it costs nothing.
 */
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int g_fail = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++g_fail;
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: %s <crash.cpp>\n", argv[0]);
        return 2;
    }
    std::ifstream in(argv[1]);
    if (!in) {
        std::printf("cannot read %s\n", argv[1]);
        return 2;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string src = ss.str();

    /* A loop that walks all 32, rather than a hand-written list that can drift back to six. */
    check(src.find("i < 32") != std::string::npos,
          "the guest dump no longer walks all 32 registers");
    check(src.find("c.gpr[i + 3]") != std::string::npos,
          "the dump does not index gpr[i + 3]") ;
    /* The old shape must be gone: a single line naming r1..r5 and nothing more. */
    check(src.find("r1 0x%llx r2 0x%llx r3 0x%llx r4 0x%llx r5 0x%llx") == std::string::npos,
          "the six-register line is back");
    check(src.find("ctr") != std::string::npos, "ctr is not reported");

    if (g_fail) {
        std::printf("%d check(s) failed\n", g_fail);
        return 1;
    }
    std::printf("ok: the crash report shows all 32 GPRs\n");
    return 0;
}