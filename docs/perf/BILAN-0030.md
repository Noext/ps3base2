# BILAN 00 h 30 — 14/12 : ce qui est comparable

> **Corrigé le 14/12 — voir `CANON.md`.** Ici « base A » = `gta-76ae94483762` (lift 63,6 Mo, `.text` `e2cc63e7`) : ce n'est pas la base appareillable des variantes (lift 72,0 Mo, `.text` `90ae4461`), qui est `gta-d2bac1f32b5f` (39,5 en bande).

**Tableau corrigé, à jour.** 180 s, bande `draws/image` 950–1 150 sélectionnée
**image par image**, rétention minimale 20 %, même lift : `scripts/xbox-verdict.py`
à `a9c133c5` (39 cas de test) ; recalcul indépendant dans
`CONTENT-NORMALIZED-V2.md`.

| run | draws/img | % img | p50 brut → bande | ≥50/min | ≥60/min | ms/400 draws (µs/draw) |
|---|---:|---:|---:|---:|---:|---:|
| `stackop` | 1 145 | 47,1 | 38,3 → **36,6** | 4,5 | 2,2 | 7,5 (18,8) |
| `stackop` repl1 | 1 253 | 19,8 | 43,4 → **38,3** | 9,6 | 3,8 | 7,1 (17,8) |
| `ffifast` | 1 285 | 19,6 | 44,9 → **38,4** | 10,0 | 2,0 | 7,3 (18,2) |
| `audiooff` | 1 067 | 68,2 | 40,6 → **39,7** | 12,5 | 0,5 | 8,6 (21,5) |
| base A | 1 130 | 49,2 | 41,4 → **40,1** | 28,9 | 7,1 | 8,0 (20,0) |
| `drawfast` | 1 189 | 28,5 | 42,6 → **40,7** | 19,5 | 3,7 | 8,0 (20,0) |
| base B | 1 460 | 11,4 | 48,9 → **42,2** | 17,2 | 3,4 | 7,0 (17,5) |

**Ce que la correction change.** Contre l'ancien tableau (moyenne de 8
intervalles) : −0,1 à −1,0 ms sur les p50 en bande, rétentions **surestimées**
(`audiooff` 91 → 68,2 %), et `repl1` 38,3 passe devant `ffifast` 38,4. L'ancien
tableau n'est plus à citer.

**Sous le seuil de 20 %** : base B 11,4 %, `ffifast` 19,6 %, `stackop` repl1
19,8 % — l'échantillon est trop petit pour un p50 en bande fiable ; valeurs
indicatives, ne pas conclure dessus.

**Deux lectures distinctes, ne pas les mélanger.** Les **p50 bruts restent
valides**, y compris avant `a9c133c5` : l'extraction des intervalles était exacte
à **0,0 %** contre un recalcul indépendant sur 4 journaux. Ce qui était faux est
la **sélection par contenu** : toute ligne « p50 en bande » ou « % gardé »
antérieure à `a9c133c5` est invalide, un p50 brut ne l'est pas.

**Non comparable :** les p50 bruts entre builds. `gta_walk` démarre la marche
entre 83,3 et 98,9 s selon les runs (15,6 s d'écart) : c'est le contenu qui
bouge, pas le fps. L'hypothèse « le build rapide va plus loin » n'est pas
confirmée — le timestep du jeu est borné, les draws cumulés sont à ±2,2 %.

**Pics dans la bande : inexploitables, à écrire noir sur blanc.** `≥60/min` ne
compte que **1 à 10 événements** par run dans la bande : aucune conclusion
possible, ni sur un bras ni entre bras. `≥50/min` reste fragile — seuls base A
(41 événements) et `audiooff` (25) approchent les 30 nécessaires. Le critère
« pics » se lit sur le run complet, pas dans la bande.

**Deux candidats :** `stackop` 36,6 et `ffifast` 38,4 dans la bande, contre
base A 40,1. Écarts **non prouvés**, un run chacun ; base A et base B, même
build, diffèrent de 2,1 ms. `stackop` mesuré deux fois donne p50 brut 38,3 puis
43,4 : **5,1 ms d'écart pour le même code**, un run unique ne prouve rien.

**Méthode à tenir :** bande `draws/image` **par image** + coût par draw ; ≥3
runs par bras, IC 95 % par `xbox-abab.py` ; `boot_menu` (240 s) pour le contenu
fixe — seul scénario stationnaire, le worker n'y pousse aucun vpad — et y
vérifier le coût par draw à contenu constant.

**Prêts, identité prouvée :** `memmove` HLE (6,7 % du PPU, 200 000/200 000),
`ringfast` (10 000 cas, 0 divergence), `drawfast` et `ffifast` (sha256), piles
`stackop` et `stackppu`. Répliques : voir `PLAN-DEMAIN.md`. En file :
`memmove`, `stackppu` et `drawfast+ffifast` ; le reste attend.
