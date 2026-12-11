# gta-xbox-runtime -> unifie : portée du merge (audit lecture seule)

Date : 2026-12-11. Aucune commande d'écriture git, aucun build, aucune exécution.

## 0. État vérifié du dépôt (écarts avec la demande)

| Fait demandé | Constat |
|---|---|
| tip `412a3c2a` | **le tip réel de `gta-xbox-runtime` est `3516f21f`**. `412a3c2a` en est l'ancêtre à 3 commits près ; le seul fichier qui les sépare est `runtime/src/gpu/fp_decompiler.cpp` (+9/−1). Toutes les conclusions ci-dessous valent pour `3516f21f` et donc pour `412a3c2a`. |
| 592 commits | **595** (`git rev-list --count main..gta-xbox-runtime`) |
| 235 fichiers | **235** confirmé, 149 A / 86 M, +31992 / −549 |
| base `main` = `78853439` | confirmé (`7885343974f73cf45b1949e0a58df290a1433312`) |
| gta-sa-runtime `4a9894d0` contenu jusqu'à `d0ca90dd` | confirmé : `d0ca90dd` est ancêtre de `gta-xbox-runtime` ; `4a9894d0` a 11 commits au-delà de `d0ca90dd` |

Point de méthode : `AGENTS.md` et le diff montrent que cette branche **n'est pas seulement Xbox**.
Elle contient trois choses empilées : (1) un durcissement massif du runtime commun
(HLE, LV2, gardes, tests, doc), (2) la couche UWP/WebGPU, (3) les réglages GTA.
Les buckets ci-dessous séparent ces trois couches ; le bucket A est de loin le plus gros
et c'est lui qui porte la valeur pour R&C2, SSX, LEGO Marvel et GTA SA PC.

---

## 1. Bucket A — code commun portable (à merger, bon pour tous les titres)

**191 fichiers.** Aucune dépendance nouvelle sur le chemin Linux (voir Q1).

### `runtime/src/` — 77 fichiers
- `runtime/src/` (racine, 27) : `backtrace_port.cpp` M, `build_id.cpp` A, `codewatch.cpp` M,
  `crash.cpp` M, `critpath.cpp` M, `fps_unlock.cpp` M, `gowa_stubs.cpp` M, `hooks.cpp` M,
  `host.cpp` M, `host_input.cpp` M, `hostsleep.cpp` M, `image_fallback.cpp` A, `loader.cpp` M,
  `log.cpp` M, `main.cpp` M, `placement.cpp` M, `ppu_ops.cpp` M, `ppu_runtime.cpp` M,
  `reservation.cpp` M, `start_gate.cpp` M, `symbols.cpp` A, `thread.cpp` M,
  `wasm_entry.cpp` M, `window_title.cpp` M.
- `runtime/src/lv2/` (17) : `event.cpp/.h`, `fs.cpp`, `object.cpp/.h`, `ppu_thread.cpp`,
  `process.cpp`, `prx.cpp`, `prx.h` A, `rsx.cpp`, `spu.cpp`, `spu_segments.h` A,
  `sync.cpp/.h`, `syscall_table.h`, `waitstats.h` A.
- `runtime/src/hle/` (20) : `cellAudio`, `cellFiber`, `cellGame`, `cellGcmSys`, `cellImageDec`,
  `cellL10n`, `cellNetCtl`, `cellOskDialog`, `cellPad`, `cellRtc`, `cellSaveData`, `cellSpurs`,
  `cellSysutil`, `cellUserInfo`, `cellVdec`, `cellVoice`, `np.cpp`, `sceNpCommerce2`,
  `sceNpTrophy`, `sysPrxForUser`, plus `savedata_hle.h` M, `savedata_sfo.cpp/.h` A.
- `runtime/src/gpu/` (9) : `command_ring.cpp`, `fp_decompiler.cpp/.h`, `ring.cpp`,
  `rsx_renderer.cpp` (+1010, le gros du travail), `shader_compiler.cpp/.h`,
  `texture_decode.cpp/.h`, `vp_decompiler.cpp/.h`.
  *(les 3 fichiers wgpu/vk_nop sont en bucket B, voir plus bas)*
- `runtime/src/jobsys/edge_consumer.cpp` M, `runtime/src/loader.cpp` M,
  `runtime/src/launcher/launcher_win32.cpp` M (5 lignes), `runtime/src/ppu_ops.cpp` M.

### `runtime/include/` — 29 fichiers
`gpu/presenter.h` M (+10 : `end_frame_host()`), `ppu/ops.h` M (+11),
`runtime/build_id.h` A, `codewatch.h` M, `command_ring.h` M, `compat.h` M,
`fiber_stack.h` A, `fs_access.h` A, `guest_argv.h` A, `guest_range.h` A, `image.h` M,
`lv2_clock.h` A, `merge_bytes.h` A, `np_basic.h` A, `np_presence.h` A, `osk_dialog_info.h` A,
`pgwrite.h` M, `pngdec_src.h` A, `reservation.h` M, `rtc_datetime.h` A,
`savedata_scratch.h` A, `spurs_ef.h` A, `stack_budget.h` A, `symbols.h` A, `thread.h` M,
`vdec_dest.h` A, `vdec_open_params.h` A, `vdec_slots.h` A, `runtime/wgpu_map.h` M
(le diff est **un commentaire** : il retire un chemin personnel `/root/Dev/ps2-web-recomp/...`).

### `tests/` — 47 fichiers (43 nouveaux, 4 modifiés)
- Nouveaux contrats unitaires : `celluserinfo_bounds`, `commit_if_merge`, `crash_registers`,
  `event_flag_output`, `event_tryreceive`, `fiber_stack`, `fs_access`, `guest_index_overflow`,
  `guest_range`, `l10n_codes`, `lv2_clock`, `np_basic`, `np_presence`, `osk_dialog_info`,
  `pngdec_src`, `prx_get_module_id`, `prx_load_list`, `rtc_datetime`, `savedata_encrypted`,
  `savedata_guards`, `savedata_guest`, `savedata_scratch`, `savedata_sfo`, `savedata_userdata`,
  `semaphore_post`, `spu_segments`, `spurs_ef`, `stack_budget`, `sync2_contract`, `trp_parser`,
  `vdec_dest`, `vdec_get_picture`, `vdec_open_params`, `vdec_slots` (tous `.cpp`).
- Portabilité du socle : `platform_contract.cpp`, `platform_image_table.cpp` (Windows-only).
- Détecteurs auto-testés : `check_guard_headers_used.py`, `check_hle_guard_budget.py`,
  `check_hle_read_guards_selftest.py`, `check_hle_write_guards_selftest.py`,
  `test_inline_hook_codegen.py`.
- Modifiés : `hook_flags.cpp`, `ppu_op_fuzz.cpp`, `spu_bench/bench.cpp`, `write_paths.cpp`.

### `tools/` (racine) — 6 fichiers
`check-error-codes.py` A, `check-hle-guards.py` A, `check-hle-read-guards.py` A,
`check-range-extents.py` A, `check-tests.sh` A, `check-tree.sh` A.

### `docs/dev/` — 29 fichiers
`celluserinfo-constants`, `codewatch-inline-guard`, `commit-if-merge-extraction`,
`commit-if-merge`, `event-flag-output`, `event-tryreceive-extraction`, `event-tryreceive`,
`gowa-spu-natives-option`, `guest-index-overflow`, `hook-flag-at-a-dead-address`,
`hooks-list-guard`, `inline-hooks`, `pngdec-param-range`, `prx-get-module-id`,
`prx-load-list-extraction`, `prx-load-list`, `savedata-setbuf-range`, `semaphore-post-overflow`,
`spu-gate-messages`, `spu-segment-table`, `spurs-eventflag-range`, `sys-fs-access`,
`test-runner-gaps`, `test-target-build`, `tests-call-the-real-code`, `time-and-spec-table`,
`vblank-hz-knob`, `vdec-dest-extraction`, `vdec-get-picture` (tous `.md`).

### Racine
`CMakeLists.txt` (le tronc commun des 638 lignes ; les blocs wgpu/UWP y sont conditionnels),
`.gitignore` (+`/out`, +`third_party/wgpu-native/*`).

### `recomp/ppu/codegen.py`
Portable dans sa mécanique (`inline_hooks`, `Emitter(..., inline_hooks=())`,
émission du test de flag avant une instruction, avertissement au lift quand un site n'est pas
une instruction d'une fonction liftée) — **mais il porte une table d'adresses GTA, voir bucket C.**

---

## 2. Bucket B — spécifique plateforme (compile Windows/UWP seulement, ne doit pas casser Linux)

**43 fichiers.** Chacun est gated ; les lignes de garde sont citées.

### `runtime/src/platform/` — 20 fichiers
- `uwp.cpp`, `uwp_app.cpp`, `uwp_entry.cpp` — **garde compile-time en tête de chaque fichier** :
  ```cpp
  #if defined(PS3BASE_UWP)
  ...
  #endif
  ```
  `uwp.cpp` : `#include <winrt/Windows.ApplicationModel.h>` etc. **à l'intérieur** du `#if`.
  Sur Linux la TU est vide. `PS3BASE_UWP` n'est défini que par la cible DLL :
  ```cmake
  option(PS3BASE_BUILD_UWP_DLL "Build the runtime as a DLL the UWP shell loads" OFF)
  if(PS3BASE_BUILD_UWP_DLL)
      add_library(ps3base_uwp SHARED ...)
      target_compile_definitions(ps3base_uwp PRIVATE PS3BASE_UWP=1)
  ```
  **Attention** : ces 3 `.cpp` entrent dans le GLOB du runtime (`runtime/src/platform/*.cpp`,
  ajouté ligne 149) et sont donc *compilés* sur Linux — vides, mais compilés. C'est correct ;
  ne pas ajouter d'`#include` Windows hors du `#if`.
- `uwp_shell/` (17) : `README.md`, `build_id.h`, `grove_gpu.h`, `our_app.h`, `logfile.cpp`,
  `main.cpp`, `our_app.cpp`, `panel_dx.cpp` (923 l.), `panel_gpu.cpp`, `shellerr.cpp`,
  `generated/App.g.h`, `generated/module.g.cpp`, `generated/winrt/Grove.h`,
  `generated/winrt/fast_forward.h` (5235 l.), `generated/winrt/impl/Grove.0.h`, `.1.h`, `.2.h`.
  **Aucune de ces 17 entrées n'est référencée par `CMakeLists.txt`** (`grep uwp_shell` :
  zéro). Elles sont construites hors CMake par `tools/xbox/build-shell.sh` (clang-cl,
  `--target=x86_64-pc-windows-msvc`, `xwin` SDK, `lld-link /APPCONTAINER`). Donc : **invisibles
  pour le build Linux**, et invisibles pour un `ninja` Windows aussi — c'est un chemin manuel.

### `runtime/src/gpu/` — 3 fichiers
- `wgpu_backend.cpp` (5348 l.) :
  ```cpp
  #if defined(PS3BASE_HAVE_WGPU)
  ...
  #if defined(PS3BASE_UWP)
  #include "runtime/uwp.h"
  #elif defined(_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
  #endif
  ```
  La création de surface est sous `#if defined(PS3BASE_UWP) || defined(_WIN32)` (l. 2642).
  Sur Linux le fichier est une TU vide (pas de `#error`), donc compiler avec le drop présent
  ne casse rien : il n'y a simplement pas de surface.
- `wgpu_backend_stub.cpp` (50 l.) : `#if !defined(PS3BASE_HAVE_WGPU)` — **c'est le remplaçant
  Linux, voir Q2.**
- `vk_nop.cpp` (659 l.) : **aucune garde**, compilé sur Linux.
  En-tête : `/* Generated by tools/xbox/gen-vk-nop.sh -- do not edit by hand. */`.
  Il assigne un no-op à tous les pointeurs volk ; appelé seulement sous
  `if (std::getenv("PS3BASE_NO_VK"))` (`presenter.cpp:612,662`). Inerte par défaut.
  ⚠ fichier **généré et commité** (règle « generated is never committed ») ; il est en plus
  dangereux sur PC : `PS3BASE_NO_VK=1` y annule les vrais pointeurs Vulkan.

### `runtime/include/` — 3 fichiers
- `runtime/uwp.h`, `runtime/uwp_host.h` : en-têtes purs (`<cstdint>`, `<string>`), **sans**
  include Windows. Inclus uniquement par `platform/*.cpp` (gated) et `wgpu_backend.cpp`
  (gated). Aucun autre fichier du runtime ne les inclut (vérifié par `git grep`).
- `gpu/wgpu_backend.h` (305 l.) : portable par construction — `void*` pour le
  `ISwapChainPanelNative*`, commentaire explicite « so this header needs no WinRT or Windows
  headers ». C'est ce qui permet au stub de compiler partout.

### `cmake/toolchain-mingw64.cmake` — 1 fichier
Jamais pris automatiquement : seulement via `-DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake`.

### `tools/xbox/` — 12 fichiers
`build-shell.sh`, `build.sh`, `deploy.sh`, `gen-vk-nop.sh`, `package.sh`, `run-wine.sh`,
`xbox.env.example`, `probes/README.md`, `probes/wgpu_present.c`, `probes/wgpu_probe.c`,
`wgpu-dred/dred.rs`, `wgpu-dred/patch-wgpu.sh`. Aucun n'est appelé par CMake/ctest.

### `docs/xbox/` — 4 fichiers
`README.md` (4731 l.), `journal.md`, `pieges.md`, `images/wgpu-present-d3d12.png`.

---

## 3. Bucket C — spécifique GTA (doit rester derrière le profil)

| Fichier | Statut |
|---|---|
| `runtime/src/game/profile_gta.cpp` | **A, ajouté, SANS garde** — voir Q4/blocker. Profil vide (nom `"gta"`, zéro hook, zéro adresse) mais enregistré dans **tous** les builds. |
| `recomp/ppu/codegen.py` | table `INLINE_HOOK_SITES = (0x39ea58, 0x41c480, 0x2d0258, 0x397540, 0x6287d8)` — **5 adresses invité GTA codées en dur dans le recompilateur partagé**, filtrées seulement par `img.text_lo <= _a < img.text_hi` et par appartenance à une fonction liftée. |
| `runtime/src/hooks.cpp` | nouvelles adresses GTA en dur (`0x3e0798`, `0x3e2648`, `0x2b6040`, `0x2b6518`, `0x2b6744`, `0x628348`, `0x6287d8`, `0xa4e89b`, `0x1a734`, `0x2a9168`…) — **toutes sous `if (std::getenv(...))`** (`GOWA_CADENCE_PROBE`, `PS3BASE_FLAG_PROBE`, `PS3BASE_USLEEP_PROBE`, `PS3BASE_FSYNC_PROBE`, `PS3BASE_FLAG_PROBE`). Benignes sur un autre titre : `ppu::hook_flag_for()` borne l'index et renvoie `nullptr` hors de l'image (`ppu_ops.cpp:195-208`), donc le flag ne peut pas s'armer. Mais c'est du GTA dans du commun, gardé par variables d'environnement et non par le profil. |
| `runtime/src/platform/uwp_entry.cpp` | `set_env(L"PS3BASE_PROFILE", L"", L"gta")` et chemins `bin\gta`, `out-gta`, `out-gta\gen\reloc` codés en dur. Xbox-only (bucket B) mais **c'est aussi la seule raison d'être de `profile_gta.cpp`**. |

Note : `bces01741` dans `runtime/src/vfs.cpp:103` et `runtime/src/lv2/fs.cpp:63` **n'est pas
introduit par cette branche** — il est déjà sur `main`. Ne pas l'imputer au merge.

---

## 4. Les cinq réponses

### Q1 — `cmake -G Ninja` sur Linux configure-t-il et build-il encore ?

**Oui, sous réserve d'un blocker (Q4).** Ce qui décide, dans l'ordre du fichier :

1. **Option de sortie anticipée** (aucun effet si OFF) :
   ```cmake
   option(PS3BASE_PLATFORM_ONLY "Build only the platform core (...)" OFF)
   if(PS3BASE_PLATFORM_ONLY) ... return() endif()
   ```
2. **Le GLOB ajoute deux répertoires** (ligne 149) :
   ```
   ... runtime/src/gpu/*.cpp runtime/src/platform/*.cpp runtime/src/crypto/*.cpp runtime/src/game/*.cpp
   ```
   `runtime/src/platform/*.cpp` = 3 TU vides (gated `PS3BASE_UWP`). Pas de glob récursif :
   `uwp_shell/**` n'est pas ramassé.
3. **WebGPU est décidé par la présence d'un fichier, pas par une option** :
   ```cmake
   set(WGPU_DIR "${CMAKE_SOURCE_DIR}/third_party/wgpu-native" CACHE PATH "wgpu-native prefix")
   add_library(ps3base_runtime OBJECT ${GOWA_RUNTIME_SOURCES})
   if(EXISTS "${WGPU_DIR}/include/webgpu/webgpu.h")
       target_include_directories(ps3base_runtime PRIVATE "${WGPU_DIR}/include")
       target_compile_definitions(ps3base_runtime PRIVATE PS3BASE_HAVE_WGPU=1)
   else()
       message(STATUS "WebGPU backend disabled: ${WGPU_DIR}/include/webgpu/webgpu.h missing (stub)")
   endif()
   ```
   `third_party/wgpu-native/` **n'existe pas** dans le dépôt, n'est pas un submodule
   (`.gitmodules` inchangé), et est gitignoré (`third_party/wgpu-native/*`) : le chemin Linux
   prend donc l'`else()` et le stub. Le lien wgpu (3 `elseif(EXISTS ...libwgpu_native.*)`) est
   sous le même `if(EXISTS ...)`, donc jamais atteint.
4. **UWP est une option, OFF par défaut** : `option(PS3BASE_BUILD_UWP_DLL ... OFF)` +
   `if(PS3BASE_BUILD_UWP_DLL)`. La cible `ps3base_uwp` n'existe pas sur Linux.
5. Nouveaux `option()` : `PS3BASE_GOWA_SPU_NATIVES` (ON, ne fait que retirer des sources du
   GLOB), `PS3BASE_USLEEP_CALLER` (OFF, ajoute un `-D`).
6. `spu_bench` est conditionné à un header généré :
   `if(EXISTS "${CMAKE_SOURCE_DIR}/runtime/src/spu/edge/edge_ovl_gen.h")` … `else() message(STATUS "spu_bench skipped: ...")`.

**Dépendances ajoutées sur le chemin Linux : aucune dépendance obligatoire.**
- Pas de nouveau `find_package(... REQUIRED)`. Un seul nouveau : 
  `find_package(Python3 COMPONENTS Interpreter QUIET)` (QUIET, teste `check_range_extents` si présent).
- Pas de nouveau submodule, pas de `FetchContent`.
- `find_package(SDL3 REQUIRED CONFIG)` et `pkg_check_modules(GOWA_AVCODEC ...)` sont
  **préexistants** (main l. 156-159), inchangés.
- Deux ajouts implicites de *toolchain* : `tests/commit_if_merge.cpp` est construit avec
  `-fsanitize=address,undefined -fno-omit-frame-pointer` et les mêmes options au lien
  (donc libasan/libubsan requis sur la machine, fournis par gcc/clang), et
  `target_link_libraries(mmapper_conformance PRIVATE ... runtime/src/lv2/memory.cpp)` (source
  du dépôt, pas une lib).
- Le `file(READ "${PS3BASE_GENERATED_DIR}/table.cpp" ...)` est **après** le
  `if(NOT EXISTS "${PS3BASE_GENERATED_DIR}/table.cpp") message(FATAL_ERROR ...)`
  (l. 197 vs l. 278) : un checkout sans lift garde le message explicite, pas une erreur CMake brute.

### Q2 — `wgpu_backend_stub.cpp` est-il le remplaçant Linux ? Comment est-il choisi ?

Oui. Les deux fichiers sont dans le même GLOB (`runtime/src/gpu/*.cpp`), donc **les deux sont
toujours dans la cible**, et c'est une paire de définitions mutuellement exclusives :

```cpp
// wgpu_backend.cpp
#if defined(PS3BASE_HAVE_WGPU)
...
#endif
```
```cpp
// wgpu_backend_stub.cpp
#if !defined(PS3BASE_HAVE_WGPU)
bool enabled() { return false; }
bool device_ready() { return false; }
void set_panel(void*) {}
bool init(uint32_t, uint32_t) { return false; }
...
#endif
```
`PS3BASE_HAVE_WGPU=1` n'est défini que par le CMake `if(EXISTS "${WGPU_DIR}/include/webgpu/webgpu.h")`,
sur `ps3base_runtime` **et** sur l'exécutable `ps3base` (`main.cpp` est compilé dans
l'exécutable, pas dans la lib d'objets — d'où le doublon de `-D` volontaire et commenté).
Sélection = **présence du drop, pas une option** : pas de fichier → stub → `enabled()==false` →
`main.cpp` n'appelle jamais `init()`. Le mécanisme est correct et le commentaire du stub nomme
exactement le défaut qu'il corrige (« a checkout that never asked for WebGPU fails to LINK »).

Réserve : le stub ne couvre que ce que `wgpu_backend.h` déclare ; ajouter une fonction au
header sans l'ajouter au stub casse le lien Linux. C'est déjà arrivé une fois (le commentaire
le dit : `device_ready()` manquait).

### Q3 — Tests exigeant un disque ou un GPU ?

**Aucune entrée ctest ajoutée par la branche n'exige un disque, un GPU, une console ou une
image de jeu.**
- `tests/spu_bench` : n'est **pas** enregistré dans ctest (exclu explicitement par
  `tools/check-tests.sh` : `EXCLUDE='^(ps3base|pipeline_cost|spu_bench|spu_live|wgpu_smoke|vdec_test|spu_conformance)$'`)
  et n'est même pas **construit** sans `runtime/src/spu/edge/edge_ovl_gen.h` (header généré
  depuis l'ELF d'un autre titre, absent d'un checkout propre). Le garde est un
  `if(EXISTS ...)` avec un `message(STATUS "... skipped")` — pas d'échec.
- `tests/deploy_contract.sh` : **pas enregistré** dans ctest (aucun `add_test`). Il lance
  `tests/mock_deviceportal.py` (serveur HTTPS local) et exige `openssl`, `curl`, `python3` —
  mais **aucune console**. C'est un test de forme de requêtes, pas de déploiement.
- `wgpu_smoke` : **préexistant sur `main`**, exige un GPU, enregistré si
  `${WGPU_DIR}/lib/libwgpu_native.so` existe. ⚠ **effet de bord de la branche** : `set(WGPU_DIR ...)`
  apparaît **deux fois** (l. 225 puis l. 918). La seconde (`set(WGPU_DIR "" CACHE PATH
  "wgpu-native prefix (optional; enables wgpu_smoke)")`, commentaire « Empty by default ») est
  **morte** : la première l'emporte, donc le défaut réel est `third_party/wgpu-native` et non
  `""`. Si un jour le drop est posé là, `wgpu_smoke` se construit et s'enregistre
  automatiquement — et échoue sans GPU. Ce n'est pas un blocker aujourd'hui (le répertoire
  n'existe pas), mais le commentaire du fichier est devenu faux.
- Tests prenant `${CMAKE_SOURCE_DIR}` en argument (`savedata_guards`, `sync2_contract`,
  `crash_registers`) : ils lisent des **sources du dépôt**, pas un disque.
- `spu_conformance` : laissé **non enregistré volontairement** (« needs conformance vectors
  generated from RPCS3 »), commentaire ajouté à cet effet.

Bilan ctest : **96 `add_test` (contre 47 sur main)**, aucun nouveau test dépendant d'un disque
ou d'un GPU.

### Q4 — Y a-t-il un title ID ou des adresses GTA codés en dur dans du code commun ?

**Oui, trois endroits, dont un est un blocker de démarrage.**

1. **BLOCKER — `runtime/src/game/profile_gta.cpp` n'a aucune garde** alors que le GLOB
   `runtime/src/game/*.cpp` est inconditionnel. Son jumeau `profile_gowa.cpp` est, lui,
   correctement gardé (`#ifdef PS3BASE_PROFILE_GOWA`). Conséquence, dans `main.cpp` (code
   préexistant, non modifié par la branche) :
   ```cpp
   if (!chosen && !want_profile && game::profiles_available() == 1)
       chosen = game::first_profile();
   ...
   const char* want = profile.name()[0] ? profile.name() : nullptr;
   int game = want ? loader::find_image(want) : 0;
   int lv2  = loader::find_image("liblv2");
   if (game < 0 || lv2 < 0 || !loader::load_image(game) || !loader::load_image(lv2)) return 1;
   ```
   Sur un build sans `PS3BASE_PROFILE_GOWA` — c'est-à-dire **tous** les builds de R&C2, SSX,
   LEGO Marvel et GTA SA PC — le registre contient exactement un profil (`gta`), donc
   `profiles_available()==1`, donc `chosen = gta`, donc `want = "gta"`, donc
   `loader::find_image("gta") == -1` dès que le manifeste du titre n'a pas une image nommée
   `gta`, donc **`return 1` avant même de charger `liblv2`**. Le titre ne démarre plus.
   Contournement sans patch : `PS3BASE_PROFILE=<nom non enregistré>` (retombe sur le profil
   vide) — inacceptable comme état par défaut.
   Correctif attendu : `#ifdef PS3BASE_PROFILE_GTA` autour du fichier, comme `profile_gowa.cpp`,
   ou retirer `runtime/src/game/*.cpp` du GLOB et lister les profils explicitement.
   Preuve que le registre ne contient que `gta` : `runtime/src/game/` = exactement
   `profile_gowa.cpp` (corps entier sous `#ifdef PS3BASE_PROFILE_GOWA`) et `profile_gta.cpp` ;
   `git grep PS3BASE_PROFILE_GOWA` ne trouve **aucune** définition de macro (seulement le
   commentaire CMakeLists.txt:153 « no build defines that macro »), et
   `git grep PS3BASE_PROFILE_GTA` ne trouve **rien du tout** — le macro n'existe pas encore.
2. `recomp/ppu/codegen.py` : `INLINE_HOOK_SITES` = 5 adresses GTA, actives à **chaque lift de
   chaque titre**. Filtre = `img.text_lo <= _a < img.text_hi` + appartenance aux instructions
   d'une fonction liftée. Un titre dont l'étendue de texte couvre ces adresses reçoit des
   branches de flag inutiles et 5 avertissements au lift ; aucun autre dégât.
3. `runtime/src/hooks.cpp` : sondes GTA (voir bucket C), toutes sous `getenv`, bornées par
   `hook_flag_for()`. Pas de crash, mais du savoir GTA dans le commun.

Le title ID `bces01741` de `vfs.cpp:103` / `lv2/fs.cpp:63` est **antérieur à la branche**
(présent sur `main`).

### Q5 — `docs/xbox/images/wgpu-present-d3d12.png`

Oui, un PNG est commité : **745 octets**, `1280x720`, palette 2 bits, **exactement 2 couleurs**
— noir 77,64 % et `#77DBAA` 22,36 % — référencé une seule fois, `docs/xbox/README.md:331`
(« Chaine de permutation wgpu en D3D12 sous Wine »). Une image est autorisée par les règles du
dépôt (ce ne sont ni clés, ni image déchiffrée, ni source liftée). Observation factuelle :
c'est une image **plate à deux tons**, pas une frame rendue ; elle atteste qu'un clear/present
a eu lieu, pas que le rendu fonctionne. Nommer le fichier « wgpu-present » et l'utiliser comme
preuve est exactement le motif que `AGENTS.md` appelle « never a fake success » ; à ne pas
reprendre comme preuve dans `docs/progress.md`.

---

## 5. Blockers et risques, par ordre de gravité

1. **BLOCKER (Q4.1)** : `profile_gta.cpp` non gardé + `profiles_available()==1` ⇒ tout titre
   sans image `gta` sort en `return 1`. Casse R&C2, SSX, LEGO Marvel et probablement GTA SA PC
   si son image liftée ne s'appelle pas `gta`.
2. **Moyen** : `set(WGPU_DIR ...)` dupliqué (l. 225 et l. 918). Le défaut documenté
   (« Empty by default ») est faux ; poser un drop dans `third_party/wgpu-native` active
   `wgpu_smoke` (GPU requis) sans le vouloir. Corriger en un seul `set(...)`.
3. **Moyen, hors Linux** : `commit_if_merge` reçoit `-fsanitize=address,undefined` **sans
   condition de compilateur**. Un build Windows MSVC (console) échouera ; mingw/Linux passent.
4. **Faible** : `tools/check-error-codes.py` et `tools/check-tree.sh` sont commités mais
   **invoqués par rien** (ni CMake, ni ctest, ni un autre script : seul
   `docs/dev/time-and-spec-table.md` les mentionne). Ironique dans une branche qui livre
   `docs/dev/test-runner-gaps.md`. Les deux autres détecteurs (`check-hle-guards.py`,
   `check-hle-read-guards.py`) sont bien vivants — appelés en sous-processus par
   `check_hle_guard_budget` et les deux selftests.
5. **Faible** : `runtime/src/gpu/vk_nop.cpp` est un fichier **généré et commité**
   (`tools/xbox/gen-vk-nop.sh`), compilé partout, et `PS3BASE_NO_VK=1` sur PC annule les
   pointeurs volk réels. Inerte par défaut, mais c'est une variable d'environnement qui
   désarme Vulkan sur la machine de dev.
6. **Faible** : `runtime/src/gpu/wgpu_backend.cpp` n'a pas de `#else #error` pour Linux. Si
   quelqu'un dépose un wgpu-native Linux dans `third_party/wgpu-native`, le fichier compile,
   ne crée aucune surface (tout le bloc surface est sous `#if defined(PS3BASE_UWP) || defined(_WIN32)`)
   et `PS3BASE_WGPU=1` donnerait un renderer muet. Pas de break de build.
7. **Bruit** : `uwp_entry.cpp` code en dur le profil `gta` et les chemins `out-gta` ;
   `runtime/src/hle/cellAudio.cpp:1`, `cellVoice.cpp:1`, `cellNetCtl.cpp:13`, `np.cpp:389`
   citent `BLES00680` (RDR) dans des commentaires — préexistant sur `main`.
8. **Positif à préserver** : `gowa_stubs.cpp` **supprime** deux stubs fautifs
   (`_ZNSolsEi`, `_ZNSolsEj`, symboles de libstdc++) et ses ajouts sont sous
   `#if defined(_WIN32)`. `wgpu_map.h` retire un chemin personnel. `spu_bench` est gardé par un
   `if(EXISTS)` au lieu de casser `ninja`. `mmapper_conformance` récupère
   `runtime/src/lv2/memory.cpp` — le test ne linkait pas, il ne tournait donc jamais.

---

## 6. UNVERIFIED

- **Rien n'a été compilé ni configuré.** « Configure et build encore » (Q1) est une lecture du
  CMake, pas un `cmake -G Ninja` exécuté : aucun build n'était autorisé. Le point 1 des
  blockers est une lecture du code (`main.cpp` + glob), pas un run.
- Je n'ai pas vérifié `cpack`/installation, ni un configure out-of-tree réel
  (le correctif `sysutil` sur `CMAKE_SOURCE_DIR` suggère qu'il était cassé).
- Je n'ai pas vérifié que `tests/mock_deviceportal.py` s'exécute (jamais lancé : pas de run).
- Je n'ai pas mesuré le coût de `PS3BASE_GOWA_SPU_NATIVES=OFF` (5,8 k lignes annoncées).
- Je n'ai pas vérifié l'état de `third_party/wgpu-native` sur les autres worktrees
  (`/root/Dev/t-T1`, etc.) : hors périmètre.
- Je n'ai pas lu les 5348 lignes de `wgpu_backend.cpp` en entier : gardes d'en-tête, bloc
  surface, et les `#ifdef _WIN32` (l. 2727, 2757) seulement.
- Les 4731 lignes de `docs/xbox/README.md` n'ont pas été relues ; seule la ligne 331 (référence
  au PNG) et la structure ont été vérifiées.
- Le contenu exact de `tests/inline_hook` (`tests/test_inline_hook_codegen.py`) n'a pas été
  déroulé : il est enregistré en ctest, je n'ai pas vérifié qu'il passe sur un lift non-GTA.
- La compatibilité du code généré par le **nouveau** `codegen.py` avec un `out/ppu/table.cpp`
  **ancien** (produit avant la branche) : `ppu::hook_inline` est ajouté dans `ppu/ops.h` de la
  branche, donc un vieux lift reste compatible, mais je ne l'ai pas prouvé par un link.
