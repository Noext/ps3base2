# FINISHGATE-REJECTED — `finishgate-fix-0038` est une perte (analyse, aucun run)

Session **01:35–01:42**, BA : A = `frames-hist-2332`, B = `finishgate-fix-0038` (`988f1ec2`).

| | A | B | Δ |
|---|---:|---:|---|
| draws/flip (équité) | 1057,97 | 1126,98 | +6,5 % — `comparable`, fenêtre +0,8 % |
| gap/image | — | — | **+4,06 ms (+10,2 %)**, IC95 **[3,05 ; 5,02]** |
| spikes/min ≥50 ms | 77,9 (74) | 141,3 (134) | **+81 %** |
| p99 / max gap | 66,85 / 115,2 ms | 69,65 / 116,5 ms | +2,80 / +1,3 ms |

**REJETÉE.** Équité comparable : ce n'est pas un artefact de scène.

**Compteurs absents** : la DLL `988f1ec2` n'embarque pas la sonde buckets
`finishgate-mech` (`waits5/10/20/50`, `wait_ms_avg/max`) — 0 ligne émise.
Verdict sur métriques appariées ; mécanisme non prouvé.

**Hypothèse la plus probable** : sauter le `Finish` de chunk laisse la liste
de commandes grossir → chaque fin de chunk coûte plus cher, attente repoussée
et amplifiée dans le `draw`/`submit` suivant (+4,06 ms mesuré). Non prouvable
ici : ni buckets, ni profondeur de file mesurés.

**Pour sauver l'idée** : variante `Finish` tous les N chunks (N=2, 4, 8…),
profondeur de file mesurée, buckets vérifiés **dans le binaire avant** la
session. Reprise seulement si Δgap IC95 < 0 **et** `waits50` ↓.
