# Δ record (`xbox-record-delta.py`)

```sh
python3 scripts/xbox-record-delta.py SESSION [--exclude NOM …] [--json]
python3 scripts/xbox-record-delta.py --arms DIR_A DIR_B [--json]
```

Par manche (fenêtre `ly-` +5,2→+62,2 s) : `draw` ms/image (GFRM1) ; `record`/`bind`/`pipeline` (`phases:`), `stageu` (CSV, non apparié), `before`/`mirror` µs/draw (`drawprof2:`) si présents. Bras poolé : moyenne, médiane, IC95 blocs L=10. Δ B−A (ms, %) ; images/bras pour 1 ms et 0,5 ms (σ poolée, DEFF) ; Δrecord + reste = Δdraw. 3 lignes tête + détail, `--json` ; absent → `n/a`.

Tests : nopace A→B Δdraw +2,88 ms, record 67 % (dégradant) ; pipecache A1→B1 Δdraw −1,48 ms, record 104 % (porte le gain).
