# STACK3-EXPECTED — `pipecache`+`mirror-lite` = −6,3 ms (analyse, 0 run)

À charge 1000, base ≥3 vb ≈ 33 %. Sensibilité `MIRROR-LITE-VB` : 3,3 pts/ms brut, ~3,0 apparié (−13,3 pts / −4,37 ms). Pile : −6,3×3,3 ≈ **−21 pts** → **≈12 %** (fourchette appariée ~3-13), **+7 pts au-dessus** du jalon 5 %. `VB-SAVING-SIM` : ≤5 % exige k=9,0-15,6 ms ; k=6,3 insuffisant.

Validation : Δdraw ≈−6,3 ms IC95 excluant 0, ≥3 vb apparié −20/-30 pts, ≥4 vb neutre. Invalidation : Δdraw >−4 ms, ou vb stagnant (Δ≥−3 pts) malgré Δdraw correct.

| Pile | Δdraw | ≥3 vb @1000 | ≥4 vb |
|---|---:|---:|:---|
| Additive | −6,3 IC<0 | ~12 % (−21) | neutre |
| Sous-additive | >−4 | >20 % | — |
| vb stagnant | −6,3 | ~33 % | — |

**Frustumcull** au-dessus (`FRUSTUM-CEILING`, ~0,12 ms/pt −0,2 test) :

| `skipped` | net | cumul | ≥3 vb est. | ≤5 % |
|---:|---:|---:|---:|:---|
| 10 % | ~1,0 | ~7,3 | ~9 % | non |
| 20 % | ~2,3 | ~8,6 | ~5 % | limite |
| 30 % | ~3,5 | ~9,8 | ≤5 % | oui (bas) |

Bascule ~25 % net. Réserve `FRUSTUM-CEILING` : hors-champ plausible 5-15 % → cumul ≤8,2 ms <9.
