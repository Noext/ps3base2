# VARIANT-RINGMAP — ring mappé (mappedAtCreation) + histogramme portable (build only, aucun run)

Branche `perf/ringmap` depuis `76ae9448` (= `c36ba73b`), commit
`cc4c0ed2` (« ring mappé mappedAtCreation écritures directes aux offsets +
hist portable », histogramme portable déjà appliqué — sentinelle
`sessionframes` seule, inerte quand désarmé ; `docs/perf/hist-portable.patch`
versionné). Le leveur : ring créé `mappedAtCreation` **sans CopyDst**
(usage `Vertex|Index|Uniform` seul, `ring_upload`/`ring_reserve`,
`wgpu_backend.cpp:684,741`) ; écritures directes aux offsets dans la
range mappée (`ring_stage_write` pour vertex/index via `ring_upload:718`,
`ringmap_try_write` dans `bind_for:3578` pour les uniforms) au lieu de
copie CPU `g_stageu` puis `wgpuQueueWriteBuffer` au flush. Gain estimé
1,5–2,5 ms/image, image identique.

Motif : aucun bac de build n'existait pour ce levier (`BUILDS-STATUS.md` :
« bloquée ») alors que le code est poussé (`cc4c0ed2` = origin). Ce build
débloque la session BA `--probe frames-hist` du levier ringmap contre le
bras A officiel `frames-hist-2332`.

## Artefact déposé

`_candidates/gta/ringmap-0455.dll` (63 594 496 o, md5
`e99314bc1d2c78eddbc717971d1d309b`, relu en flux NAS = bac) +
`ringmap-0455.json` (5 561 o, md5 `9354de6f50627e1b69fb1bc31dc5fa2b`, relu
en flux NAS identique). Build-id `ringmap-0455`,
`PS3BASE_BUILD_ID=ringmap-0455`.

Bac neuf `gta-ringmap-0455` (`sbx_i5syiiqwqk`, xlarge, source clonée
GitHub `origin` public `perf/ringmap` @ `cc4c0ed2`, code amené par
`git push` direct — aucun bundle/archive > 50 Mo sur noext), recette
corrigée POSIX (toolchain explicite md5 `8374f61c…`, `poll_wait.h`
build-local md5 `d213cbd5…`, `out-gta` + wgpu repris du bac témoin
`gta-ringbatch-hist-0415`, md5 wgpu `f4c6a94c…` vérifié), cible unique
`ps3base_uwp`, `RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`,
strip `--strip-all`.

Preflight `--profile gta` : `VERDICT: OK` (12 DLL importées ==
référence, `KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=52`,
build-id exact à l'ancre, delta PE = 0, ABI posix). Chaînes binaires
(`strings -a`, strip) : `ringmap:` (3 ASCII), `PS3BASE_RING_MAP`
(1 ASCII), `mapped range refused` (1 ASCII), `ring mapped at creation`
(1 ASCII), `sessionframes` (2 ASCII + 1 UTF-16LE), `GOWA_FRAMES_HIST`
(3 ASCII + 1 UTF-16LE), `sessionframes armed` (2 ASCII), build-id
`ringmap-0455` (1 ASCII). `xbox-hist-verify.py smb:_candidates/gta/ringmap-0455.dll`
= **ARMABLE** (code 0) — le pré-contrôle binaire `--probe frames-hist`
accepte donc ce bras B.

## Vérification dé-map / repli (lecture du code, avant tout run)

`ringmap_unmap_before_submit()` (`wgpu_backend.cpp:348`) : si
`g_ringmap.map != nullptr`, `wgpuBufferUnmap(g_ringmap.buf)` puis remise
à zéro (`map/map_size/buf`), puis `stageu_flush()` (versement historique
en repli). Elle est appelée avant **tout** `wgpuQueueSubmit` pouvant
référencer le ring et avant réutilisation :

| Site | Submit | Dé-map avant ? |
|---|---|---|
| chunk (`draw`, `since>=chunk`, ligne 4806) | `wgpuQueueSubmit(g.queue, 1, &cb)` | oui — `ringmap_unmap_before_submit()` juste avant (4798) |
| fin de trame (`present_frame`, ligne 5154) | idem | oui — avant le submit (5150), suivi de `submit_begin/_end` (hist) |
| readback (`readback`, ligne 5051) | idem | oui — avant le submit (5050) |
| reuse (`ring_upload` 706, `ring_reserve` 751) | création/reprise de ring | oui — avant `push` de l'ancien ring au pool (nouveau mapping impossible pendant que l'ancien est ouvert) |
| self-test (4124, 4150) | triangle magenta + copie d_self-test | sans objet — aucun ring (`g_ring` nul au boot, self-test avant tout draw) |
| overlay surface présente (5427) | copie FPS `e` | sans objet — ne référence jamais le ring |
| capture async `capture_frame_for_host` (5613) | copie texture→`buf` | sans objet — `g.color` + buffer de capture dédié, jamais le ring ; appelée après le submit de trame dé-mappé |
| readback direct `read_frame` (5694) | copie texture→`buf` | sans objet — idem |

Repli backend (`ringmap_try_write:358`) : si
`wgpuBufferGetMappedRange(ring, 0, g.ring_size)` retourne `nullptr` **ou**
si `g.errors` a bougé (validation wgpu), le code logge
« ringmap: mapped range refused, fallback to stageu+QueueWriteBuffer »
(une fois), pose `g_ringmap.refused = true` (**repli définitif** pour
toute la session), dé-map s'il a malgré tout obtenu une range, et
retourne `false`. L'appelant retombe alors sur le chemin historique
exact : tampon `g_stageu` (même règle base/rel que 76ae9448) versé par
`stageu_flush()`/`wgpuQueueWriteBuffer` avant submit, ou write immédiat
en `bind_for`. Même repli si `offset+size > map_size` (retour `false`
sans latch), si un autre ring est déjà mappé (`buf != ring`), ou si le
kill-switch est actif. Aucun panic : la range n'est jamais écrite sans
être obtenue, et le latch évite de retenter un mapping refusé à chaque
draw.

Risque de corruption si dé-map manquant : un submit consommant le ring
pendant que la range est encore ouverte ferait lire au GPU des octets
jamais versés (données périmées/à zéro) ou un refus backend — image
corrompue/noire sans erreur dans le chemin chaud (le seul signal serait
`g.errors`/compteurs). Les 3 submits consommateurs (chunk/présent/
readback) et les 2 sites de reuse sont couverts ; les 5 autres submits
ne référencent jamais le ring (self-test, overlay, captures texture).
Le kill-switch `PS3BASE_RING_MAP=0` (création historique + CopyDst,
`mappedAtCreation=false`, `ringmap_enabled=false` dès la première
lecture d'env) reproduit 76ae9448 octet pour octet sans rebuild.

## Critère de session (format mécanisme, une session BA)

Compteur qui juge : ligne `ringmap: writes=.. mapped=.. direct=..
fallback=.. copy_saved_bytes=..` (fenêtre 5000 draws, cumulatif,
`wgpu_backend.cpp:3463`) — invariants exacts du code :
**writes = mapped + fallback** (chaque écriture stage compte 1 writes,
puis soit 1 mapped + size octets direct, soit 1 fallback),
**fallback == 0**, **copy_saved_bytes == direct** (octets NON copiés via
`g_stageu`) ; ligne fenêtre `appels/trame: wbuf=.. submit=..` en baisse
pour `wbuf` (versements `g_stageu` supprimés), submits inchangés ;
kill-switch `PS3BASE_RING_MAP=0` = historique exact. Δ draw ms
négatif (bras B − bras A) sur `draw_ms` (`frametimeline.csv`,
`ms_of(draw_first,draw_last)`) / `record` (`frames.bin`) confirme le
gain CPU (1,5–2,5 ms/image attendus).

Critère histogramme (bras A `frames-hist-2332` officiel,
md5 `fbb1c43f067fded4ce823aa051a0584a`, apparié via
`--probe frames-hist`) — **les deux seuils conjoints**, lus ajustés
(charge appariée, jamais bruts) :

- **% ≥ 3 vb** en baisse : `hist_33_4_50/hist_total`
  (bucket 33,4–50 ms de `frametimeline-summary.txt`, equally
  `frames.bin` GFRM1 re-bucketé) ;
- **% ≥ 4 vb** en baisse : `(hist_50_66_7+hist_ge66_7)/hist_total`
  (≥ 50 ms) ;

et **Δ draw ms** négatif (bras B − bras A) sur `draw_ms`
(`frametimeline.csv`, `ms_of(draw_first,draw_last)`) / `record`
(`frames.bin`), avec **gap** p50/p90/p95/p99/max, **spikes/min**,
**p99.9** (et max) en contexte sur `frames.bin` +
`frametimeline-summary.txt` (`hist_*` 5 buckets demi-ouverts).
`copy_saved_bytes` (cumulatif fenêtre) est la preuve mécanisme ;
`Δ draw ms` est la preuve effet.

Invariant : **octets versés identiques** par construction — offsets/
tailles/alignement 256 inchangés, mêmes `memcpy` aux mêmes offsets,
trous zéro-remplis par `resize` comme en base ; seul le transport change
(écriture directe dans la range mappée au lieu de tampon `g_stageu` +
`QueueWriteBuffer`). **Preuve pixel exigée en session** :
capture/readback identique à la référence (contrôle
`PS3BASE_RING_MAP=0` = rendu identique) — un écart pixel invalide la
manche même si les compteurs sont verts.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, fenêtre
effective divergente > 10 %, build-id mismatch, `ringmap:` absent ou
`writes=0`, `fallback > 0` persistant en mode mappé (signale un dé-map
ou un refus backend), `writes != mapped + fallback`,
`copy_saved_bytes != direct` avec `fallback=0`, écart pixel,
`DEVICE LOST`/crash (restaurer `c36ba73b` avant relance). Kill-switch sonde/levier : sentinelle
`LocalState\sessionframes` retirée = hist inerte (1 branche/hook) ;
`PS3BASE_RING_MAP=0` = chemin historique octet pour octet.

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=e99314bc1d2c78eddbc717971d1d309b \
B_SIZE=63594496 \
EXPECT_B_ID=ringmap-0455 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/ringmap-0455.dll'
```

Même commande avec `--dry-run` d'abord (pré-contrôles seuls), puis sans
`--dry-run`. Budget BA par défaut 480 s (2 manches, une session, format
mécanisme, sans ABBA ni `--require-aa`). Restauration `c36ba73b` après
chaque manche prouvée par md5 en flux (exit 3 = restauration non prouvée
⇒ arrêt).

**Rendu identique par construction** : mêmes flips, mêmes draws, mêmes
octets versés aux mêmes offsets — l'histogramme est no-op désarmé
(1 branche/hook, 0 `now_ns()`, 0 ligne/fichier/allocation) et ringmap ne
change que le transport (1 write par bloc dans la range mappée au lieu
d'1 `QueueWriteBuffer` par chunk), jamais le contenu versé ;
kill-switch `PS3BASE_RING_MAP=0` sans rebuild. Preuve pixel à fournir
en session (voir ci-dessus).
