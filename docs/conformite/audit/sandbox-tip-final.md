# Le tip final — les 122 cibles de test sur `f3b909eb`

**Commit verifie** `hle-conformite` @ `f3b909eb` (« audit: le blocage du lift des imports de donnee, chiffre »), tip du worktree `.agents/worktrees/hle-conformite`, 16 commits au-dessus de `unifie`.
**Ou** sandbox Harbor `hle-conformite-xl` (`sbx_npoqonlnbn`, Debian 13, g++ 14.2.0, `nproc` 32), clone jetable `/root/tip` obtenu depuis `git bundle`.
**Quand** 11 decembre 2026, 19h35–19h41 UTC (compilation 310,3 s murales a `-P 4`, executions 28,0 s cumulees).
**But** lancer **toutes** les cibles de `CMakeLists.txt` qui portent un `add_test`, harnais regenere depuis le fichier, sur le tip qui suit la passe a `90a32821` (118 cibles vertes) et les quatre cibles ajoutees depuis.

## Methode

1. `git bundle create /tmp/opencode/tip-final.bundle hle-conformite` : 113 285 541 octets, md5 `4ea90a4197c51d402ca12da77a526048`. Transfert par `sandbox_repo_serve` (`direction=upload`) puis `curl -fT` : **HTTP 200, 113 285 541 octets envoyes**, md5 identique dans le sandbox. Le bundle local a ete supprime apres transfert. Clone : `git clone -b hle-conformite /workspace/tip.bundle /root/tip`, sur `f3b909eb5568262726e5773a9abafd275557baf5`.
2. La liste des cibles et leurs sources ne sont pas retapees : elles sont **extraites de `CMakeLists.txt`** par `/tmp/opencode/gen_tip.py`, qui reutilise le tokenizer de `parse_cmake.py` et resout `add_executable`, `add_test`, `target_include_directories`, `target_compile_definitions`, `target_compile_options`, `target_link_libraries`, `set(...)` et `file(GLOB ...)`. `platform_contract`, qui n'existe que dans la branche `PS3BASE_PLATFORM_ONLY`, est materialise depuis l'appel `ps3base_platform_test(platform_contract tests/platform_contract.cpp)`.
3. Comptage des `add_test` du fichier, pour que le nombre soit auditable :

   | | nombre |
   |---|---:|
   | `add_test` dans `CMakeLists.txt` | **139** |
   | dont `COMMAND` est un executable du fichier | 121 |
   | dont `COMMAND` est un script (`python3`, `${Python3_EXECUTABLE}`, `check-tests.sh`) | 17 |
   | dont c'est le gabarit `${name}` de `ps3base_platform_test()` | 1 |
   | **cibles lancees ici** (121 + `platform_contract`) | **122** |

   Les 17 tests-scripts sont hors perimetre « une cible, un binaire » : ce sont des generateurs et des verificateurs — `build_id_generator`, `lift_stamp`, `crash_stack`, `ppu_dispatch_table`, `ppu_seed_forms`, `ppu_run_extent_table`, `export_coverage`, `export_coverage_gate`, `error_codes_ref`, `check_tests`, `check_range_extents`, `check_guard_headers_used`, `check_stub_success`, `check_hle_guard_budget`, `check_hle_write_guards_selftest`, `check_hle_read_guards_selftest`, `inline_hook_codegen`. Sept `add_executable` n'ont aucun `add_test` et ne sont donc pas des tests : `ps3base`, `pipeline_cost`, `ppu_conformance`, `spu_bench`, `spu_live`, `vdec_test`, `spu_conformance`.
4. Ligne de compilation, celle de la cible CMake :
   `g++ -std=c++20 -O0 -march=native -I runtime/include -I runtime/src -I runtime/src/hle -I runtime/src/lv2 -I runtime/src/gpu -I runtime/src/spu <includes de la cible> -D<defines de la cible> <flags de la cible> -pthread <sources> -ldl -pthread`
   Les sources de la bibliotheque liee sont jointes (`ps3base_ppu_ops` pour 9 cibles — `celluserinfo_bounds`, `savedata_sfo`, `savedata_encrypted`, `savedata_guest`, `spu_channel_conformance`, `ppu_op_fuzz`, `pngdec_convert`, `prx_get_module_id`, `platform_contract` — et `wgpu_map_obj` pour `wgpu_smoke`), et retirees puis recompilees si le link signale un doublon. Les `-D` textuels gardent leurs guillemets (`PS3BASE_BUILD_ID="0123abcd-dirty+4567ef89-dirty-2026-12-11"` pour `build_id`, `OSK2_MODULE="/root/tip/runtime/src/hle/cellOskDialog.cpp"` pour `osk2_handlers`) ; sans le prefixe `-D` le link de `build_id` echoue sur `ld: cannot find PS3BASE_BUILD_ID=...` — defaut de mon harnais corrige avant le passage retenu, pas defaut du depot.
5. Les arguments de `add_test` sont passes (`${CMAKE_SOURCE_DIR}` pour `savedata_guards`, `hle_unique`, `jpgdec_tail`, `sync2_contract`, `savedata_sd4`, `savedata_sd19`, `rsx_method_audit` ; le chemin de `crash.cpp` pour `crash_registers`).
6. Execution **sequentielle** apres compilation `-P 4`, chaque binaire sous `timeout 300`, `cwd=/root/tip`. Logs de build et d'execution, plus `summary.json`, conserves dans `/root/tip_final_logs.tgz` (11,3 Mo, 365 fichiers) du sandbox.

## Resultat

| | |
|---|---:|
| cibles lancees | **122** |
| compilent (code 0) | **121** |
| **vertes** (code 0, 0 echec) | **121** |
| **KO** | **1** (`wgpu_smoke`, build) |
| checks cumules (97 suites qui publient un compteur) | **4 004 866** |
| echecs cumules | **0** |

Aucun avertissement de compilation dans les 122 `*.build.log` (`grep -il warning` : 0 fichier). Aucun `FAILED` dans les 122 `*.run.log`. Aucun timeout.

Les 4 004 866 checks sont domines par `ppu_op_fuzz` (4 000 296 a lui seul) : hors lui, **4 570 checks**. Les 24 suites qui n'impriment pas de compteur impriment leur verdict ; il est cite plus bas (97 + 24 = 121 cibles vertes).

## Le KO

`wgpu_smoke` :

```
tests/wgpu_smoke.cpp:20:10: fatal error: webgpu/webgpu.h: No such file or directory
   20 | #include <webgpu/webgpu.h>
      |          ^~~~~~~~~~~~~~~~~
compilation terminated.
```

Ce n'est pas une regression du tip. Dans `CMakeLists.txt` l'`add_executable` et son `add_test` sont sous `if(EXISTS "${WGPU_DIR}/lib/libwgpu_native.so")`, et l'arbre n'a pas de `third_party/wgpu-native` : sur cette machine **la cible n'existe pas**, `ctest` ne la liste pas, le build normal ne la compile pas. Le test a ete tente quand meme pour ne pas le passer sous silence ; il echoue sur l'en-tete de la dependance absente.

## Tableau complet

| test | checks | echecs | rc | verdict |
|---|---:|---:|---:|---|
| `audio_ring` | - | 0 | 0 | **OK** |
| `avconf` | 21 | 0 | 0 | **OK** |
| `bench_events` | 32 | 0 | 0 | **OK** |
| `bgdl_handlers` | 63 | 0 | 0 | **OK** |
| `build_id` | - | - | 0 | **OK** |
| `cellAudio` | 219 | 0 | 0 | **OK** |
| `cellfiber_contract` | 6 | 0 | 0 | **OK** |
| `cellfiber_handlers` | 237 | 0 | 0 | **OK** |
| `cellgame` | 86 | 0 | 0 | **OK** |
| `cellgameexec` | 7 | 0 | 0 | **OK** |
| `cellstorage` | 21 | 0 | 0 | **OK** |
| `celluserinfo_bounds` | 11 | 0 | 0 | **OK** |
| `celp_handlers` | 50 | 0 | 0 | **OK** |
| `clans_handlers` | 63 | 0 | 0 | **OK** |
| `command_ring` | - | 0 | 0 | **OK** |
| `commerce2` | 115 | 0 | 0 | **OK** |
| `commerce2_hle` | 63 | 0 | 0 | **OK** |
| `commit_if_merge` | - | 0 | 0 | **OK** |
| `crash_registers` | - | - | 0 | **OK** |
| `error_codes` | 206 | 0 | 0 | **OK** |
| `event_flag_output` | - | 0 | 0 | **OK** |
| `event_tryreceive` | - | 0 | 0 | **OK** |
| `fiber_stack` | 7 | 0 | 0 | **OK** |
| `fs4_handlers` | 51 | 0 | 0 | **OK** |
| `fs_access` | 9 | 0 | 0 | **OK** |
| `fs_fcntl_e0000017` | 10 | 0 | 0 | **OK** |
| `game_handlers` | 12 | 0 | 0 | **OK** |
| `guest_index_overflow` | - | 0 | 0 | **OK** |
| `guest_range` | - | 0 | 0 | **OK** |
| `guest_spinlock` | 3 | 0 | 0 | **OK** |
| `hle_unique` | - | - | 0 | **OK** |
| `hook_flags` | 14 | 0 | 0 | **OK** |
| `host_write_invalidation` | 20 | 0 | 0 | **OK** |
| `jpgdec_tail` | - | - | 0 | **OK** |
| `l10n_codes` | 5 | 0 | 0 | **OK** |
| `l10n_convert` | 23 | 0 | 0 | **OK** |
| `list_walk_guard` | 6 | 0 | 0 | **OK** |
| `listsave2` | 52 | 0 | 0 | **OK** |
| `lock_counter` | 3 | 0 | 0 | **OK** |
| `lv2_clock` | 5 | 0 | 0 | **OK** |
| `lv2_enosys` | 3 | - | 0 | **OK** |
| `lwmutex_contention` | 3 | 0 | 0 | **OK** |
| `lwmutex_create` | 28 | 0 | 0 | **OK** |
| `lwmutex_hle` | 5 | 0 | 0 | **OK** |
| `memory_map` | 22 | - | 0 | **OK** |
| `memspace` | 2 | 0 | 0 | **OK** |
| `mic_handlers` | 44 | 0 | 0 | **OK** |
| `mmapper_conformance` | 76 | 0 | 0 | **OK** |
| `mouse_handlers` | 13 | 0 | 0 | **OK** |
| `msgdialog_policy` | 29 | 0 | 0 | **OK** |
| `musicdecode_handlers` | 44 | 0 | 0 | **OK** |
| `netctl` | 141 | 0 | 0 | **OK** |
| `np` | 145 | 0 | 0 | **OK** |
| `np3_handlers` | 64 | 0 | 0 | **OK** |
| `np_basic` | 11 | 0 | 0 | **OK** |
| `np_presence` | 7 | 0 | 0 | **OK** |
| `np_restants` | 154 | 0 | 0 | **OK** |
| `nptrophy` | 216 | 0 | 0 | **OK** |
| `osk2_handlers` | 55 | 0 | 0 | **OK** |
| `osk_dialog_info` | 8 | 0 | 0 | **OK** |
| `osk_event` | 14 | 0 | 0 | **OK** |
| `pad_commands` | 57 | - | 0 | **OK** |
| `pad_handlers` | 63 | 0 | 0 | **OK** |
| `pamf_handlers` | 76 | 0 | 0 | **OK** |
| `pipeline_cache` | 15 | 0 | 0 | **OK** |
| `pipeline_key` | 17 | 0 | 0 | **OK** |
| `platform_contract` | 18 | 0 | 0 | **OK** |
| `pngdec_convert` | - | 0 | 0 | **OK** |
| `pngdec_src` | 12 | 0 | 0 | **OK** |
| `ppu_op_fuzz` | 4000296 | 0 | 0 | **OK** |
| `prx_get_module_id` | - | 0 | 0 | **OK** |
| `prx_load_list` | - | 0 | 0 | **OK** |
| `reasons_test` | 94 | 0 | 0 | **OK** |
| `refusal_handlers` | 38 | 0 | 0 | **OK** |
| `reservation_increment` | 8 | 0 | 0 | **OK** |
| `reservation_line` | 7 | 0 | 0 | **OK** |
| `reservation_race` | 11 | 0 | 0 | **OK** |
| `reservation_xproc` | 4 | 0 | 0 | **OK** |
| `rsx_method_audit` | 67 | 0 | 0 | **OK** |
| `rtc_datetime` | 7 | 0 | 0 | **OK** |
| `rtc_handlers` | 18 | 0 | 0 | **OK** |
| `savedata` | 91 | 0 | 0 | **OK** |
| `savedata_arity` | 7 | 0 | 0 | **OK** |
| `savedata_encrypted` | - | - | 0 | **OK** |
| `savedata_guards` | - | - | 0 | **OK** |
| `savedata_guest` | - | - | 0 | **OK** |
| `savedata_scratch` | 36 | 0 | 0 | **OK** |
| `savedata_sd19` | 33 | 0 | 0 | **OK** |
| `savedata_sd4` | 37 | 0 | 0 | **OK** |
| `savedata_sfo` | - | - | 0 | **OK** |
| `savedata_userdata` | 7 | - | 0 | **OK** |
| `search_handlers` | 18 | 0 | 0 | **OK** |
| `semaphore_post` | - | 0 | 0 | **OK** |
| `spu91_test` | 76 | 0 | 0 | **OK** |
| `spu_aot_variants` | 9 | 0 | 0 | **OK** |
| `spu_channel_conformance` | 104 | 0 | 0 | **OK** |
| `spu_dma_list` | 64 | 0 | 0 | **OK** |
| `spu_segments` | - | 0 | 0 | **OK** |
| `spurs` | 12 | 0 | 0 | **OK** |
| `spurs_ef` | 10 | 0 | 0 | **OK** |
| `stack_budget` | 9 | 0 | 0 | **OK** |
| `start_gate` | 76 | 0 | 0 | **OK** |
| `sync2_contract` | - | - | 0 | **OK** |
| `sync2_deadlk` | 10 | 0 | 0 | **OK** |
| `sync_handlers` | 23 | 0 | 0 | **OK** |
| `syscb` | 29 | 0 | 0 | **OK** |
| `sysio` | 129 | 0 | 0 | **OK** |
| `sysutil` | 211 | 0 | 0 | **OK** |
| `sysutil_handlers` | 211 | 0 | 0 | **OK** |
| `trp_parser` | 8 | 0 | 0 | **OK** |
| `tus_handlers` | 66 | 0 | 0 | **OK** |
| `unresolved_import` | 24 | 0 | 0 | **OK** |
| `vdec_codec` | 82 | 0 | 0 | **OK** |
| `vdec_dest` | - | 0 | 0 | **OK** |
| `vdec_get_picture` | - | 0 | 0 | **OK** |
| `vdec_open_params` | 10 | 0 | 0 | **OK** |
| `vdec_slots` | 8 | 0 | 0 | **OK** |
| `voice` | 135 | 0 | 0 | **OK** |
| `wgpu_map` | 11 | 0 | 0 | **OK** |
| `wgpu_smoke` | - | - | 1 | **KO (build)** |
| `wgsl_map` | - | 0 | 0 | **OK** |
| `write_paths` | 8 | - | 0 | **OK** |

## Les 24 suites sans compteur, et leur verdict

| test | sortie terminale |
|---|---|
| `audio_ring` | `audio_ring: 0 failures` |
| `build_id` | `build_id: 0123abcd-dirty+4567ef89-dirty-2026-12-11` |
| `command_ring` | `command_ring: 0 failures` |
| `commit_if_merge` | `commit_if_merge: 0 failures` |
| `crash_registers` | `ok: the crash report shows all 32 GPRs` |
| `event_flag_output` | `event_flag_output: 0 failures` |
| `event_tryreceive` | `event_tryreceive: 0 failures` |
| `guest_index_overflow` | `guest_index_overflow: 0 failures` |
| `guest_range` | `guest_range: 0 failures` |
| `hle_unique` | `ok: 506 handlers, no duplicates, across 42 files` |
| `jpgdec_tail` | `ok: cellJpgDec tail pinned` |
| `pngdec_convert` | `pngdec_convert: ok (0 failures)` |
| `prx_get_module_id` | `prx_get_module_id: 0 failures` |
| `prx_load_list` | `prx_load_list: 0 failures` |
| `savedata_encrypted` | `ok: entropy separates a console save from a written one` |
| `savedata_guards` | `ok: 3 savedata guards present` |
| `savedata_guest` | `ok: guest offsets read correctly, unmapped pointer refused` |
| `savedata_sfo` | `ok: seven keys, formats, maximums and values` |
| `semaphore_post` | `semaphore_post: 0 failures` |
| `spu_segments` | `spu_segments: 0 failures` |
| `sync2_contract` | `ok: cellSync2 contract pinned` |
| `vdec_dest` | `vdec_dest: 0 failures` |
| `vdec_get_picture` | `vdec_get_picture: 0 failures` |
| `wgsl_map` | `wgsl_map: 53 entries, 2 rewrites, 0 failures` |

## Ce que ces chiffres ne disent pas

- `-O0 -march=native` mesure la logique, pas la performance ; aucune conclusion de latence ne sort de ce passage. Les durees d'execution citees (`savedata_sd19` 3,05 s, `lwmutex_contention` 6,86 s, `reservation_increment` 7,74 s, `listsave2` 2,71 s) sont des attentes du contrat ou des courses, pas un cout de calcul.
- Le sandbox est une machine **partagee** : `loadavg` 78,63 au lancement, 24,90 / 38,04 / 50,77 pendant la compilation. Les suites a files et threads (`*_handlers`, `voice`, `cellAudio`, `spu_channel_conformance`) ont tourne dessus sans echec, mais une suite sensible au temps ne prouve pas la meme chose sur une machine chargee.
- **Le premier essai est nul et n'est pas compte.** Il tournait dans `/workspace/tip` ; un clone a ete supprime par une session concurrente du meme sandbox — sessions `sshd`/SFTP actives, `git clone` disparu, sources absentes — d'ou 7 echecs de compilation (`write_paths`, `mmapper_conformance`, `start_gate`, `guest_spinlock`, `reservation_increment`, `reservation_line`, `lwmutex_contention`), plus `wgpu_smoke` (dependance absente, attendu) et `build_id` (defaut de harnais corrige depuis). La relance complete a ete faite depuis `/root/tip`, hors de `/workspace` ; les chiffres ci-dessus sont ceux de cette relance unique et coherente.
- Cinq suites publient `N checks` sans champ d'echecs et sortent 0 : `lv2_enosys` (3), `savedata_userdata` (7), `memory_map` (22), `pad_commands` (57), `write_paths` (8). Leur compteur est lu sur leur ligne explicite (`3 checks`, `22 checks passed (0 failed)`, `57/57 checks passed`), pas deduit.
- Les compteurs ont bouge depuis la passe a `90a32821`, les commits du tip ayant durci des suites : `vdec_codec` 79 -> **82**, `spu91_test` 75 -> **76**, `listsave2` 51 -> **52**, `savedata_sd4` 36 -> **37** ; `savedata_sd19` reste a 33. Le reste est stable (`nptrophy` 216, `cellfiber_handlers` 237, `error_codes` 206, `voice` 135, `netctl` 141).

## Reproduire

```sh
# dans le worktree
git bundle create /tmp/opencode/tip-final.bundle hle-conformite
# transfert sandbox_repo_serve (direction=upload) puis:
curl -fT /tmp/opencode/tip-final.bundle '<url>'
# dans le sandbox
git clone -b hle-conformite /workspace/tip.bundle /root/tip
python3 /tmp/opencode/gen_tip.py /root/tip > /root/tip_plan.json   # relit CMakeLists.txt
python3 /tmp/opencode/run_tip.py /root/tip /root/tip_plan.json /tmp/tipout
```

## Nettoyage

Le clone `/root/tip` a ete supprime apres le passage (avant suppression, `git status --porcelain -uno` etait vide : les seules traces sont quatre journaux non suivis ecrits par les tests eux-memes, `bgdl_test.log`, `reasons_test.log`, `rsx2_test.mirror.log`, `unresolved_import.log`). Le bundle du sandbox et le clone `/workspace/tip` ont ete supprimes. Le sandbox `hle-conformite-xl` est conserve (consigne), avec `/root/tip_final_logs.tgz` comme matiere premiere de ce tableau ; aucun sandbox n'a ete supprime.
