# HANDOVER-0900 — passation perf Xbox (13/12, aucun run)

Budget jalon : **11,6 ms de gap** @1000, **non atteint**. Seul acquis prouvé : `mirror-lite` — Δdraw **−4,4 ms**, Δgap apparié **−1,5 à −2,6 ms**, gain `≥3 vb` borné à **≈−6 pts** (biais d'ordre non tranché). `pipecache` : mécanisme OK, **aucun effet mesurable à charge égale** ; à refaire seulement en cache chaud, jamais en cumul.

| Build-id | md5 relu (8 hex) | Statut |
|---|---|---|
| `frustumcull-guards-0723` | `74341685` | Prête — manche ON, #1 |
| `mirror-lite-hist-0452` | `e9844786` | Seul acquis ; confirmation |
| `spikestack3-0554` | `9ccd1043` | ARMABLE — pile #2 |
| `spikestack5-0750` | `c55e3e94` | ARMABLE — après #1 ≥10 % |
| `mirrorfrustum` | — | Code `141e90f2` ; **aucun md5 NAS relu** |
| `mirrorwin-0816` | `d5edb873` | ARMABLE |
| `mirrorpipepre-0822` | `ad032ad0` | ARMABLE |
| `ringmap-fix-0638` | `89d1978f` | ARMABLE (redéposé 08:19) |
| `stack-pdb-0721` | `76d20386` | ARMABLE, conditionnée |
| `smallcull16-0745` | `8c24f8ad` | ARMABLE — accord Maxime |
| `winlite-0651` | `41babff2` | ARMABLE ; pixel identique |
| `drawbatch-fix-0525` | `03e08663` | ARMABLE ; JSON absent |
| `slowdraw2-0649` | `f4913be6` | Sonde ; mesure seule |
| `frames-hist-vb2-0838` | `bcd3b1ae` | ARMABLE (hist portable + `GVBS1` exact) ; bras A exact-vb, fiche `VARIANT-FRAMES-VB2.md` |

Console tenue par **LEGO par cycles**. Veilleur `xbox-slot-once.sh` (`xbox-proof/scripts/`, automatisation toutes les 2 min) saisit le prochain créneau `gta ≥300 s` pour la manche ON seule `frustumcull-guards-0723`, candidate figée. Désarmement : toucher `xbox-proof/logs/.slot-once-<date>.done` (→ `SKIP déjà tenté`) ou arrêter l'automatisation ; `--force` = manuel seul. Journal : `xbox-proof/logs/slot-once.log` (`SKIP`/`lancement`, horodatés) ; `--dry-run` = décision sans tir. Fail-closed : md5 épinglés, session unique, candidat ARMABLE relu, un essai/jour, zéro retry.

Suite décidée par : (1) `skipped/tested` du cull — **≥10 % = levier vivant**, ≥25 % = bascule jalon, <10 % = abandon ; (2) session propre `mirror-lite` — trancher le biais d'ordre avant tout empilement ; (3) **choix de Maxime** : retrait visuel (`smallcull`, accord) ou cible révisée `≥3 vb ≤20 % @1000` (déjà tenue à 12,7 %, à verrouiller ×2).

Pièges : md5 relu en flux SMB = seule autorité ; un dépôt via lien Harbor n'est **pas** un dépôt NAS ; ne jamais éditer un script en cours d'exécution ; juger en Δgap apparié, jamais en draw ; `p50` compteur ≠ mesure.
