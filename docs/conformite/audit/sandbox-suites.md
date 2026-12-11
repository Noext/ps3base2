# Sandbox — toutes les suites après les derniers lots

Branche `hle-conformite`, commit `b3b93408` (« codes d'erreur: huit constantes fausses, et un
verificateur qui ne verifiait rien »). Sandbox Harbor `hle-conformite-xl`
(`sbx_npoqonlnbn`, 192.168.100.76, LXC, Debian 13), clone jetable `/workspace/sbx2`.

## Méthode

`add_test` de `CMakeLists.txt` parsé (parenthèses équilibrées, commentaires retirés) : 133
suites — 116 avec `add_executable`, 16 script `python3`, 1 script shell (`check_tests`,
inutilisable hors arbre CMake). Pour chaque suite exécutable,
la liste de sources de son `add_executable` est reprise telle quelle, plus la bibliothèque
`ps3base_ppu_ops` quand le bloc la lie, puis compilée à la main :

    g++ -std=c++20 -O1 -march=x86-64-v3 -ffp-contract=off -fno-strict-aliasing \
        -I runtime/include -I runtime/src -I runtime/src/hle -I runtime/src/lv2 \
        <sources de l'add_executable> -lpthread -ldl -lm

Exécution suite par suite, `timeout 120`, code de sortie réel conservé (les scripts python
sont lancés en `exec`, pas derrière un `cd -` qui écrasait leur statut). g++ 14.2.0, et
`clang++` installé dans le sandbox parce que `tests/crash_stack.py` l'exige pour compiler sa
sonde.

## Résultat

- **133 `add_test`** : 129 verts, 0 échec d'assertion, **4 004 601 checks** au total.
- 3 suites sans verdict exploitable ici, aucune pour une raison de code :
  `check_tests` (exige un arbre CMake avec `CMakeCache.txt`), `error_codes_ref` (sort 77 :
  `refs/rpcs3` absent d'un clone), `wgpu_smoke` (CMake ne l'enregistre que si
  `WGPU_DIR/lib/libwgpu_native.so` existe — absent d'un checkout propre).
- 1 suite bloquée par l'environnement : `export_coverage` reçoit
  `${PS3BASE_GENERATED_DIR}/table.cpp`, c'est-à-dire `out/ppu/table.cpp`, matériel généré
  absent par conception (aucune levée dans le sandbox).
- **Aucune cible ne refuse de compiler.** Deux constructions ont demandé une reprise du
  harnais, pas du code : `wgpu_map` tire son objet de `$<TARGET_OBJECTS:wgpu_map_obj>` (remplacé
  par `runtime/src/gpu/wgpu_map.cpp`), et `osk2_handlers` / `build_id` portent une
  `target_compile_definitions` que la première génération de commandes avait découpée
  (`-D PRIVATE -D "PS3BASE_BUILD_ID=\"` …). Recompilés avec la définition intacte : verts.

Un `—` en colonne checks signifie que la suite n'imprime pas de décompte (elle n'imprime que
son nombre d'échecs, 0), pas qu'elle n'a rien vérifié.

## Le seul signal à traiter : `check_range_extents`

La suite sort 0, mais elle imprime :

    hle/sceNpCommerce2.cpp:574  guard covers 0x4, read param+0x4 (width 4) reaches 0x8
    1 guard(s) too short

Le handler `sceNpCommerce2DoProductCodeStartAsync` valide `vm::range_mapped(param, 4)`
(0x0–0x4), puis lit `vm::read32(param + 0x04)` (0x4–0x8). Un appelant qui mappe 4 octets dont
le premier mot vaut `CODE_PARAM_SIZE` passe le pré-contrôle et fait lire hors du mappage.

Et le câblage ctest ne l'attrape pas : `FAIL_REGULAR_EXPRESSION
"guard\(s\) too short[^0]*[1-9]"` (CMakeLists.txt:1754) ne correspond à rien dans la sortie du
script, qui écrit `N guard(s) too short` avec N *avant* le texte. Vérifié par `re.search` sur
le log : `False`. Sous ctest, la suite est donc verte alors qu'elle signale un guard trop
court — exactement le mode d'échec que sa propre documentation décrit.

## Tableau

| test | checks | échecs | état |
|---|---:|---:|---|
| `lv2_enosys` | 3 | 0 | vert |
| `hook_flags` | 14 | 0 | vert |
| `celluserinfo_bounds` | 11 | 0 | vert |
| `build_id` | — | 0 | vert |
| `build_id_generator` | 6 | 0 | vert |
| `cellfiber_contract` | 6 | 0 | vert |
| `cellfiber_handlers` | 237 | 0 | vert |
| `lift_stamp` | 6 | 0 | vert |
| `crash_stack` | 1 | 0 | vert |
| `ppu_dispatch_table` | 4 | 0 | vert |
| `check_guard_headers_used` | 14 | 0 | vert |
| `check_stub_success` | — | 0 | vert |
| `lv2_clock` | 5 | 0 | vert |
| `fs_access` | 9 | 0 | vert |
| `stack_budget` | 9 | 0 | vert |
| `np_basic` | 11 | 0 | vert |
| `spurs_ef` | 10 | 0 | vert |
| `fiber_stack` | 7 | 0 | vert |
| `vdec_slots` | 8 | 0 | vert |
| `savedata_scratch` | 28 | 0 | vert |
| `savedata_guards` | — | 0 | vert |
| `hle_unique` | — | 0 | vert |
| `jpgdec_tail` | — | 0 | vert |
| `trp_parser` | 8 | 0 | vert |
| `sync2_contract` | — | 0 | vert |
| `savedata_sfo` | — | 0 | vert |
| `savedata_encrypted` | — | 0 | vert |
| `crash_registers` | — | 0 | vert |
| `savedata_userdata` | 7 | 0 | vert |
| `l10n_codes` | 5 | 0 | vert |
| `savedata_guest` | — | 0 | vert |
| `rtc_datetime` | 7 | 0 | vert |
| `vdec_open_params` | 10 | 0 | vert |
| `np_presence` | 7 | 0 | vert |
| `osk_dialog_info` | 8 | 0 | vert |
| `pngdec_src` | 12 | 0 | vert |
| `check_hle_guard_budget` | 1 | 0 | vert |
| `check_hle_write_guards_selftest` | 4 | 0 | vert |
| `check_hle_read_guards_selftest` | 4 | 0 | vert |
| `inline_hook_codegen` | 11 | 0 | vert |
| `ppu_seed_forms` | 16 | 0 | vert |
| `ppu_run_extent_table` | 5 | 0 | vert |
| `export_coverage` | — | — | environnement bloquant (out/ppu/table.cpp) |
| `export_coverage_gate` | — | 0 | vert |
| `memory_map` | 22 | 0 | vert |
| `spu_aot_variants` | 9 | 0 | vert |
| `spu_channel_conformance` | 104 | 0 | vert |
| `spu_dma_list` | 64 | 0 | vert |
| `pipeline_key` | 17 | 0 | vert |
| `pipeline_cache` | 15 | 0 | vert |
| `wgsl_map` | — | 0 | vert |
| `command_ring` | — | 0 | vert |
| `audio_ring` | — | 0 | vert |
| `wgpu_map` | 11 | 0 | vert |
| `bench_events` | 32 | 0 | vert |
| `pad_commands` | 57 | 0 | vert |
| `memspace` | 2 | 0 | vert |
| `spurs` | 12 | 0 | vert |
| `mmapper_conformance` | 76 | 0 | vert |
| `wgpu_smoke` | — | — | non enregistré (pas de wgpu-native) |
| `reservation_xproc` | 4 | 0 | vert |
| `write_paths` | 8 | 0 | vert |
| `lock_counter` | 3 | 0 | vert |
| `guest_spinlock` | 3 | 0 | vert |
| `reservation_increment` | 8 | 0 | vert |
| `reservation_line` | 7 | 0 | vert |
| `lwmutex_contention` | 3 | 0 | vert |
| `lwmutex_create` | 28 | 0 | vert |
| `start_gate` | 76 | 0 | vert |
| `lwmutex_hle` | 5 | 0 | vert |
| `host_write_invalidation` | 20 | 0 | vert |
| `reservation_race` | 11 | 0 | vert |
| `list_walk_guard` | 6 | 0 | vert |
| `cellgame` | 86 | 0 | vert |
| `cellgameexec` | 7 | 0 | vert |
| `savedata` | 91 | 0 | vert |
| `savedata_sd4` | 36 | 0 | vert |
| `rsx_method_audit` | 67 | 0 | vert |
| `sysio` | 129 | 0 | vert |
| `fs_fcntl_e0000017` | 10 | 0 | vert |
| `error_codes` | 206 | 0 | vert |
| `error_codes_ref` | — | — | skip 77 (refs/rpcs3 absent) |
| `commerce2` | 115 | 0 | vert |
| `commerce2_hle` | 63 | 0 | vert |
| `netctl` | 141 | 0 | vert |
| `osk_event` | 14 | 0 | vert |
| `cellstorage` | 21 | 0 | vert |
| `listsave2` | 51 | 0 | vert |
| `sync2_deadlk` | 10 | 0 | vert |
| `sync_handlers` | 23 | 0 | vert |
| `savedata_arity` | 7 | 0 | vert |
| `pad_handlers` | 63 | 0 | vert |
| `game_handlers` | 12 | 0 | vert |
| `pamf_handlers` | 76 | 0 | vert |
| `mouse_handlers` | 13 | 0 | vert |
| `search_handlers` | 18 | 0 | vert |
| `rtc_handlers` | 18 | 0 | vert |
| `musicdecode_handlers` | 44 | 0 | vert |
| `refusal_handlers` | 38 | 0 | vert |
| `mic_handlers` | 44 | 0 | vert |
| `l10n_convert` | 23 | 0 | vert |
| `msgdialog_policy` | 29 | 0 | vert |
| `np` | 145 | 0 | vert |
| `np_restants` | 154 | 0 | vert |
| `np3_handlers` | 64 | 0 | vert |
| `osk2_handlers` | 55 | 0 | vert |
| `fs4_handlers` | 51 | 0 | vert |
| `clans_handlers` | 63 | 0 | vert |
| `tus_handlers` | 66 | 0 | vert |
| `celp_handlers` | 50 | 0 | vert |
| `bgdl_handlers` | 63 | 0 | vert |
| `nptrophy` | 216 | 0 | vert |
| `avconf` | 21 | 0 | vert |
| `sysutil` | 211 | 0 | vert |
| `sysutil_handlers` | 211 | 0 | vert |
| `syscb` | 29 | 0 | vert |
| `voice` | 135 | 0 | vert |
| `cellAudio` | 219 | 0 | vert |
| `ppu_op_fuzz` | 4000296 | 0 | vert |
| `pngdec_convert` | — | 0 | vert |
| `commit_if_merge` | — | 0 | vert |
| `guest_index_overflow` | — | 0 | vert |
| `prx_load_list` | — | 0 | vert |
| `prx_get_module_id` | — | 0 | vert |
| `event_tryreceive` | — | 0 | vert |
| `event_flag_output` | — | 0 | vert |
| `semaphore_post` | — | 0 | vert |
| `guest_range` | — | 0 | vert |
| `spu_segments` | — | 0 | vert |
| `vdec_dest` | — | 0 | vert |
| `vdec_get_picture` | — | 0 | vert |
| `check_tests` | — | — | non exécutable ici (exige un arbre CMake) |
| `check_range_extents` | — | 0 | vert, mais signale 1 guard trop court |

## Notes d'exécution

- L'hôte était chargé par d'autres locataires (`/proc/loadavg` à ~95, 22 sessions) pendant
  toute la campagne ; compilation et exécution ralenties, sans effet sur les verdicts.
- `ppu_op_fuzz` à lui seul rend 4 000 296 checks ; le reste des suites en rend 4 305.
- `check_range_extents` est aussi le cas où le décompte automatique ne s'applique pas : le
  script n'imprime pas de « N checks », seulement sa liste de hits et le total de guards.
