# USLEEP-COUNT — 230 sommeils de 130 µs par image, pas 2,4

**Méthode.** Lignes `usleep caller lr 0x00057268 us 130`, échantillon 1/500, facteur vérifié
(80 lignes = 40 000 appels `usleepprof`). Fenêtre bornée par les `submit(frame): enter`. Le site
ne tourne que sur `RenderQueue` (`0x1000008`).

| journal | im/s | appels/s | /image | demandé ms/image |
|---|---:|---:|---:|---:|
| hp-270 | 26,87 | 6 320 | 235 | 30,6 |
| ff | 26,92 | 6 110 | 227 | 29,5 |
| rf | 24,80 | 6 247 | 252 | 32,7 |
| cull25 | 25,53 | 6 247 | 245 | 31,8 |

**Le 2,18 ms n'est pas ce site.** `usleepprof` : 477–495 µs demandés contre 445–463 pris, réel =
**0,93 × demandé** — Linux rend plus tôt, la deadline absolue absorbe le retard.
Le 2,18 ms d'`OVERLAP5` est le syscall du **MainThread** : `pp-273` (syscall 5,6 %) donne 9,4
appels/image à 200 µs, 232 µs réels honorés.

**Dépassement.** Mesuré (`actual ms`) mais global ; l'`average` imprimé divise par le cumul, pas
par 20 000 : 2,5 µs affichés pour 500 réels. Windows : `timeBeginPeriod(1)`, timer haute
résolution et deadline absolue ⇒ ≈1 ms par rafale, pas 0,9 ms par appel (227 × 0,87 = 198 ms/image,
5 im/s) ; seul `PS3BASE_SLEEP_RELATIVE` paierait ce prix.

**Verdict.** Gain révisé **≈0,3 ms/image** (9,4 × 32 µs), pas 2,2 ms. Les 29,5–32,7 ms/image sont du pacing demandé.
