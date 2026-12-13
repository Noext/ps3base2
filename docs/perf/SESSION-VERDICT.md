# Verdict session — commande unique après chaque session

Après chaque session Xbox, lancer **une seule** commande (lecture seule,
aucun run, aucune console) :

```sh
scripts/xbox-session-verdict.sh SESSION          # markdown, exit 0/2
scripts/xbox-session-verdict.sh SESSION --json   # même contenu structuré
scripts/xbox-session-verdict.sh SESSION --reference-load 1000
```

Copies durables : `ps3base2/scripts/xbox-session-verdict.sh`,
`xbox-proof/scripts/xbox-session-verdict.sh` (même fichier).

Elle enchaîne dans l'ordre : `xbox-window-check --fix-suggest` →
`xbox-vb-dist --source gap --match-draws 10` → `xbox-load-adjusted
--reference-load 1000` → `xbox-us-per-draw` → `xbox-record-delta` (si
bras A/B). Fenêtre non exploitable : dit, continuation sur la fenêtre
maximale commune suggérée. Sortie : un bloc markdown (% ≥3 vb et % ≥4 vb
bruts **et** appariés, Δ µs/draw post-init et ms/draw, avertissements,
verdict mécanisme `gain`/`neutre`/`perte` séparé du verdict vb).

Interdits : conclure sur `p50`, sur un cumul d'`avg` non fenêtré, ou
sans fenêtre et n par bras — toujours affichés en tête. Exit 0 =
fenêtre exploitable, 2 = non exploitable.
