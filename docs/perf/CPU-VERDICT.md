# CPU-VERDICT — le moteur calcule, il n'attend pas

`MainThread` occupe **84 à 94 % d'un cœur**. Mesure par `GetThreadTimes`, relevée toutes les 10 s pendant le run `ppuprof-1902`. Il n'attend presque rien : **886 ms cumulées sur 480 s** passées à attendre un verrou, soit **0,18 %** du run (trace `lwmutex`).

Autrement dit, le moteur calcule ; il n'attend pas. Toute la famille « attente, flip, cadence, verrou » est donc hors sujet. Les échecs mesurés le confirment : `lwmux-wake1` n'apporte aucun gain, `finishgate` gagne 6,6 ms sur le dessin mais perd 4,1 ms sur l'écart entre images, `presentq3` est réfuté, `schedfix` dégrade.

Ce qui gagne en partie, mesuré : compiler en `-O3` le runtime et le code PPU ramène l'intervalle entre soumissions de p50 42,6 à **39,1 ms** (≈3,5 ms, 8 %), images identiques, à 25,3 img/s ; les pics ≥50 ms passent de 48 à 21/min, mais les pics ≥60 ms restent à **11/min**, identiques à la base. Médiane seule : au sens de la règle de validation (OSD meilleur **et** pics en baisse), `-O3` n'est pas un levier validé.

Ce qui reste à tenter, chiffré : GPR/CR en locaux (−3 à −7 ms, le seul qui peut changer de classe), et la réduction du **nombre** de dessins (seule voie vers le jalon, mais elle change l'image). Le chemin mémoire est **clos** : `storefast2-2045` régresse (p50 49,9 ms, pics 587/41 par min) et `ppufast`/les variantes mémoire ne se soumettent plus (`STOREFAST2-RESULT`).

Pour atteindre 33,4 ms, il faut ≈5,7 ms de CPU PPU en moins ; `-O3` en donne ≈3,5 ms de médiane, sans effet sur les pics ≥60 ms ; aucun levier image identique connu ne suffit seul.
