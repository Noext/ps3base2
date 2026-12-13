# POWER — mesurable en 16 min (analyse, aucun run)

MDE80 = 2,80·SE (α=5 %, puiss. 80 %) ; conclure = IC95 excluant 0.
Bruit : `gap` SE 0,47–0,71 ms (`GAP-VS-DRAW`) → MDE80 ABBA ≈1,5 ms.
`≥3 vb` : σ manche 6,8 pts, seuil ABBA 4,3 pts. ABBA annule l'effet
session, pas la dérive de manche (aucun `ORDER-BIAS` : ABBA, jamais BA).

| Cible | n/bras MDE80 | Sessions ABBA |
|---|---:|---:|
| Δgap 1,0 ms | ~5 000 img | ~2 |
| Δgap 0,5 ms | ~21 000 img | ~9 |
| Δgap 0,2 ms | ~132 000 img | ~56 |
| Δgap 0,1 ms | ~530 000 img | ~225 |
| Δ≥3 vb 10 pts | ~330 img / 7 manches | ~1 / ~4 |
| Δ≥3 vb 5 pts | ~1 300 img / 29 manches | ~0,5 / ~15 |
| Δ≥3 vb 2 pts | ~8 200 img / 181 manches | ~3,5 / ~91 |

`≥3 vb` : binomial image flatteur ; σ=6,8/manche domine.

**Leviers.** `winlite` 0,15–0,4 ms gap : 16–114 sessions, indétectable
en Δdraw (MDE80 ≈1,3 ms). `pipepre` ≤0,12 ms : ~180 sessions.
`mirrorpipepre` : seul mirror-lite (−1,95 ms) est dans la portée.
Aucun mesurable en 16 min ; IC incluant 0 = sans info, jamais « nul ».

**Règle.** Sous **1 ms de gap** (<5 pts) : ne pas lancer ; documenter
estimation/source/risque, levier sans claim. Valider par compteurs
(`atomics_saved>0`, μs/draw) ou banc, jamais par verdict gap/vb.
