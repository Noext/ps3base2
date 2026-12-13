# VERDICTS-STRATIFIED — leviers draw/record (analyse, aucun run)

Méthode : fenêtre 20 s `[t_inj+5,20 ; +25,20]` (`DETERMINISTIC-WINDOW`),
vb estimé `round(gap/16,667)` (aucun GVBS1 apparié), ms/draw = µs/draw ÷1000
(`xbox-drawcost`/`xbox-record-delta` sur fenêtre complète en appui).
Apparié = `draws` médiane commune ±10 % (`xbox-vb-dist --match-draws 10`).

| Levier | Fenêtre 20 s %≥3 vb A→B | Fenêtre 20 s %≥4 vb A→B | Apparié 20 s %≥3 (couv.) | gap/draw µs/draw 20 s A→B | Classe |
|---|---|---|---|---|---|
| pipecache (ABBA) | 35,1→20,9 | 2,1→2,4 | 27,3→16,5 (62/85 %) | 41,1→38,9 ms ; 25,4→24,2 ms ; 24,8→25,2 | **tient** |
| unifone (BA) | 21,9→36,6 | 2,3→1,6 | 18,2→34,3 (64/88 %) | 39,1→40,5 ms ; 25,7→23,7 ms ; 25,5→24,5 | **non concluant** |
| finishgate (BA) | 47,0→39,2 | 3,8→3,3 | 39,8→32,9 (75/85 %) | 42,7→41,0 ms ; 24,5→17,0 ms ; 24,5→17,8 | **change** |
| nopace (BA) | 48,0→35,8 | 2,7→1,6 | 40,5→29,4 (50/88 %) | 42,1→40,4 ms ; 24,7→23,1 ms ; 24,6→24,6 | **change** |

Contrôle de charge 20 s (draws/img A→B) : pipecache 1018→960, unifone
1010→970, finishgate 1003→958, nopace 1005→938 — charges convergentes,
l'écart tardif (≥20 s) disparaît.

- **pipecache — tient.** Gain ≥3 vb en fenêtre complète (−16,5 pts),
  apparié (−9,2 pts [−12,7 ; −5,6]) et 20 s (−10,8 pts apparié). Mécanisme
  = nombre de draws (−99/img), coût/draw inchangé ; Δrecord porte 85 %.
  Reste : deux-boots `loaded>0` exigé.
- **unifone — non concluant.** Couverture appariée fenêtre complète
  34,6 % (bras A) → non concluant ; en 20 s l'écart ≥3 vb persiste
  (+16,1 pts apparié) mais ≥4 vb s'inverse et Δdraw inclut 0. À retester
  (P1, ABBA) : la stratification ne le blanchit pas.
- **finishgate — change.** Rejet plein-fenêtre (Δgap +4,06 ms, spikes
  +81 %) ne survit pas à 20 s : ≥3 vb baisse, Δgap −1,7 ms, draw
  −7,5 ms. Mais buckets absents (0 ligne `finishgate-mech`) : mécanisme
  non prouvé. P2 uniquement après rebuild vérifiant les buckets.
- **nopace — change.** Rejet plein-fenêtre (+37,1 pts ≥3 vb) s'inverse
  sur 20 s (−11,1 pts apparié, seuil 50 % pile) : l'effet porté par la
  divergence tardive des charges (976→1252 draws/img). Le rejet
  « grille pas la cause » ne tient plus ; à rejuger en ABBA.

**Conclusions.** Écartés définitivement : aucun des quatre par cette
méthode. Restent à tester : unifone P1 puis finishgate P2 (rebuild
buckets) ; nopace à rejuger si ABBA ; pipecache confirmé, reste
l'épreuve deux-boots. Sources vb estimées sur les quatre sessions.
