# STOREFAST2-RESULT — `storefast2-2045` : REJETÉ

Run `run-1797185809346376931-374516` (#266), `gta_walk` 480 s, `device_lost=0`, monde rendu (8,03 M de draws, `grove-start.log` présent), **pas de gel** : le compteur de flips est continu (97–99 flips par 5 s en fin de run, `vblanks/flip=3,09`). Le gel de `storefast-1810` est bien corrigé — mais la cadence régresse, en médiane **et** en pics : **REJETÉ**.

Méthode imposée : intervalles entre `wgpu: submit(frame): enter`, 180 dernières secondes. Le run n'a que 284 s de soumissions : fenêtre = les 180 dernières de ces 284 s.

| Build | n | fps | p50 | p95 | p99 | ≤33,4 ms | ≥50 ms/min | ≥60 ms/min | max |
|---|---|---|---|---|---|---|---|---|---|
| `storefast2-2045` | 3 561 | **19,8** | **49,9** | 58,5 | 70,2 | **0 %** | **587** | **41** | 129 |
| base `lwmux-wake1` | — | — | 42,6 | — | — | — | 48 | 11 | — |
| `opt3b-2200` | — | — | 39,1 | — | — | — | 21 | 11 | — |

Métriques forge du même run (série `flips`, indicative) : fps 19,12, p50 46,8, n=8 538. `rsvfast` : `hits=10 731 163 320`, `slow=586 117 449`, `mark_cas_fail=12 228`, `bytes=65,87 Go` — les 12 228 échecs de CAS sont normaux.

**Ce que ça ferme.** Toute la **famille chemin mémoire rapide** : `storefast-1810` (gel), `storefast2-2045` (régression). `stackos-2500` (O3+mémoire) et `stack3-2700` (O3+GPR+mémoire) sont **condamnées par construction** : elles embarquent ce chemin clos et ne doivent **jamais** être soumises.
