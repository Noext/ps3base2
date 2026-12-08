// Generated: no-op stubs for the SPU job rewrites that exist only for this
// title. A different disc has no such handwritten natives, so their symbols
// are absent. Defining them as no-ops lets the CPU and kernel boot be
// measured; the SPU work they would perform is not done.
//
// Nothing already defined by the runtime or the generated code is redeclared:
// a duplicate would either fail the link or, for a TLS variable, corrupt it.
extern "C" int gowa_stub_0() __asm__("_ZN2pm5hooksERm");
extern "C" int gowa_stub_0() { return 0; }
extern "C" int gowa_stub_1() __asm__("_ZN2pm8run_hookERN3spu7ContextERNS0_4HostE");
extern "C" int gowa_stub_1() { return 0; }
extern "C" int gowa_stub_2() __asm__("_ZN2pm9signatureEjRj");
extern "C" int gowa_stub_2() { return 0; }
extern "C" int gowa_stub_3() __asm__("_ZN2wj3runEiPhRN3spu7ContextERN6renjob8ChanHostEbPNS1_4HostE");
extern "C" int gowa_stub_3() { return 0; }
extern "C" int gowa_stub_4() __asm__("_ZN2wj4infoEi");
extern "C" int gowa_stub_4() { return 0; }
/* 64-bit unsigned, not unsigned long: under wasm32 a C++ `unsigned long long&`
 * mangles to Ry, while `unsigned long&` mangles to Rm. The stub carried the host
 * mangling, so the wasm link saw it as undefined and replaced it with an aborting
 * trampoline -- which the static initialisers called, producing a bare
 * "unreachable" before the first printf. */
/* BOTH manglings. `uint64_t` is `unsigned long long` under wasm32 (mangles to
 * Ry) and `unsigned long` under LP64 (mangles to Rm), and the real definition in
 * jobsys/jobs_whole.h is `uint64_t&`. Keeping only Ry links on wasm and fails the
 * native link with "undefined reference to wj::ext_stats(unsigned long&)";
 * keeping only Rm does the reverse. Two weak stubs cover both, and either is
 * dropped as soon as the real definition is linked. */
extern "C" int gowa_stub_5_ll() __asm__("_ZN2wj9ext_statsERy");
extern "C" int gowa_stub_5_ll() { return 0; }
extern "C" int gowa_stub_5_l() __asm__("_ZN2wj9ext_statsERm");
extern "C" int gowa_stub_5_l() { return 0; }
extern "C" int gowa_stub_6() __asm__("_ZN2wj9job_in_lsEPKh");
extern "C" int gowa_stub_6() { return 0; }
extern "C" int gowa_stub_7() __asm__("_ZN4anim5hooksERm");
extern "C" int gowa_stub_7() { return 0; }
extern "C" int gowa_stub_8() __asm__("_ZN4anim8run_hookERN3spu7ContextERNS0_4HostE");
extern "C" int gowa_stub_8() { return 0; }
extern "C" int gowa_stub_9() __asm__("_ZN4anim9signatureEjRj");
extern "C" int gowa_stub_9() { return 0; }
extern "C" int gowa_stub_10() __asm__("_ZN4edge12image_loadedEPKh");
extern "C" int gowa_stub_10() { return 0; }
extern "C" int gowa_stub_11() __asm__("_ZN4edge3ovl10entry_nameEm");
extern "C" int gowa_stub_11() { return 0; }
extern "C" int gowa_stub_12() __asm__("_ZN4edge3ovl11entry_countEv");
extern "C" int gowa_stub_12() { return 0; }
extern "C" int gowa_stub_13() __asm__("_ZN4edge3ovl11note_interpEj");
extern "C" int gowa_stub_13() { return 0; }
extern "C" int gowa_stub_14() __asm__("_ZN4edge3ovl13count_declineEi");
extern "C" int gowa_stub_14() { return 0; }
extern "C" int gowa_stub_15() __asm__("_ZN4edge3ovl3runERN3spu7ContextERNS1_4HostEPKNS0_5EntryE");
extern "C" int gowa_stub_15() { return 0; }
extern "C" int gowa_stub_16() __asm__("_ZN4edge3ovl4findEPKhj");
extern "C" int gowa_stub_16() { return 0; }
extern "C" int gowa_stub_17() __asm__("_ZN4edge3ovl5countENS0_7CounterEm");
extern "C" int gowa_stub_17() { return 0; }
extern "C" int gowa_stub_18() __asm__("_ZN4edge3ovl5entryEm");
extern "C" int gowa_stub_18() { return 0; }
extern "C" int gowa_stub_19() __asm__("_ZN4edge3ovl8index_ofEPKNS0_5EntryE");
extern "C" int gowa_stub_19() { return 0; }
extern "C" int gowa_stub_20() __asm__("_ZN4edge3ovl8stats_onEv");
extern "C" int gowa_stub_20() { return 0; }
extern "C" int gowa_stub_21() __asm__("_ZN4edge8adaptersERm");
extern "C" int gowa_stub_21() { return 0; }
extern "C" int gowa_stub_22() __asm__("_ZN5cloth12image_loadedEPKh");
extern "C" int gowa_stub_22() { return 0; }
extern "C" int gowa_stub_23() __asm__("_ZN5cloth8adaptersERm");
extern "C" int gowa_stub_23() { return 0; }
extern "C" int gowa_stub_24() __asm__("_ZN5mpjob3runEiRN3spu7ContextERNS0_4HostE");
extern "C" int gowa_stub_24() { return 0; }
extern "C" int gowa_stub_25() __asm__("_ZN5mpjob4nameEi");
extern "C" int gowa_stub_25() { return 0; }
extern "C" int gowa_stub_26() __asm__("_ZN5mpjob5hooksEiRm");
extern "C" int gowa_stub_26() { return 0; }
extern "C" int gowa_stub_27() __asm__("_ZN5mpjob9signatureEijRj");
extern "C" int gowa_stub_27() { return 0; }
extern "C" int gowa_stub_28() __asm__("_ZN5tasks6imagesERm");
extern "C" int gowa_stub_28() { return 0; }
extern "C" int gowa_stub_29() __asm__("_ZN6renjob12image_loadedEPKh");
extern "C" int gowa_stub_29() { return 0; }
extern "C" int gowa_stub_30() __asm__("_ZN6renjob8adaptersERm");
extern "C" int gowa_stub_30() { return 0; }
extern "C" int gowa_stub_31() __asm__("_ZN6renjob9run_wholeEPhRN3spu7ContextERNS_8ChanHostE");
extern "C" int gowa_stub_31() { return 0; }
extern "C" int gowa_stub_32() __asm__("_ZN6scream8adaptersERm");
extern "C" int gowa_stub_32() { return 0; }
extern "C" int gowa_stub_33() __asm__("_ZN7edgejob5hooksERm");
extern "C" int gowa_stub_33() { return 0; }
extern "C" int gowa_stub_34() __asm__("_ZN7edgejob8run_hookERN3spu7ContextERNS0_4HostE");
extern "C" int gowa_stub_34() { return 0; }
extern "C" int gowa_stub_35() __asm__("_ZN7edgejob9signatureEjRj");
extern "C" int gowa_stub_35() { return 0; }
extern "C" int gowa_stub_36() __asm__("_ZN7shadows12image_loadedEPKh");
extern "C" int gowa_stub_36() { return 0; }
extern "C" int gowa_stub_37() __asm__("_ZN7shadows8adaptersERm");
extern "C" int gowa_stub_37() { return 0; }
extern "C" int gowa_stub_38() __asm__("_ZN8meshhier5hooksERm");
extern "C" int gowa_stub_38() { return 0; }
extern "C" int gowa_stub_39() __asm__("_ZN8meshhier8run_hookERN3spu7ContextERNS0_4HostE");
extern "C" int gowa_stub_39() { return 0; }
extern "C" int gowa_stub_40() __asm__("_ZN8meshhier9signatureEjRj");
extern "C" int gowa_stub_40() { return 0; }
extern "C" int gowa_stub_41() __asm__("_ZN8meshprep8adaptersERm");
extern "C" int gowa_stub_41() { return 0; }
extern "C" int gowa_stub_42() __asm__("_ZN9screamjob6imagesERm");
extern "C" int gowa_stub_42() { return 0; }
extern "C" int gowa_stub_43() __asm__("_ZN9screamjob8run_hookERN3spu7ContextERNS0_4HostE");
extern "C" int gowa_stub_43() { return 0; }
/* gowa_stub_44/45 ("_ZNSolsEi"/"_ZNSolsEj", std::ostream::operator<< for int and
 * unsigned) USED TO BE HERE and must not come back.
 *
 * They define symbols that belong to libstdc++. With a shared libstdc++ the
 * executable's definition silently takes precedence (interposition), so the
 * collision was invisible for as long as every build linked dynamically. The
 * first static Windows link says what it is:
 *
 *   multiple definition of `std::ostream::operator<<(int)'
 *   libstdc++.a(ostream-inst.o) ... first defined by gowa_stubs.cpp.obj
 *
 * A stub for a standard-library operator is never the right answer: if a link
 * wants it, the library it comes from is missing from the link line. */

/* edge::gpu::g_active is NOT stubbed here, and must not be added back.
 *
 * spu/edge/edge_gpu.cpp:131 defines it (`const bool g_active = g_mode != kOff;`)
 * and edge_gpu.h:35 declares it extern. GOWA_EDGE_SOURCES globs
 * runtime/src/spu/edge/*.cpp into every binary, so a definition here is always a
 * duplicate and the link dies with:
 *
 *     multiple definition of `edge::gpu::g_active'; gowa_stubs.cpp.o:(.bss+0x0)
 *     first defined here
 *
 * This was added back once after being removed once, on the assumption that no
 * edge GPU module is linked. Nothing is wrong with the assumption except that it
 * stopped being true: the file is in the glob. If the SPU edge path ever needs a
 * flag that edge_gpu.cpp does not provide, add a different symbol, not this one. */

/* compiled_blocks() is NOT defined here. It used to be, on the same belief that
 * has broken this file four times: "this title links no generated SPU table, so
 * a stub is harmless". The stub was a STRONG definition in an object file that
 * is always linked into ps3base_runtime, so the linker never had an undefined
 * reference to resolve and never pulled spu_registry.cpp.o out of
 * libps3base_spu.a. The generated table was silently discarded:
 *
 *     RDR, 25899 compiled SPU blocks generated:
 *     $ strings build-23/ps3base | grep -c 'compiled SPU blocks'
 *     1                                     # the string is in the binary
 *     $ grep -c 'compiled SPU blocks' /tmp/U4c.log
 *     0                                     # and never once logged
 *
 * CMakeLists.txt already FAILS the configure when spu_registry.cpp is missing
 * from the generated SPU directory, so every build has the real definition; the
 * stub only ever shadowed it. Any target that links ps3base_spu gets the table.

/* edge::gpu::g_active is NOT defined here. Three times it has been added back on
 * the belief that no edge GPU module is linked, and three times it broke the
 * build:
 *
 *     multiple definition of `edge::gpu::g_active`
 *     edge_gpu.cpp.o:(.bss+0x38) | gowa_stubs.cpp.o:(.bss+0x0)
 *
 * spu/edge/edge_gpu.cpp:131 defines it AND GOWA_EDGE_SOURCES globs that file into
 * every binary, so the definition in this file is always a duplicate. If a future
 * title genuinely links no edge module, the fix is to exclude the flag at the call
 * site, not to define it twice. */

/* jsedge::spu_idle is NOT defined here either, for the same reason as g_active
 * above: jobsys/edge_consumer.cpp:997 defines it, and GOWA_RUNTIME_SOURCES
 * globs runtime/src/jobsys/*.cpp into every binary. Defining it twice gives
 *
 *     multiple definition of `jsedge::spu_idle(unsigned int)`
 *     edge_consumer.cpp.o | gowa_stubs.cpp.o
 *
 * which is what it did. */

/* namespace jsedge is NOT stubbed here, and this is the fourth time it has had to
 * be removed. jobsys/edge_consumer.cpp defines every one of these entry points --
 * enabled() at :1002, init(), on_set_priorities() at :1006, on_wait_previous() at
 * :1026, set_prev_guard() -- and GOWA_RUNTIME_SOURCES globs
 * runtime/src/jobsys/*.cpp into every binary, so a definition here is always a
 * duplicate:
 *
 *     multiple definition of `jsedge::enabled()`
 *     multiple definition of `jsedge::init()`
 *     multiple definition of `jsedge::on_set_priorities(ppu::Context&)`
 *
 * The belief that "ps3base links no job system" is what keeps producing this.
 * It does link one; jobsys/ is compiled in for every title. If edge_consumer.cpp
 * is ever excluded from a build, the fix belongs in CMakeLists.txt, not in a
 * duplicate definition here. */

/* Windows x64: `long` is 32 bits, so `uint64_t&` mangles to Ry there and to Rm
 * on LP64. Every stub above carries the LP64 mangling, which is why the first
 * Windows link of the full runtime reported them undefined: the real definitions
 * are the GoWA SPU rewrites, which this title does not have, so the file that
 * would define them is not compiled. The mangled names below are copied from
 * `x86_64-w64-mingw32-nm -u` on the objects that reference them -- not typed
 * from memory. They duplicate the LP64 stubs' ROLE, not their symbols. */
#if defined(_WIN32)
extern "C" int gowa_w_anim_hooks() __asm__("_ZN4anim5hooksERy");
extern "C" int gowa_w_anim_hooks() { return 0; }
extern "C" int gowa_w_cloth_adapters() __asm__("_ZN5cloth8adaptersERy");
extern "C" int gowa_w_cloth_adapters() { return 0; }
extern "C" int gowa_w_edge_adapters() __asm__("_ZN4edge8adaptersERy");
extern "C" int gowa_w_edge_adapters() { return 0; }
extern "C" int gowa_w_edgejob_hooks() __asm__("_ZN7edgejob5hooksERy");
extern "C" int gowa_w_edgejob_hooks() { return 0; }
extern "C" int gowa_w_meshhier_hooks() __asm__("_ZN8meshhier5hooksERy");
extern "C" int gowa_w_meshhier_hooks() { return 0; }
extern "C" int gowa_w_meshprep_adapters() __asm__("_ZN8meshprep8adaptersERy");
extern "C" int gowa_w_meshprep_adapters() { return 0; }
extern "C" int gowa_w_mpjob_hooks() __asm__("_ZN5mpjob5hooksEiRy");
extern "C" int gowa_w_mpjob_hooks() { return 0; }
extern "C" int gowa_w_ovl_count() __asm__("_ZN4edge3ovl5countENS0_7CounterEy");
extern "C" int gowa_w_ovl_count() { return 0; }
extern "C" int gowa_w_ovl_entry_name() __asm__("_ZN4edge3ovl10entry_nameEy");
extern "C" int gowa_w_ovl_entry_name() { return 0; }
extern "C" int gowa_w_ovl_entry() __asm__("_ZN4edge3ovl5entryEy");
extern "C" int gowa_w_ovl_entry() { return 0; }
extern "C" int gowa_w_pm_hooks() __asm__("_ZN2pm5hooksERy");
extern "C" int gowa_w_pm_hooks() { return 0; }
extern "C" int gowa_w_renjob_adapters() __asm__("_ZN6renjob8adaptersERy");
extern "C" int gowa_w_renjob_adapters() { return 0; }
extern "C" int gowa_w_scream_adapters() __asm__("_ZN6scream8adaptersERy");
extern "C" int gowa_w_scream_adapters() { return 0; }
extern "C" int gowa_w_screamjob_images() __asm__("_ZN9screamjob6imagesERy");
extern "C" int gowa_w_screamjob_images() { return 0; }
extern "C" int gowa_w_shadows_adapters() __asm__("_ZN7shadows8adaptersERy");
extern "C" int gowa_w_shadows_adapters() { return 0; }
extern "C" int gowa_w_tasks_images() __asm__("_ZN5tasks6imagesERy");
extern "C" int gowa_w_tasks_images() { return 0; }
#endif

