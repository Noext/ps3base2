# Sweep local des cibles de test -- `e2409868`

Arbre : `git archive HEAD` du worktree `hle-conformite`
(`e2409868f4c0b885ea8c9de85976efd936fb16b8`) decompresse dans `/tmp/opencode/work/sweep/tree`.
Le worktree d'origine n'a pas ete modifie ; sa branche est depuis passee a
`b941dd8c`, les fichiers de la copie ont ete verifies contre `e2409868`.
Mesure du 2026-12-11 sur la
machine partagee (32 coeurs, charge ~12, `-j 6`, lancements sequentiels).

## Methode

`cmake` ne configure pas cet arbre sans les sources liftees
(`out/ppu/table.cpp`, `out/spu/spu_registry.cpp`), absentes d'un checkout
propre. `gen_targets.py` relit donc `CMakeLists.txt` et reconstruit chaque
cible a partir de son `add_executable` (avec `$<TARGET_OBJECTS:...>` et
`${GOWA_MEDIA_SOURCES}` developpes en lisant les globs), de ses
`target_include_directories`, `target_compile_definitions`,
`target_compile_options`, `target_link_options` et `target_link_libraries`, en
materialisant `ps3base_ppu_ops` en archive statique comme le fait CMake.
`gen_build.py` en tire un `build.ninja` (un objet par couple source/flags,
partage entre cibles). Chaque binaire est lance avec `timeout 300`.

Deux compilateurs, parce que `docs/PORTING.md:53` et
`docs/PORT-WEB-PROMPT.md:27` imposent clang et que gcc casse : le tableau
principal est le sweep **clang++**, le sweep g++ sert de contre-epreuve.
Flags : `-std=c++20 -O2 -g0 -march=x86-64-v3 -ffp-contract=off
-fno-strict-aliasing`.

Perimetre : 122 cibles `add_executable(X ...)` suivies d'un
`add_test(NAME X ...)`, dont **121** sont configurees ici et font le tableau ;
`wgpu_smoke` ne l'est pas, sa garde `if(EXISTS
third_party/wgpu-native/lib/libwgpu_native.so)` etant fausse dans ce
checkout. S'y ajoutent les **17** tests qui sont des scripts Python/shell
(139 `add_test` au total). Hors sweep : les cibles sans `add_test`
(`pipeline_cost`, `vdec_test`, `spu_live`, `spu_conformance`, `ps3base`),
plus `ppu_conformance` et `spu_bench`, gardees par des conditions non
satisfaites et non enregistrees aupres de ctest.

## Totaux (clang)

| mesure | valeur |
|---|---|
| cibles compilees et lancees | 121 |
| cibles vertes (rc=0, 0 KO) | 121 |
| cibles en echec | 0 |
| checks comptes dans les binaires | 4004836 |
| checks KO dans les binaires | 0 |
| tests scripts (sans binaire) | 17 |
| tests scripts en echec | 1 |
| binaires non compiles | 0 |

`ppu_op_fuzz` porte 4 000 296 des checks (un fuzz de 4 M de cas) ; sans lui le
reste de la surface en compte 4540.

27 binaires n'impriment pas de total (colonne `checks` a `-`) et rendent
seulement `rc=0` avec zero ligne `FAIL` : leur verdict est le code de sortie,
pas un compte.

## Tableau, trie par KO

| cible | checks | KO | rc | verdict |
|---|---|---|---|---|
| `ppu_op_fuzz` | 4000296 | 0 | 0 | OK |
| `cellfiber_handlers` | 237 | 0 | 0 | OK |
| `cellAudio` | 219 | 0 | 0 | OK |
| `nptrophy` | 216 | 0 | 0 | OK |
| `sysutil` | 211 | 0 | 0 | OK |
| `sysutil_handlers` | 211 | 0 | 0 | OK |
| `error_codes` | 206 | 0 | 0 | OK |
| `np` | 155 | 0 | 0 | OK |
| `np_restants` | 154 | 0 | 0 | OK |
| `netctl` | 141 | 0 | 0 | OK |
| `voice` | 135 | 0 | 0 | OK |
| `sysio` | 129 | 0 | 0 | OK |
| `commerce2` | 115 | 0 | 0 | OK |
| `spu_channel_conformance` | 104 | 0 | 0 | OK |
| `reasons_test` | 98 | 0 | 0 | OK |
| `savedata` | 91 | 0 | 0 | OK |
| `cellgame` | 86 | 0 | 0 | OK |
| `vdec_codec` | 82 | 0 | 0 | OK |
| `mmapper_conformance` | 76 | 0 | 0 | OK |
| `pamf_handlers` | 76 | 0 | 0 | OK |
| `spu91_test` | 76 | 0 | 0 | OK |
| `start_gate` | 76 | 0 | 0 | OK |
| `rsx_method_audit` | 67 | 0 | 0 | OK |
| `tus_handlers` | 66 | 0 | 0 | OK |
| `np3_handlers` | 64 | 0 | 0 | OK |
| `bgdl_handlers` | 63 | 0 | 0 | OK |
| `clans_handlers` | 63 | 0 | 0 | OK |
| `commerce2_hle` | 63 | 0 | 0 | OK |
| `pad_handlers` | 63 | 0 | 0 | OK |
| `pad_commands` | 57 | 0 | 0 | OK |
| `osk2_handlers` | 55 | 0 | 0 | OK |
| `listsave2` | 52 | 0 | 0 | OK |
| `fs4_handlers` | 51 | 0 | 0 | OK |
| `celp_handlers` | 50 | 0 | 0 | OK |
| `mic_handlers` | 44 | 0 | 0 | OK |
| `musicdecode_handlers` | 44 | 0 | 0 | OK |
| `refusal_handlers` | 38 | 0 | 0 | OK |
| `savedata_sd4` | 37 | 0 | 0 | OK |
| `savedata_scratch` | 36 | 0 | 0 | OK |
| `savedata_sd19` | 33 | 0 | 0 | OK |
| `bench_events` | 32 | 0 | 0 | OK |
| `msgdialog_policy` | 29 | 0 | 0 | OK |
| `syscb` | 29 | 0 | 0 | OK |
| `lwmutex_create` | 28 | 0 | 0 | OK |
| `unresolved_import` | 24 | 0 | 0 | OK |
| `l10n_convert` | 23 | 0 | 0 | OK |
| `sync_handlers` | 23 | 0 | 0 | OK |
| `memory_map` | 22 | 0 | 0 | OK |
| `avconf` | 21 | 0 | 0 | OK |
| `cellstorage` | 21 | 0 | 0 | OK |
| `host_write_invalidation` | 20 | 0 | 0 | OK |
| `rtc_handlers` | 18 | 0 | 0 | OK |
| `search_handlers` | 18 | 0 | 0 | OK |
| `pipeline_key` | 17 | 0 | 0 | OK |
| `pipeline_cache` | 15 | 0 | 0 | OK |
| `var_import` | 15 | 0 | 0 | OK |
| `hook_flags` | 14 | 0 | 0 | OK |
| `osk_event` | 14 | 0 | 0 | OK |
| `mouse_handlers` | 13 | 0 | 0 | OK |
| `game_handlers` | 12 | 0 | 0 | OK |
| `pngdec_src` | 12 | 0 | 0 | OK |
| `spurs` | 12 | 0 | 0 | OK |
| `celluserinfo_bounds` | 11 | 0 | 0 | OK |
| `np_basic` | 11 | 0 | 0 | OK |
| `reservation_race` | 11 | 0 | 0 | OK |
| `wgpu_map` | 11 | 0 | 0 | OK |
| `fs_fcntl_e0000017` | 10 | 0 | 0 | OK |
| `spurs_ef` | 10 | 0 | 0 | OK |
| `sync2_deadlk` | 10 | 0 | 0 | OK |
| `vdec_open_params` | 10 | 0 | 0 | OK |
| `fs_access` | 9 | 0 | 0 | OK |
| `spu_aot_variants` | 9 | 0 | 0 | OK |
| `stack_budget` | 9 | 0 | 0 | OK |
| `osk_dialog_info` | 8 | 0 | 0 | OK |
| `reservation_increment` | 8 | 0 | 0 | OK |
| `trp_parser` | 8 | 0 | 0 | OK |
| `vdec_slots` | 8 | 0 | 0 | OK |
| `write_paths` | 8 | 0 | 0 | OK |
| `cellgameexec` | 7 | 0 | 0 | OK |
| `fiber_stack` | 7 | 0 | 0 | OK |
| `np_presence` | 7 | 0 | 0 | OK |
| `reservation_line` | 7 | 0 | 0 | OK |
| `rtc_datetime` | 7 | 0 | 0 | OK |
| `savedata_arity` | 7 | 0 | 0 | OK |
| `cellfiber_contract` | 6 | 0 | 0 | OK |
| `list_walk_guard` | 6 | 0 | 0 | OK |
| `l10n_codes` | 5 | 0 | 0 | OK |
| `lv2_clock` | 5 | 0 | 0 | OK |
| `lwmutex_hle` | 5 | 0 | 0 | OK |
| `reservation_xproc` | 4 | 0 | 0 | OK |
| `guest_spinlock` | 3 | 0 | 0 | OK |
| `lock_counter` | 3 | 0 | 0 | OK |
| `lwmutex_contention` | 3 | 0 | 0 | OK |
| `memspace` | 2 | 0 | 0 | OK |
| `audio_ring` | - | 0 | 0 | OK |
| `build_id` | - | 0 | 0 | OK |
| `command_ring` | - | 0 | 0 | OK |
| `commit_if_merge` | - | 0 | 0 | OK |
| `crash_registers` | - | 0 | 0 | OK |
| `event_flag_output` | - | 0 | 0 | OK |
| `event_tryreceive` | - | 0 | 0 | OK |
| `guest_index_overflow` | - | 0 | 0 | OK |
| `guest_range` | - | 0 | 0 | OK |
| `hle_unique` | - | 0 | 0 | OK |
| `jpgdec_tail` | - | 0 | 0 | OK |
| `lv2_enosys` | - | 0 | 0 | OK |
| `pngdec_convert` | - | 0 | 0 | OK |
| `prx_get_module_id` | - | 0 | 0 | OK |
| `prx_load_list` | - | 0 | 0 | OK |
| `savedata_encrypted` | - | 0 | 0 | OK |
| `savedata_guards` | - | 0 | 0 | OK |
| `savedata_guest` | - | 0 | 0 | OK |
| `savedata_sfo` | - | 0 | 0 | OK |
| `savedata_userdata` | - | 0 | 0 | OK |
| `semaphore_post` | - | 0 | 0 | OK |
| `spu_dma_list` | - | 0 | 0 | OK |
| `spu_segments` | - | 0 | 0 | OK |
| `sync2_contract` | - | 0 | 0 | OK |
| `vdec_dest` | - | 0 | 0 | OK |
| `vdec_get_picture` | - | 0 | 0 | OK |
| `wgsl_map` | - | 0 | 0 | OK |

## Tests scripts (sans binaire)

| test | rc | verdict |
|---|---|---|
| `build_id_generator` | 0 | OK |
| `lift_stamp` | 0 | OK |
| `crash_stack` | 0 | OK |
| `ppu_dispatch_table` | 0 | OK |
| `check_guard_headers_used` | 0 | OK |
| `check_stub_success` | 0 | OK |
| `check_hle_guard_budget` | 0 | OK |
| `check_hle_write_guards_selftest` | 0 | OK |
| `check_hle_read_guards_selftest` | 0 | OK |
| `inline_hook_codegen` | 0 | OK |
| `ppu_seed_forms` | 0 | OK |
| `ppu_run_extent_table` | 0 | OK |
| `export_coverage` | 1 | ECHEC |
| `export_coverage_gate` | 0 | OK |
| `error_codes_ref` | 0 | OK |
| `check_tests` | 0 | OK |
| `check_range_extents` | 0 | OK |

## Cibles qui ne compilent pas

Aucune : les 121 binaires se compilent et se lient avec clang++.

## Notes d'environnement (pas des defauts de code)

- `export_coverage` echoue en `FileNotFoundError` sur
  `out/ppu/table.cpp` : le gate a besoin des sources liftees, absentes d'un
  checkout propre.
- `check_tests` compare les executables sur disque au registre ctest ; sans
  configuration CMake, il voit 0 et 0 et passe trivialement. Sa reussite ici
  ne prouve rien.
- `check_error_codes` (error_codes_ref) lit `/root/Dev/ps3/refs/rpcs3`, present
  sur cette machine seulement.

## Contre-epreuve g++

Meme arbre, memes flags, `g++` 13.3 : 121 binaires compiles et lies, 4004599
checks, 1 cible non verte. L'ecart de 237 checks avec clang est
exactement `cellfiber_handlers`, qui s'aborte sous gcc et rend ses 237 checks
sous clang (voir ci-dessous).

Deux echecs transitoires de la reconstruction, corriges dans `gen_build.py`
avant les sweeps finaux, disent ce que CMake fait et qu'un script ad hoc doit
reproduire :

- `osk2_handlers` ne compilait pas :
  `target_compile_definitions(... OSK2_MODULE="${CMAKE_SOURCE_DIR}/...")` doit
  passer la valeur entre guillemets (`-DOSK2_MODULE="/chemin"`), le test
  faisant `#include OSK2_MODULE`.
- `commit_if_merge` ne se liait pas : la cible porte
  `target_link_options(-fsanitize=address,undefined)`, sans quoi le lien
  echoue sur `__asan_report_load1` et `__ubsan_handle_*`.

## Ecarts gcc / clang

| cible | gcc | clang | checks gcc | checks clang |
|---|---|---|---|---|
| `cellfiber_handlers` | ECHEC | OK | - | 237 |

`cellfiber_handlers` s'aborte en `*** longjmp causes uninitialized stack
frame ***` quand il est compile par g++ -O2 : Ubuntu active
`_FORTIFY_SOURCE=3`, qui route `_longjmp` vers `__longjmp_chk`, et le saut
vers une pile de fibre (mmap separee) echoue la comparaison de pointeurs de
pile. Recompile avec clang++, le meme binaire rend 237 checks, 0 echec.
C'est la raison ecrite dans `docs/PORTING.md:53` : gcc casse.

## Verdict

Sur `e2409868`, la surface de test locale est verte : 121 cibles, 121
binaires compiles et lies, 0 check en echec sous le compilateur que le
depot impose. Les seules entrees non vertes sont liees a la machine de
mesure (`export_coverage` sans sources liftees) ou a un compilateur que le
depot exclut (gcc + fortify sur `cellfiber_handlers`).

