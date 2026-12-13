# PAIRED-SLOWFRAMES — attribuer le résidu des images lentes (1/2)

`scripts/xbox-paired-slowframes.py DIR_A DIR_B [--json]` (fenêtre `ly-`, lente = `total_ms`/`gap >50 ms`). Appariement glouton 1-1 : |Δtotal| ≤5 ms, `draws` ±10 % ; Δ moyen + IC95 bootstrap par poste (`draw_ms`, `wait_ms`, `submit_ms`, `top1_ms`, `vb` ; repli `gap`/`draw`+résidu, `wait` non attribuable, sans `framebudget`).

Pourquoi `total` ? À charge totale égale, le poste qui bouge porte le Δ — sans biais de charge (un bras plus chargé gonflerait tout). `frames.bin` ne dit que `gap−draw` (+11…+21 ms) ; ici `wait`/`submit`/`top1` trancheront en session.
