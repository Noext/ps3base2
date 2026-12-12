# PROBE-RUN-COMPARE — sonde 17:56 vs A/B 17:15

Sonde `frames-timeline-1641` ; réf. A=`c36ba73b` (draw 22,0), B=bindlayout-clean.
Marche alignée `ly-` : sonde 92,6–148,6 s, A 94,1–150,1 s.

| | sonde | A | B |
|---|---:|---:|---:|
| gap méd./≤33,4/≥50 ms | 46,1/2,4%/25,1% | 39,8/—/2,8% | ~39,9/—/2,7% |
| draw (`record`/`bind`/`vert.`) | 27,6 (20,0/3,9/2,0) | 22,0 (15,5/3,2/1,8) | 22,5 (14,1/3,3/3,7) |
| draws/flip ; tex.live ; uploads ; vb | 1184 ; 321 ; ~370 ; 2,80 | 1072 ; 310 ; ~80 ; 2,38 | ~1091 ; 310 ; ~95 ; 2,38 |

`appels/trame`=0 en régime ; `stream`/`vdec` absents. Captures : même
zone/minimap/$350 (07:06→08:06 vs 07:11→08:11). A mobile (DRAW ~800) ;
sonde collée au mur dès t30 (DRAW 907→2035), puis conduite `cross+lx-`
sans réf. A/B (uploads Σ504, tex. 723–762).

(a) **Log** : sentinelle ⇒ `SLOW_FRAME_MS=33` (vs 50) : 1183 lignes/190 Ko,
thread FIFO, `fflush`×2/ligne. Émis au `present`, hors `draw_ticks` :
gonfle gap/≥50, pas le draw.

(b) **Monde** : draws/flip +10 %, uploads ×4,6, `bind` +0,7 ms ;
vertices/draw = 85,8 des deux côtés. Plus de draws, pas plus de géométrie.

(c) **Timestamps** : 2×`steady_clock`/draw hors `draw_ticks`, ≤0,5 ms
plausible ≪ +3,0 ms de `record`/draw.

Écart draw +5,6 ms = draws (+2,2) + `record`/draw +15 % (+3,0 : monde/
contention) + timestamps ≤0,5. Gap +6,3 suit le draw (draw-bound 94 %).

**Refaire avec `SLOW_FRAME_MS=0`** (correctif en `uwp_entry` non committé).
17:56 utilisable en structure, pas en absolu ; aucun facteur constant
(ratios 1,24/1,16 sur mondes différents). Référence : A.
