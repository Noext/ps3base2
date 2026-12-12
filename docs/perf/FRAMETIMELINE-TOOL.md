# FRAMETIMELINE-TOOL — rapporteur par image (outillage, aucun run)

`tools/frametimeline_report.py` lit `frametimeline.csv` (une ligne/image :
`prod_start/end`, `draw_start/end`, `flip_req`, `flip_done`, `vblank_tick` ;
suffixes `_ms/_us/_ns/_s/_ticks`, alias tolérés, dérivées recoupées si
fournies). `frames.bin` n'est pas lu.

Sorties : histogramme des gaps `<33,4 / [33,4,50) / ≥50 ms`, médiane/p95/p99/max
par delta, décomposition moyenne, poste dominant des frames `≥33,4 ms`
triées, recouvrement production/draw. JSON + Markdown + CSV annoté.

```
python3 tools/frametimeline_report.py frametimeline.csv --check \
  --json out.json --markdown out.md --csv annotated.csv
```

Vérifié : `tools/test_frametimeline_report.py` (CSV synthétique calculé à la
main : sérialisation, recouvrement, flip tardif ; exit 2 absent, exit 1
`--check` KO). Hypothesis : une seule horloge monotone pour tous les
horodatages. Limites : biais d'horloge inter-threads indétectable, gaps
signés (négatif = recouvrement), `vblank_align` = distance au tick déclaré,
quantification d'entrée héritée par les percentiles.
