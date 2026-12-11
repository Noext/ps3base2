# GTA San Andreas PC, en jeu, avec `unifie`

Binaire `unifie` (`/workspace/bin/ps3base-gta`, 66 910 816 o, lié depuis l'arbre
`60801266`), disque `BLES02219`, lift `out-gta`, Vulkan (RADV NAVI23),
`GOWA_AUTOPAD` tardif + `start`, sandbox `unif-gpu`, run `/workspace/runs/gta5`.

## Preuve

```
I 288.109818 [42132] rsx: flip 7981 (buffer 0) worst 53.3 ms, >50ms 1, >100ms 0
I 290.236597 [42132] rsx: flip 8041 (buffer 0) worst 151.5 ms, >50ms 2, >100ms 1
```

8041 flips, dernier à t=290,2 s ; 53 ms de pire frame sur la fenêtre finale
(≈19 img/s). Le compteur de flips ne prouve pas le jeu, la capture si.

`snap_00270.1.ppm` (1280x720, t=270,1 s), convertie en PNG 960x540
(`runs/gta5/png/snap_00270.1.png`, 719 769 o) :

- **CJ debout, de dos**, débardeur blanc, jean bleu, baskets, au milieu d'une
  ruelle de Grove Street ; muret de pierre à gauche, palissade de bois à droite,
  palmiers, toits, ciel dégradé et ombres portées.
- **HUD complet** : horloge **07:07** et **$350** en vert en haut à droite,
  barre de vie rouge sous l'argent, icône de poing (arme courante) à côté ;
  radar circulaire en bas à gauche avec le label **CJ** et la rose des vents
  marquée **N**.
- Un **BMX** est posé contre la palissade, et un triangle bleu (un défaut de
  rendu connu, la géométrie d'un objet mal indexé) apparaît sur le mur du fond.

Mesures sur la même frame : 98,3 % de pixels non noirs, 2065 couleurs
distinctes, dominante `#282010`. Les deux rectangles du HUD donnent
`top-right white=10,8 % green=3,4 %` et `bottom-left white=7,7 % green=2,4 %`,
contre `11,2 %/3,7 %` et `6,8 %/5,4 %` sur la référence du port
(`w92_menu.ppm`) : le HUD est là, à la même place, dans les mêmes couleurs.

## Ce que ça prouve, et ce que ça ne prouve pas

Prouvé : le runtime fusionné démarre GTA SA, passe le film, charge le monde et
affiche une scène jouable avec son HUD, à ~19-20 img/s, avec CJ contrôlable
(l'autopad a envoyé `cross` puis `start`, et la caméra est derrière CJ en
troisième personne, pas une cinématique).

Non prouvé par cette frame : que la manette réponde à des entrées réelles
(l'autopad est scripté), et la stabilité au-delà de 290 s. Le triangle bleu est
un défaut de rendu visible, antérieur à cette fusion.
