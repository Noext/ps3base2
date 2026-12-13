# SPIKE-TEMPORAL — rafales événementielles, pas de grille (analyse, aucun run)

Copies `frames.bin`, session `20261213-0016-pipecache-abba`, fenêtre fair
A1/B1/B2, lente = `gap ≥50 ms`. Suit `SLOW-FRAME-SIGNATURE.md` (`fe025be7`).

## Rafales et position dans les 57 s

| bras | lentes | rafales | long. moy. (méd., max) | ≥2 | inter-rafale méd. |
|---|---|---|---|---|---|
| A1 | 119/1324 (9,0 %) | 96 | 1,24 (1, 3) | 21 | 5 imgs / 0,27 s |
| B1 | 66/1372 (4,8 %) | 59 | 1,12 (1, 2) | 7 | 11 imgs / 0,49 s |
| B2 | 170/1419 (12,0 %) | 73 | 2,33 (1, 24) | 26 (3× ≥10) | 7 imgs / 0,34 s |

Taux par tiers (0-19 / 19-38 / 38-57 s) : A1 6,4/14,3/6,5 % ;
B1 5,6/2,3/6,7 % ; B2 5,5/1,9/33,4 % (effondrement 45-57 s déjà noté).

## Périodicité ? Non

Autocorrélation (lag 1…30) : A1 pic +0,24 à lag 5 (~215 ms) puis
plateau ~+0,1 ; B1 ≤+0,10 (nul shuffle p95 = 0,094) ; B2 +0,51→+0,31,
décroissance portée par le bloc tardif. Après détrendage (moyenne
glissante 61/121) : |r| ≤0,13 partout, lag 5 A1 → +0,05. FFT sans pic
stable. Phases mod 60 flips et mod 5 000 draws uniformes ; mod 400
draws non reproductible entre définitions de cumul (aliasing à
~2,6 chunks/frame : aucune image n'évite un boundary). Le pic
`gap mod 16,68 ms` quantifie `gap` lui-même, rapides comprises.

## Conclusion

**Événementielle.** Époques chaudes/froides à l'échelle seconde,
rafales fidèles au taux instantané, aucune grille (16,68/33,4 ms,
60 flips, 400/5 000 draws) ne survit au détrendage. Reste le résidu
intra-épisode : **mesurer ensuite** l'appariement A/B par image
(`PAIRED-SLOWFRAMES.md`) avec `framebudget` (`wait/submit/top1`),
**stratifié par époque chaude** — `frames.bin` ne nomme pas ce poste.
