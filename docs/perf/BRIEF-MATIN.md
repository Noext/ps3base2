# Brief du matin — 14/12

## Ce qu'on croyait / ce qu'on a mesuré

Un thread saturait, croyait-on. Mesure TSC : FIFO occupé 84,1→77,7 % (32,0→30,0
ms/trame), `draw` 26,2→24,5 ms, famine du FIFO 6,1→8,6 ms, sémaphore 0,0 %.

`stackppu` (O3 + GPR + memmove + ringfast) retire 1,9 ms au FIFO et 2,7 ms au PPU :
la trame reste à 38,7 ms. Trois runs (`.text` identique) : 40,8 / 40,x / 41,1 contre
41,4 ; rien de démontrable.

Un draw coûte 18,8–20 µs. 71 M appels memmove, 0 repli : un nul venait du thread
mesuré. `chunkpost` hors chemin critique. « Rampe » = contenu : bande 950–1 150
draws/image, marche entre 83 et 99 s.

## Pourquoi tous les leviers de la nuit ont échoué

Toute milliseconde libérée d'un étage est reprise par l'autre : neutralisation à
±2 ms. `-O3`, GPR, `memmove`, `ringfast`, `drawfast`, `ffifast`, audio : aucun ne
bouge la trame. Le gain réapparaît en famine (+2,5 ms) : l'attente s'est déplacée.

## Ce qui reste et la décision à prendre

Bindless/multi-draw retire 9,6–13,2 ms au FIFO mais plafonne à 4 ms ; 20–25 % de
draws en moins (3,6–5,7 ms) donnent 33,4 ms, à 50 %. Le cull expérimental (16/32/64
sommets = 19,5 / 32,9 / 59,6 % des draws, 5,2 / 8,7 / 15,7 ms) est prêt, hors
fidélité.

**Décision :** retirer 20–25 % des draws les plus petits (débris, props, particules,
géométrie lointaine) ou garder l'image et réviser la cible.

**À lire :** `REGISTRE`, `LIMITER`, `DECISION`, `MODELE-TRAME` (absent),
`CONTENT-NORMALIZED-V2`, `METHODE-MESURE`.
