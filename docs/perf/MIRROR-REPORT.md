# MIRROR-REPORT — verdict mirror-lite en une commande

```sh
scripts/xbox-mirror-lite-report.sh SESSION [--reference-load N] [--out F]
scripts/xbox-mirror-lite-report.sh SESSION --dry-run
```

Enchaîne `xbox-verdict-all.py`, `xbox-mirror-verify.py --pixels` (compteurs
`mirrorlite:`), `xbox-ms-per-draw.py`, `xbox-load-adjusted.py`
(`--reference-load 1000` par défaut), `xbox-capture-diff.py` (première paire
A1/B1 ou A/B). Écrit `<SESSION>/mirror-lite-report.txt` (ou `--out`) : une
page — deux chiffres vb ajustés @1000 (≥3 et ≥4), charges tardives, Δ µs/draw
+ IC95, Δ draw ms, `candidates`/`draws`, `hash_hit_pct`, verdict pixel,
conclusion en 3 lignes. Dossier incomplet, compteurs ou captures absents :
`n/a (raison)` explicite, jamais de traceback ; codes retour sources en note.
Lecture seule, aucun run ; `xbox-capture-diff.py` cherché dans `scripts/`,
`ps3base2/scripts/`, `xbox-proof/scripts/`. Tests : `bash -n`, `--dry-run`,
dossiers archivé et vide.
