# Phases live — verdict (`xbox-live-phases.py`)

`python3 scripts/xbox-live-phases.py SESSION [--short] [--json] [--bootstrap N] [--phases off:60,on:60,off:60,on:60]`

Phases vivantes → verdict : 3 lignes
(`spikes/min on vs off`, `p99 on vs off`, `conclusion`) + tableau par
phase. Attribution image→phase par les lignes `live: mode=` (fenêtre
utile `[t_i+5, t_{i+1}-5)`, phase 1 ancrée à l'amorçage, patron
`live_extract`). Images : `frames.bin` GFRM1 si présent, sinon
intervalles `rsx: flip` ; attentes = `framebudget wait_ms` si présent.
Cohérence invalidante : bascule du mode attendu dans ±2 s du début
nominal (amorçage + durées cumulées) ; sinon phase exclue, verdict
partiel. Par phase : images, durée, p50/p95/p99/p99.9/max, spikes/min,
attentes ≥5/10/20/50 ms. On vs off par paire et en moyenne, IC95
bootstrap (blocs circulaires L=10). Seuil ±20 % spikes/min.
