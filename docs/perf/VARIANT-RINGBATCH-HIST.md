# VARIANT-RINGBATCH-HIST — ringbatch + histogramme portable (build only, aucun run)

Branche `perf/ringbatch-hist` depuis `perf/ringbatch` (`c7aec562` =
`330f6d16` sur `76ae9448` = `c36ba73b`), commit `601786c3` (patch
histogramme portable, sentinelle seule, inerte quand désarmé ;
`docs/perf/hist-portable.patch` versionné, apply sans conflit, hunks
`wgpu_backend` décalés). La ligne `ringbatch: stages/flushes/directs`
est inchangée (`runtime/src/gpu/wgpu_backend.cpp`, fenêtre 5000 draws,
kill-switch `PS3BASE_RING_BATCH=0` = `frame=0` + writes directs) ;
`stageu_flush`, submit chunk/present/readback et readback inchangés
côté structure.

Motif : `ringbatch-2137` (md5 `dfbdea2c…`, 63 579 648 o) ne porte pas
`sessionframes` (0 hit) → `--probe frames-hist` impossible, pas de
`frames.bin`/p99.9, alors que ringbatch est un levier `record`. Ce
combiné fournit le bras B `--probe frames-hist` du levier ringbatch.

## Artefact déposé

`_candidates/gta/ringbatch-hist-0428.dll` (63 589 376 o, md5
`eec5047b062a2e24dbfed7baa591a1fd`, relu en flux NAS = bac) +
`ringbatch-hist-0428.json` (5 746 o, md5 `424478b12f8748a5667e10572c3760df`,
relu en flux conforme). Build-id `ringbatch-hist-0428`,
`PS3BASE_BUILD_ID=ringbatch-hist-0428`.

Bac neuf `gta-ringbatch-hist-0415` (`sbx_cwcubtjzaz`, xlarge, source
clonée GitHub `origin` public `perf/ringbatch-hist` @ `601786c3`, code
amené par `git push` direct — aucun bundle/archive > 50 Mo sur noext),
recette corrigée POSIX (toolchain explicite md5 `8374f61c…`,
`poll_wait.h` build-local md5 `d213cbd5…`, `out-gta` + wgpu repris du
bac témoin `gta-timeres-hist-0205`, md5 wgpu `f4c6a94c…` vérifié),
cible unique `ps3base_uwp`, `RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`,
strip `--strip-all`.

Preflight `--profile gta` : `VERDICT: OK` (12 DLL importées ==
référence, `KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`,
build-id exact à l'ancre, delta PE = 0, ABI posix). Chaînes binaires
(`strings -a`, strip) : `ringbatch:` (1 ASCII), `PS3BASE_RING_BATCH`
(1 ASCII), `sessionframes` (2 ASCII), `GOWA_FRAMES_HIST` (3 ASCII),
build-id `ringbatch-hist-0428` (1 ASCII). Le pré-contrôle binaire
`--probe frames-hist` accepte donc ce bras B, contrairement à
`ringbatch-2137` (0 hit `sessionframes`) qui mourrait sur
« sessionframes armed » absent en manche B.

## Ce que la session prouve

Critère levier (compteur propre, lu par `xbox-mechanism.py` famille
`record`/ring) : ligne `ringbatch: stages=.. flushes=.. directs=..`
(fenêtre 5000 draws, delta courant uniquement) — **directs = 0**,
**flushes/trame** tend vers chunks+presents (~3–4) au lieu de
chunks+presents+parasites ; ligne fenêtre
`appels/trame: wbuf=.. submit=..` en baisse pour `wbuf`, submits
inchangés ; kill-switch `PS3BASE_RING_BATCH=0` = historique exact.

Critère histogramme (bras A `frames-hist-2332` officiel,
md5 `fbb1c43f067fded4ce823aa051a0584a`, apparié via
`--probe frames-hist`) — **les deux seuils conjoints** :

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

Invariant : **octets versés identiques** par construction — offsets/
tailles/alignement 256 inchangés, mêmes `memcpy` aux offsets relatifs,
trous zéro-remplis par `resize` comme en base ; le seul changement est
le regroupement (flush de tête de `bind_for` supprimé en mode batch,
frontière = changement de ring seulement ; au wrap `b != ring`,
l'ancien tampon est versé puis la base bascule sur le nouveau ring au
lieu de N directs). **Preuve pixel exigée en session** : capture/
readback identique à la référence (contrôle
`PS3BASE_RING_BATCH=0` = rendu identique) — un écart pixel invalide la
manche même si les compteurs sont verts.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, fenêtre
effective divergente > 10 %, build-id mismatch, `ringbatch:` absent
ou `n=0`, `directs > 0` persistant en mode batch, écart pixel,
`DEVICE LOST`/crash (restaurer `c36ba73b` avant relance).
Kill-switch sonde/levier : sentinelle `LocalState\sessionframes`
retirée = hist inerte (1 branche/hook) ; `PS3BASE_RING_BATCH=0` =
chemin historique octet pour octet.

## Incompatibilité connue avec `finishgate` — ne pas empiler

`finishgate` (`1a4ff106`, `PS3BASE_FINISH_GATE`) supprime le cycle de
chunk complet (`stageu_flush` + `end_pass` + `wgpuCommandEncoderFinish`
+ `Submit` + fence tous les 400 draws) et ne garde que le Finish de
trame dans `present_frame`. Ringbatch, lui, supprime le **flush de
tête de `bind_for`** (le flush parasite après le premier draw de
chaque chunk, dû à `ring_upload()` posant `frame=0`) en gardant
intact le cycle de chunk (le flush avant submit chunk/present/readback
reste l'unique frontière par chunk, `stageu_flush` inchangé à ces
sites). Les deux leviers touchent donc la même frontière de
chunk/submit, en sens opposés : **ne pas les empiler** — empiler
`finishgate` sur ringbatch (ou l'inverse) perdrait la frontière qui
verse le tampon avant le submit de chunk et exposerait le risque de
désynchro documenté dans `VARIANT-RINGBATCH.md` (tampon non versé
avant un submit qui consomme ses slots). Tester séparément.

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=eec5047b062a2e24dbfed7baa591a1fd \
B_SIZE=63589376 \
EXPECT_B_ID=ringbatch-hist-0428 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/ringbatch-hist-0428.dll'
```

Même commande avec `--dry-run` d'abord (pré-contrôles seuls), puis sans
`--dry-run`. Budget BA par défaut 480 s (2 manches, une session, format
mécanisme, sans ABBA ni `--require-aa`). Restauration `c36ba73b` après
chaque manche prouvée par md5 en flux (exit 3 = restauration non prouvée
⇒ arrêt).

**Rendu identique par construction** : mêmes flips, mêmes draws, mêmes
octets versés aux mêmes offsets — l'histogramme est no-op désarmé
(1 branche/hook, 0 `now_ns()`, 0 ligne/fichier/allocation) et ringbatch
ne change que le regroupement des versements (1 écriture par chunk de
400 draws au lieu de 2, directs au wrap → 0), jamais le contenu versé ;
kill-switch `PS3BASE_RING_BATCH=0` sans rebuild. Preuve pixel à fournir
en session (voir ci-dessus).
