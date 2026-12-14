# DECISION — 33,5 ms ou l'image (14/12)

> Lecture des chiffres : `CANON.md`.

**Le modèle validé** (`MODELE-V2.md`). `T = max(T_PPU, B_FIFO + F)`,
`T_PPU = C_PPU + émIs·µs_PPU`, `B_FIFO = C_FIFO + consommés·µs_FIFO`,
famine ≈ 7 ms. Le plus lent impose ; tout gain monolatéral est absorbé. Six
faits reproduits, dont l'échec du cull aval à 2,2 ms près (38,5 contre 40,7).

**Le cull aval ne rend rien.** PPU 1 060 draws émis, renderer 790 consommés :
FIFO vide 18 → 35 %, +7,1 ms, trame 38,5 → 40,7.

**Ce qui marche : réduire les draws avant émission (HLE).** −25 % = **33,5 ms**
(30 fps) ; −20 % = 34,3 ms.

**Mesuré, sans effet.** `-O3`+GPR (médiane −3,5 ms, seul), `memmove`,
`ringfast`, `drawfast`, `ffifast` (0), audio (non fidèle ou nul), `hostprio`
(négatif), `SSBO` (5× plus lent), bindless (plafond 4 ms, bloqué).

**Le coût visuel.** Les 25 % retirés = 8,1 sommets/draw, 2 157 sommets/image,
≤27 % des sommets : débris, petits props, particules opaques, géométrie fine
lointaine. Mesure difficile : 86–93 % des pixels
diffèrent entre deux runs du même build ; seule une scène figée (`boot_menu`)
donne un bruit exploitable (LEGO 1,6 %), et le jugement revient à l'œil.

| option | nombre | à l'écran | risque |
|---|---|---|---|
| **(i) cull HLE 25 %** | **33,5 ms, 30 fps** | popping : débris, petits props, particules, fin lointain | décision esthétique |
| (ii) bindless seul | plafond −4 ms → ≥34,5 ms | image identique | insuffisant ; SSBO 5× plus lent |
| (iii) réviser la cible | 0 ms | rien | renonce à 30 fps |

**Recommandation : la (i) est la seule qui atteint 30 fps, mais c'est un choix
visuel.** Le chiffre 33,5 ms n'est pas une mesure : c'est la prédiction d'un
modèle validé sur six faits, dont un échec reproduit à 2,2 ms près ; il sera
vérifié par un run de cull HLE à 25 %.
