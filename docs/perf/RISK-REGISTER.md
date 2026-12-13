# Registre de risques — suite perf

| # | Risque | Prob. | Impact | Parade | Signal |
|---|---|---|---|---|---|
| 1 | Mirror-lite ne transfère pas (RADV ≠ Xbox) | Élevée | Gain nul | Isolation kill-switch, puis ringmap/frustumcull | Δ µs/draw Xbox ≈ 0 |
| 2 | Frustumcull inopérant | Moyenne-élevée | Jalon hors d'atteinte | Abandon du levier | skipped/tested < 10 % |
| 3 | Frustumcull fautif (pixel divergent) | Moyenne | Rendu faux | OFF par défaut, preuve 200 images avant activation | ≥ 1 pixel divergent |
| 4 | Ringmap corrompt (dé-map manquant) | Moyenne | Corruption | Invariant writes = mapped + fallback, vérifié au pixel | writes ≠ mapped + fallback |
| 5 | Sessions perdues (nav, crash, shell, équité) | Élevée sans garde | Mesures nulles | Nav robuste, détaché, équité corrigée | Log tronqué, bras manquant |
| 6 | Charge non contrôlée | Moyenne | Comparaison fausse | Ajustement @1000 + bande | Charge hors bande |
| 7 | Journal tronqué, tour mal appliqué | Moyenne | Verdict faux | Garde append-only, règle 300 s | Trou au journal, tour < 300 s |
