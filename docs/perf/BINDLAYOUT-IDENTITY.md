# Fiche d'identité — `perf/bindlayout-clean` (bindlayout propre)

Scellée le **2026-12-12** (rebuild de contrôle même jour). Branche poussée
sur `origin` le 12/12 : absente avant, créée par push (nouvelle branche).

## Branche et arbre

| objet | valeur |
|---|---|
| branche | `perf/bindlayout-clean` (`origin`), pointeur `6613a56c47fe5d8b77e1316c561cbaa12fb5307f` |
| commit | `6613a56c` — « perf(bindlayout): delta bindlayout propre sur base76 0db9c388 (sans object.h, sans guard pre-fix) » (2026-12-12 15:30 +0100) |
| parent | `0db9c388` (`perf/base76`, « build: link wgpu-native into spu_live too ») |
| arbre du commit | `71cd37303fbf19faa93995b57997e4a120c5bb21` |
| arbre `runtime/` | `db66518cb1a2b6bd17a109955bf90cd0b18d327a` (390 fichiers) |
| diff `0db9c388..6613a56c` | **3 fichiers GPU**, 279+/19− : `runtime/include/gpu/draw_capture.h`, `runtime/src/gpu/draw_capture.cpp`, `runtime/src/gpu/wgpu_backend.cpp` ; **aucun** `runtime/src/lv2/` |
| guard base76 | `grep guard_sampled\|wait_for\|condition_variable` sur le diff `wgpu_backend.cpp` : **vide** ; `guard_sampled` présent 5× des deux côtés (`0db9c388` et `6613a56c`) — aucune régression du guard |

`git ls-tree 6613a56c runtime/` (racine, extrait) :

```
040000 tree a29112a7da07e46fdad460fb087df6fac8278fe0 runtime/include
040000 tree 592e5236be3f6584e8ebea960815963aa6962af9 runtime/ngx_bridge
040000 tree cce9c4c2ca6a2bd7c073a2384fb0aa3dd7052f56 runtime/src
100644 blob b774f65b2f69ca2074e611dbb6910c0789e9b2d5 runtime/src/gpu/wgpu_backend.cpp
100644 blob ce975304d09776c8bbeed7f619367a987ec62551 runtime/src/gpu/draw_capture.cpp
100644 blob cd366f6783ef68257c90e023cec7056bd9791c47 runtime/include/gpu/draw_capture.h
100644 blob 504f7459809a7926bf04650172fb34de2e395c10 runtime/src/gpu/frame_arena.h
```

## Fichiers sources clés (md5 du blob de la branche)

| fichier | md5 |
|---|---|
| `runtime/src/gpu/wgpu_backend.cpp` | `3247166f7526bf20f6444899750843a1` |
| `runtime/src/gpu/draw_capture.cpp` | `2369206c56e4ff8815fee64e9438a51e` |
| `runtime/include/gpu/draw_capture.h` | `12676f700d2bf102223dd5996d1c79c8` |
| `runtime/src/platform/uwp_entry.cpp` | `93107cdba377ecd6b763b7c62d872120` |
| `runtime/src/gpu/frame_arena.h` (branche, **sans** le fix MinGW) | `1a2d65fb96581efa3f3f9069489ea4a4` |
| `CMakeLists.txt` | `05132a516e7feab65ed27c20147d72d1` |
| `cmake/toolchain-mingw64.cmake` | `6b1534d2f8c1cb7a62cfba4dac04c49d` |

`uwp_entry.cpp` : identique à `c36ba73b` — ce dernier n'est pas un objet git
(local), c'est le contenu `76ae9448` (« base qui marche … (= c36ba73b) ») ;
md5 `93107cdb…` des deux côtés, `git diff 76ae9448 6613a56c -- runtime/src/platform/uwp_entry.cpp` vide.

## Sondes : OFF par défaut

Toutes les sondes sont des gates `getenv(...) != nullptr`, lues une fois
(`static const bool`) : éteintes sans la variable. Dans la DLL scellée
(chaînes présentes = code mort sans env, comme dans `c36ba73b`) :
`PS3BASE_CALL_PERF` ×2, `PS3BASE_CALL_COUNTERS` ×1,
`PS3BASE_WGPU_DRAW_PROBES` ×1, `PS3BASE_LEDGER_PROBE` ×1,
`PS3BASE_UNIFORM_PROBE` ×1, `PS3BASE_PROBE_GPU` ×2, `GOWA_PASS_TRACE` ×2.
`uwp_entry.cpp` n'arme que `PS3BASE_PROBE_GPU` si le fichier sentinelle
`LocalState\probe_gpu` existe ; il force au contraire `GOWA_PLACE=off`.
Seul `layout_variants_on()` (la fonction testée) est ON par défaut,
désactivable par `PS3BASE_WGPU_LEGACY_LAYOUT=1`.

## DLL de session

| objet | valeur |
|---|---|
| build-id | `bindlayout-clean-1435` |
| artefact hôte | `/root/Dev/ps3/artifacts/xbox/ps3base_uwp-bindlayout-clean-1435.dll` |
| md5 / taille | `587b4646ac44bceacf97ffc9d9621b49` / **63 689 728 o** |
| contaminé (référence à ne pas confondre) | `bindlayout-1411`, md5 `2596c37f4922f9f812229b18a6108369`, 63 688 192 o |
| référence `c36ba73b` | md5 `c36ba73beeb2ce327c031a3249c4a6ff`, 69 076 418 o |
| pré-vol | `bindlayout-clean-1435-preflight.txt` : delta PE 0, `ps3base_uwp_main` exporté, `wgpu_native.dll` 53 fonctions — **OK** |

## Reproductibilité (rebuild de contrôle, bac `unif-uwp-xl`)

Rebuild 2026-12-12 15:11–15:18 UTC sur `unif-uwp-xl` (`sbx_r3ntlfj2e7`,
xlarge 16 vCPU, aucun build concurrent : `ps` vide, checkpoint
`avant-repro-bindlayout-clean` créé avant), mêmes options que
`bindlayout-clean-1435`, build-id **identique** `bindlayout-clean-1435` :

- DLL brute : 598 405 827 o ; `--strip-debug` : 67 972 531 o ;
  `--strip-all` : **63 689 728 o** (taille = artefact hôte, au byte près) ;
- md5 `--strip-all` du rebuild : `a9eec072b219e87154c8c09db43f1bc3` ≠
  `587b4646…` de l'artefact. **7 octets** diffèrent sur 63 689 728 :
  timestamp PE d'en-tête (`0x6b1d5e1f` 14:45:51Z → `0x6b1d65da` 15:18:50Z),
  `CheckSum` PE, timestamp COFF du répertoire debug de `.rdata`
  (`0x6b1d5d9d` → `0x6b1d65d5`, 14:43:41Z → 15:18:45Z), et 1 bit du champ
  `Characteristics` de la section `.idata` (`0xC0000040` → `0x40000040`,
  posé par `--strip-all`). Aucun octet de code `.text`/`.rdata` ne diffère.
  Le pré-vol du rebuild passe (VERDICT OK).
- **Verdict** : binaire **fonctionnellement identique** (même code, mêmes
  imports/exports, même taille) ; md5 **non reproductible** en l'état à
  cause des timestamps de lien — pas d'un écart de source. Rendre le md5
  reproductible exigerait `SOURCE_DATE_EPOCH` / `-Wl,--timestamps-in-pe-header=0`
  (non appliqué ici : le but était de vérifier, pas de modifier le livrable).

⚠ Piège relevé : la copie bac de `bindlayout-clean-1435` fait 67 972 531 o
(`--strip-debug`, symtab appendu) ; seul l'artefact hôte
`587b4646…` est en `--strip-all`. Ne pas comparer les md5 entre ces deux formes.

⚠ Autre écart assumé, **hors branche** : `runtime/src/gpu/frame_arena.h` de
`6613a56c` appelle `std::aligned_alloc`, absent de la libstdc++ MinGW — la DLL
ne compile pas telle quelle. Le build applique donc, **sur le bac uniquement**,
le correctif local `_aligned_malloc` déjà connu (`136ec542` sur `perf-draws`,
non repris ici) : `frame_arena.h` du bac = md5 `97c32825210d0112acd4d041716f62b6`.
C'est le seul fichier hors commit dans le build ; le chemin chaud bindlayout
n'est pas touché.

## Commande exacte de reproduction (bac `unif-uwp-xl`)

```sh
# source = branche poussée (bundle), + correctif frame_arena local au bac
# (script d'origine : /workspace/blclean/build-uwp.sh ; rebuild de contrôle :
#  /workspace/blclean/build-repro.sh, BUILD_DIR=build-repro)
git clone <bundle> /workspace/blclean/src-clean   # branche perf/bindlayout-clean @6613a56c
# appliquer le fix frame_arena (python inline du script build-uwp.sh)
ln -sfn /workspace/perf-uwp/src/out-gta /workspace/blclean/src-clean/out-gta
cmake -S /workspace/blclean/src-clean -B /workspace/blclean/build-repro -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=/workspace/blclean/src-clean/cmake/toolchain-mingw64.cmake \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DPS3BASE_BUILD_UWP_DLL=ON \
  -DPS3BASE_UWP_PROFILE=gta -DPS3BASE_UWP_TITLE_ID=BLES02219 \
  -DPS3BASE_GENERATED_DIR=/workspace/blclean/src-clean/out-gta/ppu \
  -DGOWA_SPU_GENERATED_DIR=/workspace/blclean/src-clean/out-gta/spu \
  -DPS3BASE_SPU_NATIVE_GEN_DIR=/workspace/blclean/src-clean/out-gta/gen/spu \
  -DWGPU_DIR=/workspace/unifie/third_party/wgpu-native \
  -DPS3BASE_BUILD_ID=bindlayout-clean-1435 -DPS3BASE_EXPORT_GATE=OFF
ninja -C /workspace/blclean/build-repro -j16 ps3base_uwp
x86_64-w64-mingw32-strip --strip-all -o ps3base_uwp-bindlayout-clean-1435.dll \
  /workspace/blclean/build-repro/ps3base_uwp.dll
# attendu : 63 689 728 o ; md5 = 587b4646… seulement si les timestamps PE
# sont ceux du build d'origine, sinon a9eec072… (rebuild de contrôle) —
# écart = 7 octets d'en-tête, voir ci-dessus.
```
