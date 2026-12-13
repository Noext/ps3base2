# VERDICT-VB — deux chiffres vb en tête de verdict

Chaque verdict Xbox (`xbox-vb-dist.py`, `xbox-spike-verdict.py`,
`xbox-mechanism-verdict.py`, `xbox-abba-report.py`,
`xbox-session-verdict.sh`) commence par :

```
vb : ≥3 vb A=x% (k/n) vs B=y% (k/n) — Δ=… pts IC95 […] [source=…]
vb : ≥4 vb A=… vs B=… — Δ=… pts IC95 […]
verdict : … — objectif final ≥3 vb ≈ 0 ; jalon 0 ≥4 vb, jamais présenté comme objectif atteint
```

Fenêtre marche `ly-` +5,2→+62,2 s (span sinon), Δ=B−A pts, IC95 Newcombe.
Sources : GVBS1/log `vb=` exacts, sinon `round(gap/16,67 ms)` estimé
(`source=estimée`). Δ refusé si sources ≠ ou n poolé <100/bras.
JSON : `vb_lines`/`vb` ; markdown : mêmes chiffres.
