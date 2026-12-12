# Variante sonde — slowdraw (`perf/slowdraw`)

Base `76ae9448` (= `c36ba73b`) + `a84bb3dc`, 1 fichier
(`runtime/src/gpu/wgpu_backend.cpp`, +71 lignes), zéro `lv2/`.
**Sonde seule : aucun levier, aucun changement de comportement ni de
rendu. Aucun run.**

Motivation (`SPIKE-SIGNATURES.md`, `af6dc18c`) : famille F3 majoritaire,
gap 50–71 ms avec `draw` 25–46 ms au-delà d'une falaise à 26,5 ms, sans
savoir **quels draws** coûtent. Cette sonde nomme les draws lents.

## Paquet (NAS) — `slowdraw-2324`

`_candidates/gta/slowdraw-2324.dll(.json)`, gta/BLES02219, GCC
14-posix, wgpu v29.0.1.1, strippée complète
(`x86_64-w64-mingw32-strip --strip-all`).
63 587 328 o, md5 `2b39a88225676635590ae7bb307f9cba`.
Build-id `slowdraw-2324` lu dans la DLL (préflight).
Build bac **neuf** `gta-slowdraw-2319` (`sandbox_create`, source
clonée GitHub `perf/slowdraw`, `-j8`, `EXPORT_GATE=OFF`,
`toolchain-posix.cmake` md5 `8374f61c…`, `poll_wait.h` build-local
md5 `d213cbd5…`, `out-gta`+wgpu repris du bac témoin `witness-posix`,
md5 vérifiés), `PS3BASE_BUILD_ID=slowdraw-2324`.

Préflight `--profile gta` (`/root/Dev/ps3/dll-preflight.py`) :
**VERDICT OK** (delta PE=0, `ps3base_uwp_main` exporté, 6/6 exports,
12 DLL importées == référence, `libwinpthread-1.dll` présente,
**KERNEL32=77**, wgpu 51, modèle posix, build-id présent).

## Changement

`SlowDrawGuard` (RAII) en tête de `wgpu::draw(const DrawInputs&)` :
deux lectures `steady_clock::now()` (entrée + destruction, donc
couvre aussi les sorties précoces `return`). À chaque draw :

- durée CPU µs du `draw()` complet ;
- `units` = popcount de `texture_mask` (unités texture) ;
- `verts` = `vertex_count`, `idx` = `index_count` ;
- `pipe` = `(uint32_t)(vp_hash ^ fp_hash)` (identifie la paire de
  programmes ; pas l'objet pipeline wgpu) ;
- `draw` = compteur global `g_draw_count` au moment du draw ;
- `chunk` = numéro de trame `g_frame_no` (fenêtre d'émission).

État par fenêtre (statiques du garde, thread FIFO unique comme le
reste des compteurs de `draw()`) :

- **top 10** des draws les plus lents de la fenêtre ;
- échantillons µs pour percentiles (cap `60*4096`, copie + tri au
  flush) et max.

Flush au plus tôt des deux seuils : fenêtre de **60 frames**
(`g_frame_no`) ou **1 seconde** écoulée. À chaque flush :

```
slowdraw: p50/p95/p99/max us 123/456/789/12345 (n=60000 frames=60)
slowdraw: t=… us=… units=… verts=… pipe=0x… draw=… chunk=… idx=…
```

(10 lignes `slowdraw: t=…`, tri décroissant par `us`.)

Kill-switch : `PS3BASE_SLOWDRAW=0` désactive les lectures d'horloge
(reste une branche par draw ; lecture d'env paresseuse au premier
draw, comme `ledger_probe_on`, donc poseable après chargement DLL).

## Champs à extraire (session)

Depuis `session/ps3base.log`, lignes `slowdraw:` :

| champ | source | lecture |
|---|---|---|
| `t` | horloge murale ms au flush (`steady_clock` epoch ms) | ordonne les fenêtres dans le temps |
| `us` | durée CPU du `draw()` (2 lectures d'horloge) | coût du draw ; comparer à la falaise 26,5 ms agrégée F3 |
| `units` | popcount(`texture_mask`) | unités texture du draw lent |
| `verts` | `vertex_count` | taille du draw |
| `idx` | `index_count` | géométrie réellement émise |
| `pipe` | `(vp_hash ^ fp_hash)` 32 bits, hex | paire de programmes du draw lent (recoupement `state`/autres sondes par hash) |
| `draw` | `g_draw_count` global | rang absolu du draw (recoupement `frames.bin`/logs) |
| `chunk` | `g_frame_no` | trame d'émission du draw |
| `p50/p95/p99/max us` | ligne résumé par fenêtre | distribution par draw sur 60 frames / 1 s |

Extraction type (côté session) :
`grep 'slowdraw:' session/ps3base.log` puis regrouper les lignes
`t=` par fenêtre (même `t`), joindre au résumé `p50/p95/p99/max`
précédent. Les draws lents F3 doivent ressortir en tête du top 10
des fenêtres où `draw` agrégé dépasse 26,5 ms.

## Coût de la sonde

- **2 lectures `steady_clock::now()` par draw** (~1 000 draws/trame,
  ~25 trames/s ⇒ ~50 000 paires/s) + popcount 16 bits + insertion
  top-10 bornée et compteur max. Ordre de grandeur attendu :
  < 2 % du coût moyen d'un draw (~15 µs/draw mesuré, `DRAW-COST.md`) ;
  à mesurer en A/B si la session le permet.
- Au flush (≤ 1/s) : copie + tri des échantillons de la fenêtre
  (3 passes de tri pour p50/p95/p99) et 11 lignes `LOG_INFO`.
  Négligeable à cette cadence.
- Aucun effet de bord GPU : le garde ne lit que `DrawInputs` et des
  compteurs, et ne modifie ni l'ordre ni le contenu des appels wgpu.
  Les RAII couvrent les `return` précoces : les draws refusés en
  amont (`!ready`) sont chronométrés quasi nuls (boot uniquement).

## Attendu / risque

Attendu en session : identifier si le surcoût F3 (draw 25–46 ms) vient
de quelques draws extrêmes (top 10 ≫ p99) ou d'un régime uniforme
(p50 élevé), et corréler `units`/`verts`/`pipe` des draws lents pour
cibler la variante suivante (bind/texture, géométrie, ou paire de
programmes précise).

Risque : uniquement le coût d'horloge ci-dessus, qui gonfle `us` et
`draw` agrégé de la même façon pour tous les draws ; aucun risque de
rendu. Contrôle : `PS3BASE_SLOWDRAW=0` = comportement de la base.
