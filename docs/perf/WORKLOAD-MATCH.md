# WORKLOAD-MATCH — `% ≥3 vb` à charge appariée (aucun run)

`REGIMES.md@0bde05a6` : à DLL égale, le régime tardif (≥20 s) sépare
`draws/image` ≈999 (bas, 24–27 % ≥3 vb) de ≈1154 (haut, 57–59 %), plus
≈3,5 ms de résiduel `gap−draw` à charge égale ; aucun compteur log ne
sépare. Le seuil 3 vb (41,67 ms) tombe entre les médianes (≈38 vs
≈43 ms) : +15 % de draws bascule le régime sans levier. Comparer
`% ≥3 vb` sans appariement mesure la scène, pas le levier.

**Règle.** Verdict `% ≥3 vb` seulement sur paires (chunks 5 s ou
images) à `draws/image` ±10 %, avec contrôle tardif (≥20 s) en plus de
la fenêtre — `finishgate` : +7 % en fenêtre, +14 % tardif. Couverture
appariée <50 % d'un bras ⇒ refus. Bras à >10 % de charge : suspect.

**Route.** La marche `ly-` ne reproduit pas la même scène après 20 s
(bascule dès 15–25 s). Il faut une route courte déterministe, ou une
fenêtre réduite appariée ; déclarer `ly-` ne suffit pas.

**Recommandation.** Verdict sur paires 5 s `--match-draws 10`
restreintes à [5 s ; 25 s] de `ly-`, couverture ≥50 %, garde-fous ABBA
(|A1−A2| ≤5 pts) ; fenêtre entière et tardif en information,
`draws/image` (fenêtre + tardif) en tête de tout verdict vb.

| Verdict rendu | % ≥3 vb A→B (Δ) | draws/img A / B (fenêtre) | Δ charge fenêtre / tardif | Statut charge appariée |
|---|---|---|---|---|
| `pipecache-disk-2350` ABBA, prouvé (A1-B1) | 46,2 %→40,7 % (−5,5) | 1086 / 1064 | −2,0 % / +1,9 % | **Tenu** (paire propre ; poolé avec B2 divergente −13,8 % : ne pas citer) |
| `nopace-hist-0124` BA, rejeté | 24,2 %→61,3 % (+37,1) | 987 / 1134 | +14,9 % / +28,4 % | **Suspect — refaire apparié** (`waits=0` prouvé, ampleur non attribuable) |
| `unifone-hist-2332` BA, dégradation/nul | 26,7 %→41,3 % (+14,6) | 1004 / 1037 | +3,3 % / +7,3 % | **Charge OK** (ABBA P1 reste dû pour biais d'ordre) |
| `finishgate-fix-0038` BA, rejetée | 24,3 %→64,9 % (+40,6) | 1016 / 1087 | +7,0 % / +14,1 % | **Suspect tardif — refaire apparié** |
| `pollless-2120` BA, rejeté (perte) | — (pas de `frames.bin`) | log 1049 / 1296 | +23,6 % / n/a | **Suspect — refaire** (apparié existant : couverture 35 % <50 %, refus) |
| `pollless-1927` BA, indécis/invalide | — (apparié fps +6,64 %) | log 1291 / 1088 | −15,7 % / n/a | **Suspect — refaire ABBA** (déjà invalide) |
| `gridanchor-hist-0025` BA, écarté | 58,8 %→55,2 % (−3,6, neutre) | 1116 / 1123 | +0,7 % / +0,8 % | **Charge OK**, verdict inchangé (invalide `k_resync`) |
| `framebudget-hist-0117` BA, sonde | 57,4 %→56,0 % (indéterminée) | 1074 / 981 | −8,7 % / −15,8 % | **Suspect tardif** (sonde seule, aucun verdict levier) |
| `bindlayout-clean-1435` BA, neutre | — (apparié fps −0,49 %) | log 1072 / 1145 | +6,8 % / n/a | **Charge OK en fenêtre** (tardif non vérifiable) |
| `chunk800`/`interleave` BA, rejetés | 3 vb 13 %→57 % (chunk800) | n/a (logs écrasés) | n/a | **Non vérifiable — refaire si verdict voulu** |

Fenêtre `ly-` +5,2→+62,2 s, GFRM1 `draws` par image (recalcul
`frames.bin` archivés, 13/12) ; tardif = ≥20 s dans la fenêtre ;
`log` = compteurs `draws/flip` faute de `frames.bin`.
