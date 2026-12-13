# JALON-CHECK — paire de sessions contre le jalon

Outil : `scripts/xbox-jalon-check.sh` (copies durable + `xbox-proof/scripts/`), lecture seule, aucun run.

```sh
scripts/xbox-jalon-check.sh SESSION1 SESSION2 [--json] [--seuil-pct-ge3 20]
```

Seuil `--seuil-pct-ge3` : défaut **20** (cible officielle révisée par Maxime le 13/12, matin — cf. `JALON-CRITERIA`). `--seuil-pct-ge3=5` redonne l'ancien critère ≤5 % (abandonné, hors périmètre).

Par session : fenêtre (`xbox-window-check`), `% ≥3 vb`/`% ≥4 vb` bruts, appariés (`xbox-vb-dist --match-draws 10`) et ajustés @1000 (`xbox-load-adjusted`). Candidat : bras **B**, référence **A**.

Remplie (cf. `JALON-CRITERIA`) si : fenêtre exploitable, `n ≥ 300`/bras brut et apparié, apparié ≤ seuil (défaut 20 % ; repli ajusté si inexploitable ; discordance = non rempli), `≥4 vb` non dégradé (IC95 Δ, borne basse ≤ 0), sources comparables.

Verdicts : `JALON ATTEINT` (les deux, rc 0), `À CONFIRMER` (une, rc 1), `NON ATTEINT` (rc 1), `INVALIDE` (fenêtre KO, `n < 300`, sources ≠, rc 2). `DEVICE_LOST`/image identique/restoration `c36ba73b` : attestations séparées (hors outil).

Tests : `scripts/test_xbox_jalon_check.sh` (cas 9–10 : seuil 20 % par défaut, `--seuil-pct-ge3 5`).
