/* ps3base -- cellFiber : tous les handlers et les 19 refus, exerces.
 *
 * Le sujet est runtime/src/hle/cellFiber.cpp. Chaque code attendu est lu dans
 * refs/rpcs3/rpcs3/Emu/Cell/Modules/cellFiber.{h,cpp} (lignes citees en
 * commentaire) ; les ecritures attendues sont les tailles de la structure
 * reelle : 256 o (SchedulerAttribute), 256 o (Attribute), 128 o
 * (ContextAttribute), 384 o (UtilWorkerControlAttribute), alignements 8/8/8/8
 * et 128 pour Scheduler/Fiber (cellFiber.h:30-116).
 *
 * Sections A et B : pas de thread invite -- guest::current() rend nullptr, ce
 * qui est l'etat que les handlers testent en premier. Section C : un vrai
 * guest::Thread pour la table de fibres et le trampoline.
 *
 * Les assertions marquees TODO-FAIL encodent le comportement CORRECT et
 * echouent sur le code actuel : ce sont les ecarts du rapport
 * (/tmp/opencode/fiches/fiber-tests.md, E1..E4).
 *
 * Run: ./build-rdr/cellfiber_handlers   (exit 0 = tout conforme)
 */
#include "runtime/memory.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "../runtime/src/hle/cellFiber.cpp"

namespace {
std::map<std::string, hle::Fn>& test_registry() {
    static std::map<std::string, hle::Fn> m;
    return m;
}
}

namespace hle {
Reg::Reg(const char* module, const char* name, Fn fn) {
    test_registry()[std::string(module) + "::" + name] = fn;
}
ModuleOverride::ModuleOverride(const char* file, bool (*active)()) {
    (void)file;
    (void)active;
}
}

/* Un thread invite reel, pour la section C. En A et B il reste nullptr. */
static guest::Thread g_thread;
static guest::Thread* g_current_thread = nullptr;
static int g_entry_calls = 0;
static int32_t g_entry_status = 0;
static void (*g_entry_hook)(ppu::Context&) = nullptr;
/* La fibre de C6 : Yield puis Exit. Une lambda ne peut pas se convertir en
 * pointeur de fonction des qu'elle capture, d'ou cette fonction de fichier. */
static void (*g_yield)(ppu::Context&, uint8_t*) = nullptr;
static void yield_then_exit(ppu::Context& c) {
    g_yield(c, nullptr);
    hle::hle_cellFiber_cellFiberPpuExit(c, nullptr);
}

namespace guest {
Thread* current() { return g_current_thread; }
void call_opd(ppu::Context& ctx, uint8_t*, uint32_t) {
    g_entry_calls++;
    if (g_entry_hook) {
        g_entry_hook(ctx);
        return;
    }
    ctx.gpr[3] = static_cast<uint64_t>(static_cast<int64_t>(g_entry_status));
}
}

static int fails = 0;
static int checks = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; std::fprintf(stderr, "[FAIL] %s\n", msg); } \
} while (0)

namespace {

/* Codes : cellFiber.h:6-19 et kernel.h:14. Recopies ici pour que le test ne
 * puisse pas s'accorder avec une faute de frappe dans le fichier teste. */
constexpr uint32_t OK          = 0u;
constexpr uint32_t INVAL       = 0x80760002u;
constexpr uint32_t NOMEM       = 0x80760004u;
constexpr uint32_t PERM        = 0x80760009u;
constexpr uint32_t ALIGN_ERR   = 0x80760010u;
constexpr uint32_t NULL_PTR    = 0x80760011u;
constexpr uint32_t NOSYSINIT   = 0x80760020u;
constexpr uint32_t TEST_ENOSYS = 0x80010003u;   /* ENOSYS is an errno macro */

constexpr uint32_t UNMAPPED = 0x20000000u;   /* hors de toutes les regions */

uint32_t call(void (*fn)(ppu::Context&, uint8_t*), ppu::Context& ctx,
              uint64_t a0 = 0, uint64_t a1 = 0, uint64_t a2 = 0, uint64_t a3 = 0,
              uint64_t a4 = 0, uint64_t a5 = 0, uint64_t a6 = 0, uint64_t a7 = 0) {
    ctx.gpr[3] = a0; ctx.gpr[4] = a1; ctx.gpr[5] = a2; ctx.gpr[6] = a3;
    ctx.gpr[7] = a4; ctx.gpr[8] = a5; ctx.gpr[9] = a6; ctx.gpr[10] = a7;
    ctx.gpr[2] = 0;
    fn(ctx, nullptr);
    return static_cast<uint32_t>(ctx.gpr[3]);
}

/* The registry this test builds itself: hle::find lives in a translation unit
 * this test does not link, and the HLE_FUNC macro already fed test_registry(). */
void (*find(const char* name))(ppu::Context&, uint8_t*) {
    auto it = test_registry().find(std::string("cellFiber::") + name);
    return it == test_registry().end() ? nullptr : it->second;
}

void seed(uint32_t a, uint32_t n) { std::memset(vm::ptr(a), 0xEE, n); }
bool untouched(uint32_t a, uint32_t n) {
    for (uint32_t i = 0; i < n; i++)
        if (vm::ptr(a)[i] != 0xEE) return false;
    return true;
}
bool all_zero(uint32_t a, uint32_t n) {
    for (uint32_t i = 0; i < n; i++)
        if (vm::ptr(a)[i] != 0) return false;
    return true;
}
bool byte_is(uint32_t a, uint8_t v) { return vm::ptr(a)[0] == v; }

/* Les 19 refus, noms exacts de console-map.json modules.cellFiber (regenerer
 * avec: python3 tools/conformite_map.py ... ; verifies aussi par
 * docs/conformite/scan/fiber-exports.json). */
const char* const kRefusals19[] = {
    "cellFiberPpuUtilWorkerControlRunFibers",
    "cellFiberPpuUtilWorkerControlInitialize",
    "cellFiberPpuUtilWorkerControlSetPollingMode",
    "cellFiberPpuUtilWorkerControlJoinFiber",
    "cellFiberPpuUtilWorkerControlDisconnectEventQueue",
    "cellFiberPpuUtilWorkerControlSendSignal",
    "cellFiberPpuUtilWorkerControlConnectEventQueueToSpurs",
    "cellFiberPpuUtilWorkerControlFinalize",
    "cellFiberPpuUtilWorkerControlWakeup",
    "cellFiberPpuUtilWorkerControlCreateFiber",
    "cellFiberPpuUtilWorkerControlShutdown",
    "cellFiberPpuUtilWorkerControlCheckFlags",
    "cellFiberPpuUtilWorkerControlInitializeWithAttribute",
    "cellFiberPpuSchedulerTraceInitialize",
    "cellFiberPpuSchedulerTraceStart",
    "cellFiberPpuSchedulerTraceStop",
    "cellFiberPpuSchedulerTraceFinalize",
    "cellFiberPpuHasRunnableFiber",
    "cellFiberPpuCheckFlags",
};

/* Les 47 exports de console-map.json modules.cellFiber, dans l'ordre du fichier
 * (regenerer, ne pas retaper). Un export non enregistre est un nom qui ne
 * resolv jamais : c'est le seul defaut que la resolution par (module, nom) ne
 * signale pas. */
const char* const kExports47[] = {
    "_cellFiberPpuInitialize",
    "_cellFiberPpuSchedulerAttributeInitialize",
    "cellFiberPpuInitializeScheduler",
    "cellFiberPpuFinalizeScheduler",
    "cellFiberPpuRunFibers",
    "cellFiberPpuCheckFlags",
    "cellFiberPpuHasRunnableFiber",
    "_cellFiberPpuAttributeInitialize",
    "cellFiberPpuCreateFiber",
    "cellFiberPpuExit",
    "cellFiberPpuYield",
    "cellFiberPpuJoinFiber",
    "cellFiberPpuSelf",
    "cellFiberPpuSendSignal",
    "cellFiberPpuWaitSignal",
    "cellFiberPpuWaitFlag",
    "cellFiberPpuGetScheduler",
    "cellFiberPpuSetPriority",
    "cellFiberPpuCheckStackLimit",
    "_cellFiberPpuContextAttributeInitialize",
    "cellFiberPpuContextInitialize",
    "cellFiberPpuContextFinalize",
    "cellFiberPpuContextRun",
    "cellFiberPpuContextSwitch",
    "cellFiberPpuContextSelf",
    "cellFiberPpuContextReturnToThread",
    "cellFiberPpuContextCheckStackLimit",
    "cellFiberPpuContextRunScheduler",
    "cellFiberPpuContextEnterScheduler",
    "cellFiberPpuSchedulerTraceInitialize",
    "cellFiberPpuSchedulerTraceFinalize",
    "cellFiberPpuSchedulerTraceStart",
    "cellFiberPpuSchedulerTraceStop",
    "_cellFiberPpuUtilWorkerControlAttributeInitialize",
    "cellFiberPpuUtilWorkerControlRunFibers",
    "cellFiberPpuUtilWorkerControlInitialize",
    "cellFiberPpuUtilWorkerControlSetPollingMode",
    "cellFiberPpuUtilWorkerControlJoinFiber",
    "cellFiberPpuUtilWorkerControlDisconnectEventQueue",
    "cellFiberPpuUtilWorkerControlSendSignal",
    "cellFiberPpuUtilWorkerControlConnectEventQueueToSpurs",
    "cellFiberPpuUtilWorkerControlFinalize",
    "cellFiberPpuUtilWorkerControlWakeup",
    "cellFiberPpuUtilWorkerControlCreateFiber",
    "cellFiberPpuUtilWorkerControlShutdown",
    "cellFiberPpuUtilWorkerControlCheckFlags",
    "cellFiberPpuUtilWorkerControlInitializeWithAttribute",
};

}  // namespace

int main() {
    if (!vm::init()) {
        std::fprintf(stderr, "vm::init failed\n");
        return 1;
    }

    ppu::Context ctx;
    std::memset(&ctx, 0, sizeof ctx);

    const uint32_t buf   = vm::alloc(vm::Region::Stack, 0x1000, 0x80);
    const uint32_t sched = vm::alloc(vm::Region::Stack, 0x800, 0x80);
    const uint32_t fib   = vm::alloc(vm::Region::Stack, 0x800, 0x80);
    const uint32_t stack = vm::alloc(vm::Region::Stack, 0x4000, 0x10);
    const uint32_t out   = vm::alloc(vm::Region::Stack, 0x100, 0x10);
    CHECK(buf && sched && fib && stack && out, "guest memory allocated");
    CHECK(!vm::range_mapped(UNMAPPED, 0x1000), "0x20000000 is genuinely unmapped");
    CHECK(((sched | fib) & 0x7F) == 0, "scheduler and fiber buffers are 128-aligned");

    void (*const sched_attr_init)(ppu::Context&, uint8_t*) = find("_cellFiberPpuSchedulerAttributeInitialize");
    void (*const attr_init)(ppu::Context&, uint8_t*)       = find("_cellFiberPpuAttributeInitialize");
    void (*const ctx_attr_init)(ppu::Context&, uint8_t*)   = find("_cellFiberPpuContextAttributeInitialize");
    void (*const util_attr_init)(ppu::Context&, uint8_t*)  = find("_cellFiberPpuUtilWorkerControlAttributeInitialize");
    void (*const initialize)(ppu::Context&, uint8_t*)      = find("_cellFiberPpuInitialize");
    void (*const sched_init)(ppu::Context&, uint8_t*)      = find("cellFiberPpuInitializeScheduler");
    void (*const sched_fin)(ppu::Context&, uint8_t*)       = find("cellFiberPpuFinalizeScheduler");
    void (*const run_fibers)(ppu::Context&, uint8_t*)      = find("cellFiberPpuRunFibers");
    void (*const create)(ppu::Context&, uint8_t*)          = find("cellFiberPpuCreateFiber");
    void (*const join)(ppu::Context&, uint8_t*)            = find("cellFiberPpuJoinFiber");
    void (*const yield_)(ppu::Context&, uint8_t*)          = find("cellFiberPpuYield");
    void (*const exit_)(ppu::Context&, uint8_t*)           = find("cellFiberPpuExit");
    void (*const self)(ppu::Context&, uint8_t*)            = find("cellFiberPpuSelf");
    void (*const get_sched)(ppu::Context&, uint8_t*)       = find("cellFiberPpuGetScheduler");
    void (*const set_prio)(ppu::Context&, uint8_t*)        = find("cellFiberPpuSetPriority");
    void (*const check_stack)(ppu::Context&, uint8_t*)     = find("cellFiberPpuCheckStackLimit");
    void (*const send_signal)(ppu::Context&, uint8_t*)     = find("cellFiberPpuSendSignal");
    void (*const wait_signal)(ppu::Context&, uint8_t*)     = find("cellFiberPpuWaitSignal");
    void (*const wait_flag)(ppu::Context&, uint8_t*)       = find("cellFiberPpuWaitFlag");
    void (*const ctx_self)(ppu::Context&, uint8_t*)        = find("cellFiberPpuContextSelf");

    CHECK(sched_attr_init && attr_init && ctx_attr_init && initialize && sched_init &&
          sched_fin && run_fibers && create && join && yield_ && exit_ && self &&
          get_sched && set_prio && check_stack && send_signal && wait_signal &&
          wait_flag && ctx_self,
          "every implemented export has a handler under cellFiber::<name>");
    /* Un handler renomme ferait derailleur les appels ci-dessous en SIGSEGV :
     * on s'arrete ici, bruyamment, plutot que de masquer la cause. */
    if (fails) {
        std::printf("cellfiber_handlers: %d checks, %d failures (handler missing)\n", checks, fails);
        return 1;
    }

    /* ---- A. les quatre initialiseurs d'attributs ------------------------- */

    /* A1-A4 : 256 o, alignement 8 (cellFiber.h:42), defauts a 0 (rpcs3:53-56). */
    CHECK(call(sched_attr_init, ctx, 0) == NULL_PTR, "A1 SchedAttrInit(null) -> NULL_POINTER");
    seed(buf, 0x400);
    /* The attribute is alignas(8) (cellFiber.h:33), NOT 128: +8 is aligned and
     * must be accepted. The unaligned case is +4. */
    seed(buf, 0x400);
    CHECK(call(sched_attr_init, ctx, buf + 4) == ALIGN_ERR, "A2 SchedAttrInit(+4) -> ALIGN");
    CHECK(untouched(buf, 0x400), "A2 ALIGN leaves the caller's bytes alone");
    CHECK(call(sched_attr_init, ctx, buf + 8) == OK, "A2 an 8-aligned pointer is accepted");
    CHECK(call(sched_attr_init, ctx, UNMAPPED) == PERM, "A3 SchedAttrInit(unmapped) -> PERM");
    seed(buf, 0x400);
    CHECK(call(sched_attr_init, ctx, buf) == OK, "A4 SchedAttrInit -> CELL_OK");
    CHECK(all_zero(buf, 256), "A4 the 256-byte SchedulerAttribute is zeroed");
    CHECK(byte_is(buf + 0x10, 0) && byte_is(buf + 0x11, 0) && byte_is(buf + 0x14, 0),
          "A4 autoCheckFlags/debuggerSupport/interval are 0 at 0x10/0x11/0x14");
    CHECK(untouched(buf + 256, 0x400 - 256), "A4 nothing past 256 is written");

    /* A5-A8 : 256 o, onExitCallback a 0x30 (rpcs3:160-161). */
    CHECK(call(attr_init, ctx, 0) == NULL_PTR, "A5 AttrInit(null) -> NULL_POINTER");
    seed(buf, 0x400);
    seed(buf, 0x400);
    CHECK(call(attr_init, ctx, buf + 4) == ALIGN_ERR, "A6 AttrInit(+4) -> ALIGN");
    CHECK(untouched(buf, 0x400), "A6 ALIGN leaves the caller's bytes alone");
    CHECK(call(attr_init, ctx, buf + 8) == OK, "A6 an 8-aligned pointer is accepted");
    CHECK(call(attr_init, ctx, UNMAPPED) == PERM, "A7 AttrInit(unmapped) -> PERM");
    seed(buf, 0x400);
    CHECK(call(attr_init, ctx, buf) == OK, "A8 AttrInit -> CELL_OK");
    CHECK(all_zero(buf, 256), "A8 the 256-byte Attribute is zeroed");
    CHECK(vm::read64(buf + 0x30) == 0, "A8 onExitCallback (0x30) is null");
    CHECK(untouched(buf + 256, 0x400 - 256), "A8 nothing past 256 is written");

    /* A9-A12 : 128 o, debuggerSupport a 0x30 (rpcs3:313-314). */
    CHECK(call(ctx_attr_init, ctx, 0) == NULL_PTR, "A9 CtxAttrInit(null) -> NULL_POINTER");
    seed(buf, 0x400);
    seed(buf, 0x400);
    CHECK(call(ctx_attr_init, ctx, buf + 4) == ALIGN_ERR, "A10 CtxAttrInit(+4) -> ALIGN");
    CHECK(untouched(buf, 0x400), "A10 ALIGN leaves the caller's bytes alone");
    CHECK(call(ctx_attr_init, ctx, buf + 8) == OK, "A10 an 8-aligned pointer is accepted");
    CHECK(call(ctx_attr_init, ctx, UNMAPPED) == PERM, "A11 CtxAttrInit(unmapped) -> PERM");
    seed(buf, 0x400);
    CHECK(call(ctx_attr_init, ctx, buf) == OK, "A12 CtxAttrInit -> CELL_OK");
    CHECK(all_zero(buf, 128), "A12 the 128-byte ContextAttribute is zeroed");
    CHECK(byte_is(buf + 0x30, 0), "A12 debuggerSupport (0x30) is false");
    CHECK(untouched(buf + 128, 0x400 - 128), "A12 nothing past 128 is written");

    /* A13-A16 : 384 o (cellFiber.h:116, rpcs3:500-520). CE HANDLER N'EXISTE
     * PAS aujourd'hui : l'appel tombe sur ppu_runtime.cpp:941-945, qui rend 0
     * SANS ECRIRE. Ces quatre assertions echouent : c'est E1. */
    CHECK(util_attr_init != nullptr,
          "A13 _cellFiberPpuUtilWorkerControlAttributeInitialize is registered (TODO-FAIL)");
    if (util_attr_init) {
        CHECK(call(util_attr_init, ctx, 0) == NULL_PTR, "A13 UtilAttrInit(null) -> NULL_POINTER");
        seed(buf, 0x400);
        seed(buf, 0x400);
        CHECK(call(util_attr_init, ctx, buf + 4) == ALIGN_ERR, "A14 UtilAttrInit(+4) -> ALIGN");
        CHECK(untouched(buf, 0x400), "A14 ALIGN leaves the caller's bytes alone");
        CHECK(call(util_attr_init, ctx, buf + 8) == OK, "A14 an 8-aligned pointer is accepted");
        CHECK(call(util_attr_init, ctx, UNMAPPED) == PERM, "A15 UtilAttrInit(unmapped) -> PERM");
        seed(buf, 0x400);
        CHECK(call(util_attr_init, ctx, buf) == OK, "A16 UtilAttrInit -> CELL_OK");
        CHECK(all_zero(buf, 384), "A16 the 384-byte UtilWorkerControlAttribute is zeroed (TODO-FAIL)");
        CHECK(byte_is(buf + 0x10, 0) && byte_is(buf + 0x11, 0) && byte_is(buf + 0x14, 0),
              "A16 the embedded scheduler defaults are 0 at 0x10/0x11/0x14");
        CHECK(untouched(buf + 384, 0x400 - 384), "A16 nothing past 384 is written");
    }

    /* ---- B. scheduler, fibres, refus : sans thread invite ----------------- */

    CHECK(call(initialize, ctx) == NOSYSINIT, "B1 _cellFiberPpuInitialize without a guest thread -> NOSYSINIT");
    CHECK(call(sched_init, ctx, 0, 0) == NULL_PTR, "B2 InitializeScheduler(null) -> NULL_POINTER");
    seed(sched, 0x800);
    CHECK(call(sched_init, ctx, sched + 8, 0) == ALIGN_ERR, "B3 InitializeScheduler(+8) -> ALIGN");
    CHECK(untouched(sched, 0x800), "B3 ALIGN leaves the scheduler's bytes alone");
    CHECK(call(sched_init, ctx, UNMAPPED, 0) == PERM, "B4 InitializeScheduler(unmapped) -> PERM");
    seed(sched, 0x800);
    CHECK(call(sched_init, ctx, sched, 0) == NOSYSINIT, "B5 InitializeScheduler without a thread -> NOSYSINIT");
    CHECK(untouched(sched, 0x800), "B5 the 512-byte Scheduler is never written");

    CHECK(call(sched_fin, ctx, 0) == NULL_PTR, "B6 FinalizeScheduler(null) -> NULL_POINTER");
    CHECK(call(sched_fin, ctx, sched + 8) == ALIGN_ERR, "B7 FinalizeScheduler(+8) -> ALIGN");
    seed(sched, 0x800);
    CHECK(call(sched_fin, ctx, sched) == OK, "B8 FinalizeScheduler -> CELL_OK without a thread");
    CHECK(untouched(sched, 0x800), "B8 FinalizeScheduler writes nothing");

    CHECK(call(run_fibers, ctx, 0) == NULL_PTR, "B9 RunFibers(null) -> NULL_POINTER");
    CHECK(call(run_fibers, ctx, sched + 8) == ALIGN_ERR, "B10 RunFibers(+8) -> ALIGN");
    seed(sched, 0x800);
    CHECK(call(run_fibers, ctx, sched) == NOSYSINIT, "B11 RunFibers without a thread -> NOSYSINIT");
    CHECK(untouched(sched, 0x800), "B11 RunFibers never writes the scheduler object");

    /* CreateFiber : ordre NP -> ALIGN -> INVAL(prio) -> PERM/NOMEM -> NOSYSINIT.
     * rpcs3:170-183 valide NP, ALIGN, prio, pas la pile. */
    seed(fib, 0x800);
    CHECK(call(create, ctx) == NULL_PTR, "B12 CreateFiber(all null) -> NULL_POINTER");
    CHECK(call(create, ctx, sched, 0, 0x1000, 0xCAFE, 0, stack, 0x2000, 0) == NULL_PTR,
          "B13 CreateFiber(fiber=null) -> NULL_POINTER");
    CHECK(call(create, ctx, sched, fib, 0, 0xCAFE, 0, stack, 0x2000, 0) == NULL_PTR,
          "B14 CreateFiber(entry=null) -> NULL_POINTER");
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 0, 0, 0x2000, 0) == NULL_PTR,
          "B15 CreateFiber(eaStack=null) -> NULL_POINTER");
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 4, stack, 0x2000, 0) == INVAL,
          "B16 CreateFiber(priority=4) -> INVAL");
    CHECK(untouched(fib, 0x800), "B16 priority refusal writes no handle");
    CHECK(call(create, ctx, sched + 8, fib, 0x1000, 0xCAFE, 0, stack, 0x2000, 0) == ALIGN_ERR,
          "B17 CreateFiber(scheduler unaligned) -> ALIGN");
    CHECK(call(create, ctx, sched, fib + 8, 0x1000, 0xCAFE, 0, stack, 0x2000, 0) == ALIGN_ERR,
          "B18 CreateFiber(fiber unaligned) -> ALIGN");
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 0, UNMAPPED, 0x2000, 0) == PERM,
          "B19 CreateFiber(stack unmapped) -> PERM");
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 0, stack, 0xFFF, 0) == NOMEM,
          "B20 CreateFiber(sizeStack 0xFFF) -> NOMEM");
    seed(fib, 0x800);
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 1, stack, 0x4000, 0) == NOSYSINIT,
          "B21 CreateFiber without a thread -> NOSYSINIT");
    CHECK(untouched(fib, 0x800), "B21 no handle is written when the call refuses");

    CHECK(call(join, ctx, 0, 0) == NULL_PTR, "B22 JoinFiber(null, null) -> NULL_POINTER");
    seed(out, 4);
    CHECK(call(join, ctx, fib + 8, out) == ALIGN_ERR, "B23 JoinFiber(fiber unaligned) -> ALIGN");
    CHECK(untouched(out, 4), "B23 ALIGN leaves *status alone");
    CHECK(call(join, ctx, fib, 0) == NULL_PTR, "B24 JoinFiber(status=null) -> NULL_POINTER");
    seed(out, 4);
    CHECK(call(join, ctx, fib, out) == INVAL, "B25 JoinFiber without a thread -> INVAL");
    /* E5 : RPCS3 (202-216) n'ecrit pas *status sur ce chemin. Aujourd'hui on
     * ecrit 0, donc un appelant qui ignore le code lit un succes a 0. La cible
     * est l'absence d'ecriture : passer a untouched(out, 4) corrige E5. */
    CHECK(vm::read32(out) == 0xEEEEEEEEu,
          "B25 the INVAL path leaves *status alone: a caller ignoring r3 must not read success");

    CHECK(call(exit_, ctx) == PERM, "B26 Exit outside a fibre -> PERM");
    CHECK(call(yield_, ctx) == NOSYSINIT, "B27 Yield without a scheduler -> NOSYSINIT");
    CHECK(call(self, ctx, 0xDEADBEEF) == 0, "B28 Self -> 0, the console's 'zero for a PPU thread'");

    CHECK(call(get_sched, ctx, 0, out) == NULL_PTR, "B29 GetScheduler(fiber=null) -> NULL_POINTER");
    CHECK(call(get_sched, ctx, fib, 0) == NULL_PTR, "B30 GetScheduler(out=null) -> NULL_POINTER");
    CHECK(call(get_sched, ctx, fib, UNMAPPED) == PERM, "B31 GetScheduler(out unmapped) -> PERM");
    seed(out, 4);
    CHECK(call(get_sched, ctx, fib, out) == OK, "B32 GetScheduler -> CELL_OK");
    CHECK(vm::read32(out) == 0, "B32 no scheduler yet, so *pScheduler is 0");
    /* E3 : rpcs3:272-275 refuse un fiber non aligne avant tout. Aujourd'hui
     * nous rendons OK et ecrivons. Ce cas echoue : c'est l'ecart E3. */
    seed(out, 4);
    CHECK(call(get_sched, ctx, fib + 8, out) == ALIGN_ERR,
          "B33 GetScheduler(fiber unaligned) -> ALIGN (TODO-FAIL, E3)");
    CHECK(untouched(out, 4),
          "B33 the ALIGN path writes nothing (TODO-FAIL with B33)");

    for (uint32_t p : {0u, 1u, 2u, 3u})
        CHECK(call(set_prio, ctx, p) == OK, "B34 SetPriority(0..3) -> CELL_OK");
    CHECK(call(set_prio, ctx, 4) == INVAL, "B35 SetPriority(4) -> INVAL");
    CHECK(call(set_prio, ctx, 0xFFFFFFFFu) == INVAL, "B35 SetPriority(0xFFFFFFFF) -> INVAL");

    CHECK(call(check_stack, ctx) == INVAL, "B36 CheckStackLimit -> INVAL (no body)");
    CHECK(call(send_signal, ctx, 0, 0) == NULL_PTR,
          "B37 SendSignal(null) -> NULL_POINTER (cellFiber.cpp:231-234)");
    CHECK(call(send_signal, ctx, fib + 4, 0) == ALIGN_ERR,
          "B37 SendSignal(fiber + 4) -> ALIGN, since CellFiberPpu is 128-aligned");
    CHECK(call(send_signal, ctx, fib, 0) == OK, "B37 SendSignal(aligned) -> CELL_OK");
    /* E2 : RPCS3:244-249 rend CELL_OK, et libspurs_jq importe cet export dans
     * rc2 et gta. Ce cas echoue : c'est l'ecart E2. */
    CHECK(call(wait_signal, ctx) == OK,
          "B38 WaitSignal -> CELL_OK (TODO-FAIL, E2: RPCS3 and libspurs_jq)");
    CHECK(call(wait_flag, ctx, 0, 0) == NULL_PTR, "B39 WaitFlag(null) -> NULL_POINTER");
    seed(buf, 0x100);
    CHECK(call(wait_flag, ctx, buf, 1) == OK,
          "B40 WaitFlag -> CELL_OK (cellFiber.cpp:251-261)");
    CHECK(untouched(buf, 0x100), "B40 the flag word is never touched");

    for (const char* n : {"cellFiberPpuContextInitialize", "cellFiberPpuContextFinalize",
                          "cellFiberPpuContextRun", "cellFiberPpuContextSwitch",
                          "cellFiberPpuContextReturnToThread",
                          "cellFiberPpuContextCheckStackLimit",
                          "cellFiberPpuContextRunScheduler",
                          "cellFiberPpuContextEnterScheduler"}) {
        void (*fn)(ppu::Context&, uint8_t*) = find(n);
        char line[160];
        std::snprintf(line, sizeof line, "B41 %s is registered", n);
        CHECK(fn != nullptr, line);
        if (fn) {
            std::snprintf(line, sizeof line, "B41 %s -> INVAL", n);
            CHECK(call(fn, ctx, 0, 0, 0, 0, 0, 0, 0, 0) == INVAL, line);
        }
    }
    /* E4 : ContextSelf retourne un pointeur ; rpcs3:387-392 rend vm::null.
     * Aujourd'hui on rend 0x80760002, un pointeur non nul et invalide. */
    CHECK(call(ctx_self, ctx) == 0, "B42 ContextSelf -> 0, not an error code (TODO-FAIL, E4)");

    /* B43-B44 : les 19 refus, code exact et aucune ecriture. */
    for (const char* n : kRefusals19) {
        void (*fn)(ppu::Context&, uint8_t*) = find(n);
        char line[160];
        std::snprintf(line, sizeof line, "B44 %s is registered", n);
        CHECK(fn != nullptr, line);
        if (!fn) continue;
        seed(buf, 0x100);
        char line2[160];
        std::snprintf(line2, sizeof line2, "B43 %s -> ENOSYS", n);
        CHECK(call(fn, ctx, buf, buf) == TEST_ENOSYS, line2);
        char line3[160];
        std::snprintf(line3, sizeof line3, "B43 %s writes nothing", n);
        CHECK(untouched(buf, 0x100), line3);
    }

    /* B45 : les 47 exports de la console sont tous enregistres. Aujourd'hui 46 :
     * _cellFiberPpuUtilWorkerControlAttributeInitialize manque (E1). */
    for (const char* n : kExports47) {
        char line[160];
        std::snprintf(line, sizeof line, "B45 export %s is registered", n);
        CHECK(find(n) != nullptr, line);
    }

    /* ---- C. cycle de vie reel, avec un thread invite --------------------- */

    g_thread.id = 0x7777;
    g_current_thread = &g_thread;
    g_entry_status = 7;
    g_entry_hook = nullptr;
    g_entry_calls = 0;

    seed(fib, 0x800);
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 1, stack, 0x4000, 0) == OK,
          "C1 CreateFiber -> CELL_OK");
    CHECK(vm::read32(fib) == 0, "C1 handle 0 is written into the caller's CellFiberPpu");

    /* JoinFiber sur une fibre Ready : elle tourne, et son retour est ecrit. */
    seed(out, 4);
    CHECK(call(join, ctx, fib, out) == OK, "C2 JoinFiber on a Ready fibre -> CELL_OK");
    CHECK(vm::read32(out) == 7, "C2 the entry's return value (7) is written to *status");
    CHECK(g_entry_calls == 1, "C2 the fibre entry really ran once");

    seed(fib, 0x800);
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 1, stack, 0x4000, 0) == OK,
          "C3 CreateFiber (second) -> CELL_OK");
    CHECK(call(run_fibers, ctx, sched) == OK, "C3 RunFibers -> CELL_OK");
    CHECK(g_entry_calls == 2, "C3 RunFibers ran the new fibre");
    seed(out, 4);
    CHECK(call(join, ctx, fib, out) == OK, "C4 JoinFiber on a terminated fibre -> CELL_OK");
    CHECK(vm::read32(out) == 7, "C4 the exit status survives to JoinFiber");
    CHECK(call(run_fibers, ctx, sched) == OK, "C5 RunFibers on an empty table -> CELL_OK");
    CHECK(g_entry_calls == 2, "C5 nothing runs when nothing is Ready");

    /* Une fibre qui Yield puis Exit : Yield suspend (pas de boucle), Exit
     * termine. Sans Exit, RunFibers tournerait jusqu'au garde de 100000. */
    g_yield = yield_;
    g_entry_hook = yield_then_exit;
    seed(fib, 0x800);
    CHECK(call(create, ctx, sched, fib, 0x1000, 0xCAFE, 1, stack, 0x4000, 0) == OK,
          "C6 CreateFiber (yield then exit) -> CELL_OK");
    CHECK(call(run_fibers, ctx, sched) == OK, "C6 RunFibers with a yielding fibre -> CELL_OK");
    CHECK(g_entry_calls == 3, "C6 the entry ran once and Yield resumed it inside the fibre");
    seed(out, 4);
    CHECK(call(join, ctx, fib, out) == OK, "C7 JoinFiber after Exit -> CELL_OK");
    CHECK(vm::read32(out) == 0, "C7 Exit does not set exit_status, so *status is 0");

    CHECK(call(yield_, ctx) == PERM,
          "C8 Yield with a scheduler but outside any fibre -> PERM (not NOSYSINIT)");

    std::printf("cellfiber_handlers: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
