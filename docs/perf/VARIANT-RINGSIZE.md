# Variante — ring d'upload 64 → 128 Mo (`perf/ringsize`)

Base `76ae9448` (= `c36ba73b`) + `1f9a8ee4`, 1 fichier, zéro `lv2/`
(`diff --stat` : `runtime/src/platform/uwp_entry.cpp` 14+/4−).

## Paquet (NAS)

`_candidates/gta/ringsize-2144.dll(.json)`, gta/BLES02219, GCC
14-posix (`Thread model: posix` vérifié dans le bac), strippée.
63 578 624 o (`.text` raw 0x39dee40 ; témoin `witness-1950`
0x39dedc0, +0x80 = helper). md5 `106ab5961eb8281e891544b055cb00d5`
 relu après `get` flux = identique. Build-id `ringsize-2144` lu dans
la DLL. Préflight `--profile gta` : **VERDICT OK** (RC=0, delta PE 0,
`ps3base_uwp_main` exporté, 6/6 exports, `libwinpthread-1.dll`
présente, KERNEL32=77, wgpu 51, 12 DLL). Imports vs témoin
`witness-1950` : **identiques fonction par fonction** (diff vide) ;
exports identiques. UTF-16LE `PS3BASE_WGPU_RING_MB` + `"128"`
présent dans le binaire (0 occurrence `"128"` UTF-16LE dans le
témoin). Bac neuf `gta-ringsize-2144`, dossier `build` neuf, cible
`ps3base_uwp` seule, `-j8`, `EXPORT_GATE=OFF`,
`toolchain-posix.cmake` md5 `8374f61c…`, `poll_wait.h` build-local
md5 `d213cbd5…` (requis par `rsx_renderer.cpp:2`, absent de
`76ae9448`), `out-gta`/`wgpu` repris du bac témoin `witness-posix`.

## Changement

Un seul levier : forcer `PS3BASE_WGPU_RING_MB=128` au lieu du `64`
historique. Helper `force_ring_mb_128()` (namespace anonyme,
`uwp_entry.cpp`) appelé aux deux sites qui forçaient `64` :
`ps3base_uwp_gpu_preinit` (CHUNK_DRAWS=800) et `ps3base_uwp_main`
(CHUNK_DRAWS=400). Pose `SetEnvironmentVariableW(L"…", L"128")` +
`_putenv_s("…", "128")` **seulement si la variable est absente** de
l'environnement (kill-switch prioritaire : une valeur héritée, ex.
`64`, est conservée et restaure le comportement de base sans
rebuild). Le backend `wgpu_backend.cpp` n'est pas touché : il lit
`PS3BASE_WGPU_RING_MB` au démarrage pour dimensionner
`ring_upload`/`ring_reserve`.

## Attendu

Moins de wraps du ring d'upload → moins d'attentes de fence sur le
pool de rings (le FIFO peut attendre la libération d'un slot) et
moins de recréations ; phase `record` et gap entre jobs ↓ ;
éventuellement 2 vb davantage (2,0 vb/image si le gain se traduit en
flips). Aucun artefact visuel attendu : seuls les offsets
d'allocation dans le ring changent, pas le rendu. Contrôle
kill-switch : `PS3BASE_WGPU_RING_MB=64` hérité = comportement
`c36ba73b` exact.

## Risque

Mémoire : 128 Mo de ring en VRAM partagée avec les textures
(budget textures inchangé à 512 Mo dans `uwp_entry`) — surveiller
les compteurs de budget textures / allocations wgpu en session.
Risque faible sinon : aucun changement de rendu, seul le
dimensionnement du pool change. Kill-switch sans rebuild.
