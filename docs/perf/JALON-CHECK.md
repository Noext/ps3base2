# JALON-CHECK — paire de sessions contre le jalon

Outil : `scripts/xbox-jalon-check.sh` (copies durable + `xbox-proof/scripts/`), lecture seule, aucun run.

```sh
scripts/xbox-jalon-check.sh SESSION1 SESSION2 [--json]
```

Par session : fenêtre (`xbox-window-check`), `% ≥3 vb`/`% ≥4 vb` bruts, appariés (`xbox-vb-dist --match-draws 10`) et ajustés @1000 (`xbox-load-adjusted`). Candidat : bras **B**, référence **A**.

Remplie (cf. `JALON-CRITERIA`) si : fenêtre exploitable, `n ≥ 300`/bras brut et apparié, apparié ≤ 5 % (repli ajusté si inexploitable ; discordance = non rempli), `≥4 vb` non dégradé (IC95 Δ, borne basse ≤ 0), sources comparables.

Verdicts : `JALON ATTEINT` (les deux, rc 0), `À CONFIRMER` (une, rc 1), `NON ATTEINT` (rc 1), `INVALIDE` (fenêtre KO, `n < 300`, sources ≠, rc 2). `DEVICE_LOST`/pixel/restoration : attestations séparées.

Tests : `scripts/test_xbox_jalon_check.sh`.
