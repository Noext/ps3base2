# TARGET-OPTIONS — cible de rechange (analyse, aucun run)

Recalculé sur `frames.bin` GFRM1 (fenêtre marche `ly-`, vb estimé, apparié
±10 % draws). Les deux acquis ne sont jamais mesurés ensemble.

| Bras | ≥3 vb | ≥4 vb | max/p99 | >50 ms/min |
|---|---|---|---|---|
| pipecache A→B | 53,0→36,5 % brut ; 32,0→27,6 % adj@1000 | 3,1→2,5 % | 581→180 / 77→66 ms | 125→70–179 |
| mirror-lite A→B | 36,3→31,0 % brut ; 26,0→12,7 % apparié | 3,0→4,7 % ; 2,6→2,6 % app. | 177→156 / 88→83 ms | 108–126→198–231 |

<prose>Δgap : pipecache −1,83 ms ; mirror-lite −0,7 à −2,0 ms (ratio 0,46).
Cumul gap réaliste −2,5 à −4 ms, pas −6,3 ms (cumul de draw). Spikes
inchangés. ≤5 % exige 11,6 ms de gap @1000 : coût seul clos.</prose>

| Cible | Joueur | Acquis ? | En plus |
|---|---|---|---|
| (a) 0 >50 ms / 2×60 s | Plus de gros à-coups | Non : 70–230/min | Présentation/variance ; queue 62–539 ms |
| (b) ≥3 vb ≤20 % @1000 | 4/5 images ≥30 fps | **Oui déjà** (12,7 %) | Verrouiller 2×60 s |
| (c) 95 % ≤33,4 ms, ≤1 spike/min | Quasi-30 fps partout | Non : 5–19 % ≤33,4 ms | (a) + ~20 ms : visuel/refonte |

(b) déjà atteinte : la vendre comme nouvelle serait trompeur.

**À soumettre à Maxime** : « ≥3 vb ≤20 % @1000 draws/image (IC95 inclus),
deux sessions 2×60 s marche+conduite, ≥300 images/manche,
`DEVICE_LOST=0`, pixel identique. Le ≤5 % est abandonné (11,6 ms requis
vs −2,5 à −4 ms prouvés). Cible déjà tenue par `mirror-lite` seul
(12,7 % apparié), soumise pour verrouillage. »
