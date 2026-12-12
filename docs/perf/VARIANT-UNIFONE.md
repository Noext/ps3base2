# Variante — un bloc uniforme contigu par draw (`perf/unifone`)

Base `76ae9448` (= `c36ba73b`) + `8eee2f81`, 1 fichier, zéro `lv2/`,
zéro `object.h` (`diff --stat` : `runtime/src/gpu/wgpu_backend.cpp`
+117/−0).

## Paquet (NAS)

`_candidates/gta/unifone-2206.dll(.json)`, gta/BLES02219, GCC 14-posix
(`Thread model: posix` vérifié dans le bac), strippée. 63 579 136 o
(`.text` 0x39df000 ; witness 0x39dedc0, statememo 0x39df200). md5
`7fef010b685f931426d3c6fe3d5e51d0` (relu NAS en flux, identique).
Build-id `unifone-2206` lu dans la DLL. Préflight durci OK (profil gta :
`libwinpthread-1.dll` présente, KERNEL32=77, aucun import interdit,
delta PE 0, 6 exports, wgpu 51, 12/12 DLL). Bac neuf `unifone-2206`,
dossier `build-fresh` neuf. Bac-only (hors commit) : `poll_wait.h`
(md5 `d213cbd5…`), `out/gen/spu/generated.txt` **vide** (voir § Build),
`spu_registry.cpp` vide conforme `out-gta`. Dépôt NAS par `smbclient`
dans le bac, md5 relu après `get` = identique.

## Changement

`bind_for` réserve aujourd'hui les 4 blocs uniform (vp/consts,
bindings 0..3) par 4 `ring_reserve` séquentiels (alignement 256 par
bloc, span `kWindow`=8160 en cache BG), puis les copie un à un dans le
tampon stageu (resize + memcpy par bloc) : uniform mesuré 2,30 µs/draw.
Ici **un seul bloc uniforme contigu par draw** : un seul
`ring_reserve` total (somme des spans alignés 256 à l'identique), les
4 zones copiées dans `g_stageu` avec **un seul resize**, et le tampon
toujours versé en **un seul `stageu_flush` offset** avant submit
(chemin inchangé). Mêmes tailles/alignements vers wgpu :
`e.offset`/`e.size`/`dyn` inchangés (cache BG : offset 0 + size
`kWindow`, `dyn` = offsets cumulatifs ; sans cache : offset = `boff`
relatif au bloc, size = size). Wrap en plein draw : la réservation
totale bascule le ring avant toute copie ; le tampon de l'ancien ring
est versé puis la base rebasée sur le nouveau (0 écriture directe).
Kill-switch `PS3BASE_UNIF_ONE=0` = historique exact (4 reserves +
copies par bloc). Compteurs `unifone: reserves=… directes=…` publiés
en fenêtre dans le bloc périodique de `bind_for`.

## Attendu

uniform ↓ (4 reserves + 4 resize/copies → 1 reserve + 1 resize par
draw ; borne haute ≈ 2,30 µs/draw), record ↓ ; readback/pixels
identiques (mêmes octets aux mêmes offsets alignés, aucun draw
supprimé). Ligne `unifone:` avec reserves ≈ draws et directes = 0 ;
`appels/trame: wbuf` inchangé ou en baisse au wrap. Contrôle
`PS3BASE_UNIF_ONE=0` sans rebuild = rendu identique à la référence.

Risque : offsets/alignement — si un wrap survient en plein draw, les
offsets pointent sur le nouveau ring (base recalculée) ; un décalage
d'un cran 256 casserait VP/consts silencieusement (readback différent).
Mitigation : les tailles/alignements repris sont ceux de la boucle
séquentielle (mêmes `size`, même `kWindow`, même 256), et le wrap
verse l'ancien tampon avant de rebaser.

## Build (recette corrigée, bac neuf)

Bac neuf `unifone-2206` (Debian 13), `apt install
g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix
binutils-mingw-w64-x86-64 cmake ninja-build smbclient` ; `Thread
model: posix` vérifié. Code : `git clone` direct GitHub
`perf/unifone@8eee2f81` (jamais de bundle sur noext). `out-gta/`
déposé/récupéré en flux SMB NAS. wgpu-native v29.0.1.1 (drop local
`wgpu-native-v29.0.1.1`), `WGPU_DIR=third_party/wgpu-native`.
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/spu_native` (le défaut
`<source>/out/gen/spu` n'existe pas dans un clone frais ; un
`out/gen/spu/generated.txt` vide local a aussi été déposé).

```
cmake -S . -B build-fresh -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
  -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc-posix \
  -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++-posix \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPS3BASE_BUILD_UWP_DLL=ON \
  -DPS3BASE_UWP_PROFILE=gta -DPS3BASE_UWP_TITLE_ID=BLES02219 \
  -DWGPU_DIR=third_party/wgpu-native -DPS3BASE_BUILD_ID=unifone-2206 \
  -DPS3BASE_EXPORT_GATE=OFF \
  -DPS3BASE_GENERATED_DIR=<out-gta>/ppu \
  -DGOWA_SPU_GENERATED_DIR=<out-gta>/spu \
  -DPS3BASE_SPU_NATIVE_GEN_DIR=<out-gta>/spu_native
ninja -j4 ps3base_uwp
x86_64-w64-mingw32-strip --strip-all
```

Aucun run.
