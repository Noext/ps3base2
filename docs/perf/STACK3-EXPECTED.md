# STACK3-EXPECTED — prédiction pile `spikestack3` (analyse, aucun run)

Base : `pipecache` −1,83 + `mirror-lite` −4,37 ≈ **−6,3 ms**. À charge 1000, base ≥3 vb ≈ 33 %.

**Sensibilité** (`MIRROR-LITE-VB`) : 3,3 pts/ms brut ; apparié −13,3 pts pour −4,37 ms ≈ 3,0 pts/ms. Prédiction pile : −6,3 × 3,3 ≈ **−21 pts** (apparié attendu −20 à −30).

**À charge 1000** : 33 − 21 ≈ **12 %** (fourchette appariée ~3–13 %), soit **+7 pts au-dessus du jalon 5 %**. `VB-SAVING-SIM` confirme : k = 6,3 < seuil ≤5 % (9,0 ms plancher) → jalon **non atteint** par la pile seule.

**Validation (additivité)** : Δdraw ≈ −6,3 ms, IC95 excluant 0 ; ≥3 vb apparié −20 à −30 pts ; ≥4 vb non dégradé (IC inclut 0).

**Invalidation** : Δdraw > −4 ms (sous-additivité), ou vb stagnant (Δ ≥ −3 pts) malgré Δdraw correct.

| Cas | Δdraw (ms) | ≥3 vb @1000 | ≥4 vb | Verdict pile |
|---|---:|---:|:---|:---|
| Pile additive | ≈ −6,3, IC exclut 0 | ≈ 12 % (−21 pts) | neutre | Validée ; jalon non |
| Sous-additive | > −4 | > 20 % | — | Invalidée |
| vb stagnant | ≈ −6,3 | ≈ 33 % (Δ ≥ −3) | — | Invalidée (découplage) |

**`frustumcull` par-dessus** (loi ~0,12 ms/pt, coût test ~0,2 ms ; `FRUSTUM-CEILING`) :

| `skipped` | net (ms) | cumul (ms) | ≥3 vb @1000 est. | ≤5 % ? |
|---:|---:|---:|---:|:---|
| 10 % | ~1,0 | ~7,3 | ~9 % | non |
| 20 % | ~2,3 | ~8,6 | ~5 % | limite (< 9) |
| 30 % | ~3,5 | ~9,8 | ≤ 5 % | oui (bas du besoin) |

Seuil de bascule ≈ 25 % net. Réserve : part hors-champ plausible 5–15 % (`FRUSTUM-CEILING`) → cumul ≤ 8,2 ms < 9, jalon probable non atteint sans `skipped ≥ 25 %` mesuré.
