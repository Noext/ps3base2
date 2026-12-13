# ms/draw (`xbox-ms-per-draw.py` → `xbox-drawcost.py` étendu)

```sh
python3 scripts/xbox-ms-per-draw.py --all [--json]   # tableau unique des sessions archivées
python3 scripts/xbox-ms-per-draw.py --arms DIR_A DIR_B [--json]
python3 scripts/xbox-ms-per-draw.py SESSION [--exclude NOM …] [--json]
```

`xbox-ms-per-draw.py` délègue tout à `xbox-drawcost.py` (source unique, rien de dupliqué). Par image fenêtrée `ly-`+5,2→+62,2 s (`draws>0`, GFRM1 `draw`@2/`draws`@13) : `ms_per_draw = draw_ms/draws` (`µs/draw` conservé). Par bras : n, moyenne, σ, p50/p95, IC95 bootstrap blocs L=10 (graine fixe). Δ B−A : IC blocs ; décomposition exacte coût/nombre du `draw` total (réutilisée) ; `n_required` images/bras pour ±5 %/±2 % (α 5 %, puissance 80 %, DEFF blocs). Verdict coût : `en baisse` (Δ≤−2 %, IC<0), `en hausse` (Δ≥+2 %, IC>0), sinon `neutre`. `--all` : une ligne/session archivée (dédupliquée), aucun pool inter-session ; sans `frames.bin` → `non concluant`. Aucun run.
