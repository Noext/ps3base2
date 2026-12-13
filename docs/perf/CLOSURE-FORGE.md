# CLOSURE-FORGE — clôture sur sessions assemblées forge

Outil : `scripts/xbox-closure-report.sh --forge TAG1 TAG2` (auto-détecté
si une manche porte `frames/`/`logs/`), lecture seule, aucun run.

Une session forge = `forge-sessions/<tag>/` : 4 runs A1/B1/B2/A2, chacun
`frames/frames.bin` (+GVBS1 éventuel), `logs/ps3base.log`,
`traces/frametimeline.csv`, `screenshots/`. Normalisation temporaire par
liens symboliques vers la disposition classique, puis mêmes outils :
fenêtre, `n`/bras, `% ≥3 vb` et `% ≥4 vb` bruts et appariés ±10 %
(exacts si GVBS1, sinon estimés étiquetés), Δgap apparié, Δdraw,
`DEVICE_LOST` relu dans `logs/*.log`, verdict forge par run.

Par session : `conforme` si `% ≥3 vb` apparié B ≤ 20 % (`--target`).
Finale : `JALON ATTEINT` (deux conformes, rc 0), `À CONFIRMER` (une,
rc 1), `NON ATTEINT` (rc 1), `INVALIDE` (rc 2). Refus : manche manquante,
`frames.bin` absent, sources exact/estimé différentes entre bras.
Restauration `c36ba73b` non exigée en forge (pas de `session.log`).
Tests factices §§12a–e : `test_xbox_closure_report.sh` (49 cas).
