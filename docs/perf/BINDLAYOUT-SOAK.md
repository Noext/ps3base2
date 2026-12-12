# BINDLAYOUT-SOAK — échec navigation, stabilité titre

**Aucun soak monde blclean valide.** 840 s sur l'écran-titre, boîte
« Online ID currently not online » jamais franchie
(`evidence/soak-bindlayout-clean/`). Recette v5 suppose « Continue
playing offline », absente ici ; base76 atteint le monde avec la même
recette. Chiffres = titre seul.

## Machine et build

Bac `bindlayout-clean-linux-1` (RX 6600, claim `mw_divv6dnlu6`).
blclean `6613a56c`, séparé `build-blclean`. Nav v5 + `ly-@180:640`,
RSS/VRAM /30 s.

## Résultats (même bac, même session)

| | blclean 840 s (titre) | base76 court (monde) |
|---|---|---|
| RSS | 342,4 Mo, sans dérive | 407,6–408,6 Mo |
| VRAM | 1,037–1,146 Go | 1,048–1,068 Go |
| flips | 37,5 fps (35,5–39,2 /120 s) | 15,5 fps (14,7–16,8) |
| worst flip | 57,0 ms, 0 >100 ms | 123,8 ms, 8 >100 ms |
| crash / wgpu | **0 / 0** | **0 / 27** Validation `pipeline null` |
| monde | **non atteint** | **atteint** |

Aucune fuite RSS linéaire, fps titre ±2. 37,5 vs 15,5 fps et 0 vs 27
erreurs comparent titre vs monde : stabilité titre, pas un gain.
Monde→monde à refaire avec `cross` t≈125–160 (script corrigé, non
rejoué : claim repris). Preuves :
`evidence/soak-bindlayout-clean/*-small.png`, `monitor-*.tsv`.
