# VARIANT-COUNTERBATCH — compteurs accumulés en locaux, publiés 1×/chunk (build only, aucun run)

Branche `perf/counterbatch` depuis `76ae9448` (= `c36ba73b` « base qui marche ») :
`0a4845f3` (counterbatch) + `8a275d9a` (histogramme portable par-dessus) +
`5b83f698` (fix de portée : toggle/`CounterBatch` avant `stageu_flush`, flush
`!chunk` dans sa portée). Patch histogramme portable
`docs/perf/hist-portable.patch` (md5 `39858d1f…`, sentinelle seule, inerte
quand désarmé) appliqué proprement par-dessus, aucun poll touché dans le diff
combiné (zéro ligne `wgpuDevicePoll`).

Motif (`RECORD-PLAN.md` ligne 13/21, poste « Compteurs, verrous, poll ») :
émettre compteurs/verrous en fin de chunk seulement, **aucun poll retiré**
(`pollless-2120` rejeté : 226 vs 48 spikes/min). Les incréments append-only
par draw/emplacement (draws, unités, tailles, verrous de stats overlay,
compteurs d'appel `c_wtex`/`c_bgcrea`/`c_texcrea`/`c_samplercrea`, pipelines/
textures/skipped, compteurs de création/vues, uploads buffer/texte) sont
accumulés en locaux plats (`g_cb`) et publiés **une seule fois par chunk**
(frontière `PS3BASE_WGPU_CHUNK_DRAWS` dans `draw()`, entrée `present_frame()`
et `stats()` pour les lecteurs externes). Valeurs finales identiques : chaque
compteur batché est append-only sans lecteur intra-chunk ; ceux relus en
plein chunk (compteurs d'événements, clés de cache, budgets, durée de vie
d'anneau, compteurs d'objets, timers ledger gatés) restent par-draw.
`c_submit`/`c_poll` restent par-appel quand `call_counters_on`, jamais touchés
quand désactivés.

## Artefact déposé

`_candidates/gta/counterbatch-0320.dll` (63 591 424 o, md5
`c6c22db99251204440be5239baa4d170`, relu en flux NAS = bac) +
`counterbatch-0320.json` (4947 o, md5 `9e0ede655a92acf0de6558b26d419f7d`,
relu en flux NAS = bac). Build-id `counterbatch-0320`,
`PS3BASE_BUILD_ID=counterbatch-0320`.

Bac neuf `gta-counterbatch-0325` (`sbx_53ew63liay`, xlarge,
`autoStopMinutes=0`, source clonée GitHub `origin` public
`perf/counterbatch` @ `8a275d9a`, fix `5b83f698` appliqué par patch
(md5 `de200864…`) — le `git fetch` du fix a été bloqué sous charge hôte ~100,
équivalence de code vérifiée (mêmes marqueurs, diff 1 fichier) ; code amené
par `git push` direct, aucun bundle/archive >50 Mo sur noext), recette
corrigée POSIX (toolchain explicite md5 `8374f61c…`, `poll_wait.h`
build-local md5 `d213cbd5…`, `out-gta` + wgpu repris du bac témoin
`gta-timeres-hist-0205`, md5 wgpu `f4c6a94c…` vérifié), cible unique
`ps3base_uwp`, `RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip.
Note : un premier bac (`gta-counterbatch-0323`) a été perdu pendant
l'installation apt (arrêt auto en plein `apt-get`) ; le build vérifié est
celui de `gta-counterbatch-0325`.

Preflight `--profile gta` : `VERDICT: OK` (12 DLL importées == référence,
`KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`, build-id exact à
l'ancre, delta PE = 0, toolchain `14-posix`). Chaînes binaires (ASCII +
UTF-16LE) : `counterbatch:` (1 ASCII), `PS3BASE_COUNTER_BATCH` (1 ASCII),
`sessionframes` (3 ASCII + 1 UTF16LE), `GOWA_FRAMES_HIST` (3 ASCII +
1 UTF16LE), `sessionframes armed` (2 ASCII), build-id `counterbatch-0320`
(1 ASCII). Le pré-contrôle binaire `--probe frames-hist` accepte donc ce
bras B.

## Ce que la session prouve

Critères (`RECORD-PLAN.md` : « % ≥3 vb, % ≥4 vb (fenêtre, n) + Δ draw ms »,
compteurs finaux identiques) : **% images ≥3 vb** et **% ≥4 vb** sur la
fenêtre appariée (n images) + **Δ draw ms** mécanisme (bras A
`frames-hist-2332` officiel, apparié via `--probe frames-hist`). Preuve
d'activité du levier : ligne `counterbatch: flushed=N saved_updates=M
per_draw=0|1` (tous les 32 flushes ; `per_draw=1` si chunk désactivé).
**Zéro régression compteurs de diagnostic** : les valeurs de fenêtre des
compteurs (`draws`, pipelines, textures, vues, uploads) doivent être
identiques à la référence ±1 — tout écart > 1 invalide la manche comme
régression du batching. Histogramme : `session/frames.bin` GFRM1 +
`frametimeline.csv` + `frametimeline-summary.txt` (`hist_*` 5 buckets,
`gap_ms p50/p90/p95/p99/max`), preuve `sessionframes armed` dans
`ps3base.log`. Sans `frames.bin` ou `hist_source=log-averaged` : manche
invalide.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, fenêtre effective
divergente > 10 %, build-id mismatch, `counterbatch:` absent ou
`saved_updates=0` (levier mort), compteurs de diagnostic finaux divergents
> ±1 vs référence, `DEVICE LOST`/crash (restaurer `c36ba73b` avant relance).
Kill-switch : `PS3BASE_COUNTER_BATCH=0` = comportement historique octet
pour octet (updates par draw exactes).

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=c6c22db99251204440be5239baa4d170 \
B_SIZE=63591424 \
EXPECT_B_ID=counterbatch-0320 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/counterbatch-0320.dll'
```

Même commande avec `--dry-run` d'abord (pré-contrôles seuls), puis sans
`--dry-run`. Budget BA par défaut 480 s (2 manches, une session, format
mécanisme, sans ABBA ni `--require-aa`). Restauration `c36ba73b` après
chaque manche prouvée par md5 en flux (exit 3 = restauration non prouvée
⇒ arrêt).

**Rendu identique par construction** : runtime seulement, jamais le rendu
(mêmes flips, mêmes draws) — les hooks histogramme sont no-op désarmés
(1 branche/hook, 0 `now_ns()`, 0 ligne/fichier/allocation), aucun poll
retiré, et les valeurs finales des compteurs publiés sont identiques par
accumulation locale (aucun lecteur intra-chunk ne voit de valeur retardée
hors fenêtre bornée d'un chunk).
