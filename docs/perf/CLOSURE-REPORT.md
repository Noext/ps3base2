# CLOSURE-REPORT — rapport de clôture Xbox (deux sessions)

Outil : `scripts/xbox-closure-report.sh` (copies `ps3base2/scripts/`,
`xbox-proof/scripts/`), lecture seule, aucun run.

```sh
scripts/xbox-closure-report.sh S1 S2 [--target 20] [--json]
```

Par session : fenêtre (`xbox-window-check`), `n`/bras, `% ≥3 vb` et
`% ≥4 vb` bruts et appariés ±10 % (`xbox-vb-dist --match-draws 10`),
`Δgap`/`Δdraw` appariés ±10 % (`xbox-gap-verdict`, repli brut dit),
`DEVICE_LOST` et restauration `c36ba73b` relus dans `session.log`.
Verdict session : `conforme`/`non conforme`/`invalide` contre le seuil
`--target` (défaut **20 %**, cible : `% ≥3 vb` apparié du candidat B).
Finale : `JALON ATTEINT` (deux conformes valides, rc 0), `À CONFIRMER`
(une, rc 1), `NON ATTEINT` (rc 1), `INVALIDE` (rc 2). Jamais de `p50` ;
nb exacts contre estimés = refus. Tests : `test_xbox_closure_report.sh`.
