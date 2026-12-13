# FINISHGATE-MECHANISM — pourquoi B perd (analyse, aucun run)

BA `fair-session-finishgate-fix-0038` : A=`frames-hist-2332`, B=`finishgate-fix-0038`, scène comparable. Le `Finish` de chunk supprimé est repoussé en fin d'image et amplifié.

| Fenêtre marche | A | B | Δ |
|---|---:|---:|---:|
| `gap` moyen/p99 ms | 39,63/66,85 | 43,69/69,65 | +4,06/+2,79 |
| `draw` ms (`record`) | 24,91 (17,84) | 18,31 (11,05) | −6,60 |
| résidu `gap−draw` ms | 14,72 | 25,38 | +10,66 |
| `draw→submit` ms | 1,64 | 6,43 | +4,80 |
| `flip_wait` ms | 4,50 | 9,61 | +5,11 |
| submits estimés | 10 814 | 4 012 | −6 802 |
| chunks >20 ms | 13,2 % | 31,6 % | ↑ |

Un seul `Finish`+`Submit` par trame se concentre après le dernier draw : +9,9 ms contre −6,6 ms gagnés. B soumet plus de draws/image ; pente temps ≈0 à draws contrôlés : coût par image, pas saturation progressive. Aucun compteur `finishgate` logué : inférence par segments.

**Borne.** `Finish` tous les N=2, puis 4 chunks, ou si `draw→submit` >3 ms. Critère : Δgap<0, `flip_wait`≤A, spikes ↓.
