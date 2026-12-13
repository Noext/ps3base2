# SCENARIO-SELFFULFILLING — `gta_walk` ne mesure pas sa propre vitesse

**Hypothèse réfutée.** Entrée en secondes réelles (`GetTickCount64`) :
`ly-@0.20:62`, identique aux 12 runs. La simulation aussi : le timestep du
jeu (`0x2d0258`, hash v1.12) calcule `dt` depuis le timebase réel
(`fps_unlock.cpp:130`), borné 16,7–66,7 ms. À 21–26 fps (38–47 ms/frame) la
borne ne mord pas ⇒ distance indépendante du fps.

À t=120 s : images +8 % (r=+0,75 avec le fps) mais **draws cumulés 1,90 M
± 2,2 %** (+0,8 %/fps, r=+0,30) ; `draws/image` **baisse** de 7,5 par +1 fps
(r=−0,49). Textures et couples vp·fp : r=−0,11 et −0,32.

Le vrai décalage est le **départ de marche** : 83,3–98,9 s selon le run
(recharges `vpad` en phase : 15,6 s d'écart) ⇒ jusqu'à 15 s de marche en plus
à t fixe. `shot-0` identique, seuls l'OSD et l'horloge (07:06/07:07) changent.

| run | fps 60–120 | images @120 s | draws @120 s | draws/img | textures | vp/fp | départ marche |
|---|---:|---:|---:|---:|---:|---:|---:|
| 177 | 26,5 | 2 761 | 1 960 000 | 710 | 689 | – | 86,0 |
| 178 | 25,9 | 2 731 | 1 925 000 | 705 | 555 | – | 86,2 |
| 179 | 25,7 | 2 731 | 1 920 000 | 703 | 552 | – | 86,4 |
| 183 | 26,1 | 2 641 | 1 885 000 | 714 | 1 036 | – | 98,4 |
| 189 | 25,0 | 2 671 | 1 965 000 | 736 | 573 | 24/26 | 83,3 |
| 196 | 25,5 | 2 701 | 1 860 000 | 689 | 1 042 | 24/26 | 86,3 |
| 302 | 23,9 | 2 641 | 1 905 000 | 721 | 913 | 23/26 | 86,5 |
| 310 | 25,6 | 2 641 | 1 820 000 | 689 | 1 078 | 22/27 | 86,8 |
| 318 | 26,0 | 2 701 | 1 905 000 | 705 | 999 | 23/25 | 98,7 |
| 321 | 25,6 | 2 701 | 1 910 000 | 707 | 1 143 | 25/25 | 86,4 |
| 323 | 23,8 | 2 551 | 1 845 000 | 723 | 977 | 24/26 | 86,9 |
| 324 | 26,4 | 2 701 | 1 905 000 | 705 | 950 | 22/24 | 98,9 |

**Mesure valide.** Coût par draw dans une bande `draws/image` appariée
(950–1 150), ≥3 runs/bras. Arrêter la marche à **N mètres** (ou compteur
d'images simulées) et vérifier la position (minicarte), pas la durée murale.
