# Mirror dans les journaux (analyse, aucun run)

Fenêtre `ly-` +5,2→+62,2 s, 19 manches archivées. `drawprof2` cumul boot tronqué ; taux = Δ(cumul×N)/ΔN. `before`=`_rd_t0→t1`, `mirror`=`wgpu::draw` (`MIRROR-COST@c143c8c7`).

| Manche | draws/img | bef. µs/dr | mir. µs/dr | mir. ms/img | record ms/img |
|---|---|---|---|---|---|
| pool A (n=7) | 1074 | 8,0 | 13,9 | 14,9 | 18,6 |
| pool B (n=9) | 1064 | 8,0 | 14,7 | 15,2 | 18,5 |
| min–max* | 935–1184 | 6,1–9,3 | 13,1–21,5 | 13,7–21,1 | 17,0–23,1 |
| finishgate B | 1087 | 8,0 | 6,9 | 7,5 | 11,2 |
| framebudget B | 981 | 9,3 | 21,5 | 21,1 | 23,1 |

\*hors finishgate B.

**Stabilité.** `before` quasi-constant (méd. 8,0). `mirror` méd. 14,3 µs/dr ±1 (quantification), sauf 2 pertes confirmées ci-dessus. Aucun lien aux draws/img (r=−0,41) ; r=0,85 avec `record`.

**Vs `record` 17,7 ms.** `mirror`×draws ≈15,3 ms/img =82 % du `record` mesuré (18,9) ; résidu ≈3,3 ms = `phase[6]` hors `wgpu::draw`. `(before+mirror)` ≈23,7 ms (128 %) : `before` est hors `record`.

**Allègements.** `mirror2` (`PS3BASE_UNIFORM_REUSE=0`) : −0,84 µs/dr banc, draw −0,64 systématique, bind non prouvé. `mirror-lite` `5a750c03` (`PS3BASE_WGPU_DRAW_PROBES`) : 8,4–9,2 µs/dr Harbor, jamais mesuré Xbox.
