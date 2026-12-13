# SESSIONS-PLAN-0600 — file après forge (préparation, aucun run)

## Contexte

LEGO détient la console depuis 05:16 ; forge (run 7) a la priorité ensuite. GTA ne prend la console que si elle est libre ≥300 s après le `free` de forge (refus tour exit 2 = arrêt, aucun override/retry). Une session à la fois, détachée `--owner gta`, fenêtre `ly-@0.20:25` (20 s), `--probe frames-hist`, `CHARGE_BAND=999`, `--dry-run` d'abord ; bras A `frames-hist-2332` (`fbb1c43f…`/63591936). Verdict : `% ≥3 vb` et `% ≥4 vb` ajustés @1000 (domaine [950,1200], `|A1−A2|≤5 pts`) + `Δ draw ms` ; restauration `c36ba73b` prouvée, `DEVICE_LOST=0`, pixel strict.

## File (lancer dans cet ordre)

| # | Levier (md5/taille) | Ordre/budget · durée | Verdict attendu @1000 (≥3 vb / ≥4 vb, mécanisme) | Critère d'arrêt (rejet) |
|---|---|---|---|---|
| 1 | `mirror-lite-hist-0452` (`e9844786ee6b70f277859a64b62103d0`, 63610368) — `B_MD5=e9844786ee6b70f277859a64b62103d0 B_SIZE=63610368 EXPECT_B_ID=mirror-lite-hist-0452`, tag `mirror-lite-hist` | ABBA · 960 s · ~16 min max | ≥3 ≈3–6 % (Δ −27…−30 pts), ≥4 ≈1 % ; Δdraw −7,7…−8,5 ms, IC<0, `hash_hits>0` | `hash_hits=0`, pixel divergent, `DEVICE_LOST`, charge hors domaine |
| 2 | `ringmap-0455` (`e99314bc1d2c78eddbc717971d1d309b`, 63594496) — `B_MD5=e99314bc1d2c78eddbc717971d1d309b B_SIZE=63594496 EXPECT_B_ID=ringmap-0455`, tag `ringmap-0455` | ABBA · 960 s · ~16 min | ≥3 ≈29–31 % (Δ −2,4…−4,0 pts, sous 4,3 → trancher en Δdraw −1,5…−2,5 ms), ≥4 ≈2 % ; `ringmap:` `writes=mapped, fallback=0, copy_saved>0` | `fallback>0`, `writes≠mapped`, pixel divergent, `DEVICE_LOST` |
| 3a | `frustumcull` — **pas de DLL NAS à ce jour** (branche `perf/frustumcull` @96284a9c, OFF par défaut `PS3BASE_FRUSTUMCULL=1`) : build+dépôt d'abord, puis session ; si `PS3BASE_FRUSTUMCULL` non armable en Xbox (aucune sentinelle `uwp_entry`), preuve pixel ≥200 paires ON/OFF (`xbox-pixel-proof.py`, exécution scriptée) avant tout verdict vb | ABBA · 960 s · ~16 min (si DLL déposée) | ≥3 selon part hors champ (30 %→−≈5 pts, 50 %→−≈10 pts), ≥4 ≈2 % ; `frustumcull: tested/skipped`, Δdraw −3,7…−6,2 ms à 30–50 % | `skipped=0` / `vp_nonaffine` dominant, pixel non strict, `DEVICE_LOST` |
| 3b | `smallcull-0502` (`74bc60a6d4e26822c0b495fe09cd1691`, 63594496) — sentinelle `LocalState\smallcull` 0/16/32, captures t0/t20 obligatoires | BA · 480 s · ~8 min par valeur | pixel strict seul juge : `identique` (RMSE=0) exigé ; ≥3/≥4 @1000 informatifs seulement | toute paire `divergent` = rejet immédiat ; `acceptable` ≠ preuve |
| 4a | `vslots2-hist-0334` (`d9cc4881…`, 63595008) | ABBA · 960 s | ≥3 ≈30,6 %, ≥4 ≈2 % ; Δdraw ≈−1,5 ms (`vslots2:` actif) | `vslots2:` absent/`sauves=0`, pixel ≠0 |
| 4b | `ringbatch-hist-0428` (`eec5047b…`, 63589376) | ABBA · 960 s | ≥3 ≈30,6 %, ≥4 ≈2 % ; Δdraw ≈−1,5 ms | `ringbatch:` absent, pixel divergent, désynchro |
| 4c | `texmemo2-hist-0322` (`29eef997…`, 63594496) | ABBA · 960 s | ≥3 ≈31 %, ≥4 ≈2 % ; Δdraw ≈−1,2 ms | `saved=0`, pixel divergent (texture périmée) |
| 4d | `bindmemo-hist-0327` (`a46e5294…`, 63592960) | ABBA · 960 s | ≥3 ≈32,4 % (vb muet, Δdraw seul conclut), ≥4 ≈2 % ; Δdraw ≈−0,4 ms | compteurs `bindmemo` absents/0 |

Commande commune (substituer `B_MD5/B_SIZE/EXPECT_B_ID`/`--tag`/ordre ci-dessus) :

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=<md5-B> B_SIZE=<size-B> EXPECT_B_ID=<build-id> WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=<960|480> ./scripts/xbox-session-detached.sh --owner gta --tag <tag> ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order <ABBA|BA> 'smb:_candidates/gta/<build-id>.dll' <build-id>
```

`drawbatch` = **interdite** jusqu'au fix (`merged` non prouvé, refus « different pipeline ») ; `counterbatch-0320` = **clos** (actif et neutre, Δdraw IC inclut 0). Sources : `MIRROR-LITE-GO.md`, `SESSION-QUEUE-0500.md`, `METHOD-V3.md`, `VARIANT-RINGMAP.md`, `VARIANT-SMALLCULL.md`, `FRUSTUM-FEASIBILITY.md`, `FINAL-PROJECTION.md`.
