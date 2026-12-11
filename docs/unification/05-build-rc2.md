# Build et tests de la porte 1+2

Arbre : `unifie` à `b439a66e` (main + `gta-xbox-runtime` + `gta-sa-runtime` +
cinq correctifs de build), lift R&C 2 (`ps3-port-rc2/lift`, 198 fichiers PPU),
GCC 14.2, Debian 13, sandbox `unif-xl`.

## Ce que la première compilation a trouvé

La branche Xbox n'avait jamais été compilée autrement qu'avec mingw. Sur Linux
elle ne compile pas, trois fois :

| # | erreur | fichier | cause |
|---|---|---|---|
| 1 | `expected constructor, destructor, or type conversion before '(' token` | `runtime/src/build_id.cpp:19` | `extern "C" __declspec(dllexport)` — `__declspec` n'existe pas chez gcc |
| 2 | `'THREAD_PRIORITY_HIGHEST' was not declared in this scope` | `runtime/src/lv2/rsx.cpp:495` | constante du SDK Windows passée à `host::set_priority` |
| 3 | 27 × `collect2: error: ld returned 1` puis 48 × `undefined reference to symbols::of` | `CMakeLists.txt` | `codewatch.cpp` appelle `symbols::of`, `symbols.cpp` n'était que dans `ps3base_platform` |
| 4 | `undefined reference to gpu::wgpu::clear(uint32_t, const float*, float, uint32_t, ...)` | `runtime/src/gpu/wgpu_backend_stub.cpp` | le backend réel a 10 paramètres, le stub compilé sans wgpu en a gardé 4 : deux surcharges différentes |

Les quatre sont corrigés sur `unifie` (`c6fd235e`, `b439a66e` + deux commits
CMake, `wgpu_backend_stub`). Aucun ne change le comportement console : les deux
premiers sont des équivalents de plateforme, les deux derniers réparent un lien
qui n'avait jamais été exercé sans mingw.

## Résultat

```
$ ninja -C build-rc2 -j16
[1/4] Building CXX object CMakeFiles/ps3base_runtime.dir/runtime/src/gpu/wgpu_backend_stub.cpp.o
[2/4] Linking CXX executable ps3base
[3/4] Linking CXX executable spu_live
(zéro erreur)

$ ls -la build-rc2/ps3base
1636906080  Dec 11 17:01  ps3base

$ ctest --output-on-failure -j4 -E '^(crash_stack|commit_if_merge|check_tests)$'
92/94 Test #94: check_range_extents ...............   Passed    0.23 sec
100% tests passed, 0 tests failed out of 94
Total Test time (real) =   7.49 sec
```

Trois tests sont exclus, et le motif est documenté dans
`analyses2/ctest.md` : `crash_stack` exige `clang++` (absent de `unif-xl`),
`commit_if_merge` est bâti avec `-fsanitize=address,undefined` (échoue en
conteneur), `check_tests` inspecte la disposition imbriquée de ctest. Aucun des
trois ne touche au code fusionné ; 94 sur 97 exécutent et passent.

## Ce que la porte ne prouve pas

- Elle prouve que l'arbre fusionné **compile** et que ses tests unitaires
  passent. Elle ne prouve pas qu'un jeu démarre : c'est la porte suivante, avec
  le binaire R&C 2 et ses données.
- Le lift utilisé est celui du port R&C 2, régénéré le 9 décembre : les
  symboles qu'il appelle sont tous présents (vérifié dans
  `analyses2/lift-compat.md`, 77/77 noms résolus).

## Porte 2 — après les trois fusions (hle, lego-xbox, correctifs)

Arbre `unifie` à `df7071a8` (hle-conformite 3e passe, lego-xbox, les deux
hunks `9629ead7`/`3c2c1753` rétablis, et le `return;` nu de `cellGameBootCheck`
remplacé par `return ret(ctx, ERR_PARAM)`).

```
ninja -j16   -> EXIT=0, ps3base et spu_live liés
ctest -j4 -E '^(crash_stack|commit_if_merge|check_tests)$'
             -> 100% tests passed, 0 tests failed out of 129
```

129 tests contre 122 avant les deux fusions : les sept nouveaux viennent de
hle-conformite (`savedata_sd4`, `rsx_method_audit`, `error_codes_ref`,
`np3_handlers`, `osk2_handlers`, `fs4_handlers`, `syscb`). `reservation_race`
n'a pas flanché sur cette passe ; `check_hle_guard_budget` est à 38/21, la
limite épinglée.
