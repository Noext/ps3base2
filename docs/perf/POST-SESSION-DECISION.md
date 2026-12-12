# Post-session bindlayout — matrice de décision

A=`c36ba73b` (md5 `c36ba73bee…`) vs B=`bindlayout-clean-1435` (md5 `587b4646…`, `6613a56c`). Critère §5 : fps ≥+2 % stable **ou** `draw` −0,5 ms/img, 0 crash, captures saines.

| Résultat | Action |
|---|---|
| **adopté** | Merger `perf/bindlayout-clean` (3 fichiers GPU) dans `unifie`. Avant : rebase, `ctest` vert, monde/menus/pauses Linux verts, captures Xbox saines. Suite : court-circuit `guard_sampled` sans partage, puis `bgmiss` ; crossflush seulement avec preuve FNV (gain nul mesuré). |
| **neutre** | Garder `c36ba73b`, ne pas merger. Re-mesurer (plus de reps, ABBA) ; tester `PS3BASE_WGPU_LEGACY_LAYOUT=1` et variante masque∪`texture_mask` ; consigner verdict/logs. |
| **rejeté** | Rollback `c36ba73b` prouvé par md5 relu. Analyser captures/logs : unités cassées (noir/magenta), `DEVICE LOST`, draws sautés, churn pipelines/gaps >500 ms. Réouverture : réflexion corrigée, FNV identique Linux/VM, nouvel A/B. |
| **invalide** | Build-id identiques, `DEVICE LOST`, fenêtre non comparable (`ly-` absent, monde manqué, sonde traînante, log tronqué). Refaire protocole §2 : manches même verrou, chunk défaut 400, aucune sentinelle. |

**Preuves** (`docs/perf/evidence/`, `/root/Dev/ps3/xbox-proof/bindlayout-session[-tag]/`) : `verdict.json/.md`, logs A/B, `t0/t30/t60.png`, md5 partagés/DLL A/B, `session.log`.

**MERGE-PLAN** : remplacer l'ancien `perf/bindlayout` (#16) par `6613a56c` après `perf/base76` (`0db9c388`, #17) — dépendance dure. Conflits probables : `wgpu_backend.cpp` (pipekeyfix/pipe/bind/passes), `BgKey` 49→56, `PipeKey.layout_mask`. B+T par fusion, ff-only.
