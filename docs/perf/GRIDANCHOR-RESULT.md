# GRIDANCHOR-RESULT — grille déjà précise ; resyncs = stalls

Session 02:24–02:31, A=`frames-hist-2332`, B=`gridanchor-hist-0025`,
verdict session `rejete`, crosscheck `neutre`. `xbox-grid-report.py` :
**INVALIDE** (`k_resync` 1 316/4 740 ticks = 27,8 %). `frames.bin`
sans `nb_vb` (GVBS1 absent) : pas de distribution des vblank.

| Fenêtres | `err_us` p50 | p95 | `k_resync` | Lecture |
|---|---|---|---|---|
| Normales | ≈300 µs | ≈800 µs | 0 | grille précise à <1 ms |
| Bouquets (w1, w5, w9, w12…) | 27–40 ms | — | 60/fenêtre | stall : ≈1 s de ticks en retard |

La grille est déjà précise en régime normal : `gridanchor` corrige
un problème qui n'existe pas. Les bouquets coïncident avec les
stalls, pas avec un régime permanent.

## Pourquoi invalide ; pour refaire

`k_resync` >10 % : pendant les bouquets, la grille mesurée n'existe
plus ; sans `nb_vb`, ≥4 vb est non mesurable. Refaire : 1) GVBS1
apparié dans `frames.bin` ; 2) exclure les fenêtres de stall du
calcul de `k_resync` ; 3) verdict seulement si ≤10 % hors stalls.

## Conclusion

`gridanchor` **écarté** : la cause n'est pas la précision du tick.
Suites : réveil FIFO (`fifoprio`), swapchain (`presentmode`),
déscheduling du thread (`fifoprobe`). Voir `WAIT-ROADMAP.md`.
