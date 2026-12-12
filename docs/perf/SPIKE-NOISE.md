# SPIKE-NOISE — bruit `spikes/min`, p99

`sessions/` AA même source ; A = exe `c36ba73b`. ≥50 ms :
somme `>50ms`/bloc (walk, `xbox_ab_crosscheck`). **p99/image
= n/a** (sans `frames.bin`) : bloc-60 = moyenne (p99 gap réel :
77,0 ms).

| Manche | Img·dur. | ≥50ms (%) | spk/min | fps | p99-bloc |
|---|---|---:|---:|---:|---:|
| 2228 A/B | 1320/1440·57s | 54/49 (4,1/3,4%) | 57/52 | 23,2/25,3 | 44,6/46,1 |
| 2312 A/B | 1440/1320·56s | 90/98 (6,3/7,4%) | 96/105 | 25,7/23,5 | 47,1/50,2 |
| 2333 A | 1440·56s | 43 (3,0%) | 46 | 25,6 | 43,9 |
| 2052 A | 1200·57s | 186 (15,5%) | 196 | 21,1 | 48,0 |

AA (n=4) : spk/min 52–105 (CV35%) ; fps 23–26 (CV5%) ;
p99-bloc 45–50 (CV5%). Même exe, 4 boots A : 46–196/min
(2052-A lent) ; Poisson σ6–15/min ≪ observé ; intra 2052-A :
137→255/min entre moitiés.

**Seuil 95% (log), apparié AA.** 1 session : ÷1,28 (−22%) ;
2 sessions : ÷1,19 (−16%). Non apparié : ÷2,7/÷2,0. n=2–4
(t ×3–6) : ordre de grandeur. `finishgate`/cumul seuls au-dessus.

**Rejetée** : spk/min (CV35–69%) ≪ fps (CV5–9%) — bascule
vblank 33,4/50,0 ms. Trancher : ABBA×2, kill-switch, vrai p99.
