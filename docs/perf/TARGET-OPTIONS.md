# TARGET-OPTIONS — cible de rechange (analyse, aucun run)

**Décision de Maxime (13/12, matin) : la cible officielle devient `% ≥3 vb ≤ 20 %` à charge appariée, sur 2 sessions valides, sans aucun changement d'image. Le jalon « ≤5 % » est abandonné (hors périmètre) ; `smallcull` et tout retrait de draws sont exclus ; `frustumcull` est reporté (inutile pour cette cible). Plus d'option « retrait visuel ».** (Critères : `JALON-CRITERIA.md`.)

Recalculé sur `frames.bin` GFRM1 (fenêtre marche `ly-`, vb estimé, apparié
±10 % draws). `pipecache` et `mirror-lite` ne sont jamais mesurés ensemble ;
seul `mirror-lite` est prouvé (`PIPECACHE-REVISED` : `pipecache` à refaire).

| Bras | ≥3 vb | ≥4 vb | max/p99 | >50 ms/min |
|---|---|---|---|---|
| pipecache A→B | 53,0→36,5 % brut ; **révisé poolé** adj@1000 30,2→33,4 % (Δ +3,2 ≥20 s ; −1,9 [−4,5 ; +0,7] mi-fenêtre) ; apparié −9,2 pts, couv. 49 % | 0,9→2,2 % adj. | 581→198 poolé (pic A1 ; « 180 » = B1 seul) / 77→66 ms | 125→70–179 |
| mirror-lite A→B | 36,3→31,0 % brut ; 26,0→12,7 % apparié | 3,0→4,7 % ; 2,6→2,6 % app. | 177→156 / 88→83 ms | 108–126→198–231 |

Δgap : pipecache **nul en poolé** (−0,25 ms [−1,27 ; +0,79], à refaire ; l'ancien −1,83 ms ne tient que B2 exclue) ; mirror-lite −1,95 ms (ratio 0,46).
Cumul prouvé = `mirror-lite` seul (gap −1,95 ms) ; les anciens −2,5 à −4 ms et −6,3 ms (qui comptaient `pipecache`) sont **non acquis**. Spikes
inchangés. ≤5 % exige 11,6 ms de gap @1000 : coût seul clos.

| Cible | Joueur | Acquis ? | En plus |
|---|---|---|---|
| (a) 0 >50 ms / 2×60 s | Plus de gros à-coups | Non : 70–230/min | Présentation/variance ; queue 62–539 ms |
| (b) ≥3 vb ≤20 % @1000 | 4/5 images ≥30 fps | **Cible officielle (décidée 13/12, matin)** ; déjà tenue (12,7 %) | Verrouiller 2 sessions valides, image identique |
| (c) 95 % ≤33,4 ms, ≤1 spike/min | Quasi-30 fps partout | Non : 5–19 % ≤33,4 ms | (a) + ~20 ms : visuel/refonte |

(b) déjà atteinte : la vendre comme nouvelle serait trompeur.

**Décidé (Maxime, 13/12 matin) :** « ≥3 vb ≤20 % @1000 draws/image (IC95 inclus),
deux sessions valides 2×60 s marche+conduite, ≥300 images/manche,
`DEVICE_LOST=0`, image identique (aucun levier visuel). Le ≤5 % est abandonné (11,6 ms requis
vs −1,95 ms prouvé, `mirror-lite` seul ; −2,5 à −4 ms comptaient `pipecache`, non acquis). Cible déjà tenue par `mirror-lite` seul
(12,7 % apparié) ; reste le verrouillage sur 2 sessions. »
