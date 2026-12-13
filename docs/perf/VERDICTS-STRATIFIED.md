# VERDICTS-STRATIFIED — leviers draw/record (analyse, aucun run)

Fenêtre 20 s `[t_inj+5,20 ; +25,20]`, vb estimé `round(gap/16,667)`
(aucun GVBS1), apparié `draws` médiane ±10 %, µs/draw ÷1000 = ms/draw.
Fenêtre complète en appui (`xbox-vb-dist/record-delta/drawcost`).

| Levier | %≥3 vb 20 s A→B | %≥4 vb 20 s A→B | Apparié %≥3 (couv.) | gap ; draw ; µs/draw A→B | Classe |
|---|---|---|---|---|---|
| pipecache | 35,1→20,9 | 2,1→2,4 | 27,3→16,5 (62/85 %) | 41,1→38,9 ; 25,4→24,2 ; 24,8→25,2 ms | **tient** |
| unifone | 21,9→36,6 | 2,3→1,6 | 18,2→34,3 (64/88 %) | 39,1→40,5 ; 25,7→23,7 ; 25,5→24,5 ms | **non concluant** |
| finishgate | 47,0→39,2 | 3,8→3,3 | 39,8→32,9 (75/85 %) | 42,7→41,0 ; 24,5→17,0 ; 24,5→17,8 ms | **change** |
| nopace | 48,0→35,8 | 2,7→1,6 | 40,5→29,4 (50/88 %) | 42,1→40,4 ; 24,7→23,1 ; 24,6→24,6 ms | **change** |

Charges 20 s (draws/img A→B) : 1018→960, 1010→970, 1003→958, 1005→938.

- **pipecache tient** : −16,5 pts plein-fenêtre, −9,2 apparié
  [−12,7 ; −5,6], −10,8 apparié 20 s ; mécanisme = moins de draws,
  coût/draw inchangé, Δrecord 85 %. Reste deux-boots `loaded>0`.
- **unifone non concluant** : couverture appariée pleine 34,6 % ;
  20 s garde l'écart ≥3 (+16,1) mais ≥4 s'inverse, Δdraw inclut 0.
  P1 ABBA inchangé : stratification ne blanchit pas.
- **finishgate change** : rejet plein-fenêtre (+4,06 ms, spikes +81 %)
  s'effondre à 20 s (≥3 vb ↓, draw −7,5 ms) ; buckets toujours absents
  (0 ligne) → P2 seulement après rebuild vérifiant les buckets.
- **nopace change** : +37,1 pts plein-fenêtre → −11,1 apparié 20 s
  (couverture 50 % pile) ; effet porté par la charge tardive
  976→1252 draws/img. Rejet à rejuger en ABBA.

Aucun écarté définitivement. À tester : unifone P1, finishgate P2
(rebuild), nopace en ABBA ; pipecache confirmé hors deux-boots.
