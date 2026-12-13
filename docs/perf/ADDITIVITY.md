# ADDITIVITY — l'empilement des leviers est-il additif ?

**Question posée par le budget.** Il manque −9,3 à −14,9 ms de médiane. Les
leviers fidèles mesurés seuls valent O3 3,5 ; GPR 3,9 ; `memmove` 2,7 ; ring
1,4 ms. Additionnés naïvement cela fait **11,5 ms** — juste de quoi entrer dans
le budget. Si GPR recouvre déjà O3 (même travail mémoire économisé), la pile
tombe à **8,0 ms** et le budget n'est pas atteint.

**Aucune mesure d'empilement à ce jour.** Chaque levier n'a été mesuré que
seul, un run, sans réplique. `ppureg2` (GPR, **sans** `-O3`) atteint le p50
d'`opt3b` (**avec** `-O3`) : 38,7 contre 39,1 ms, soit l'indice fort d'un
recouvrement, pas d'une addition. Ce n'est qu'un indice : builds différents,
runs différents, pas d'IC.

**Le build qui tranche** : `stackppu` `gta-76c510789414` = O3 + GPR + `memmove`
+ ring. Répliques `gta-b7f244d62dc2` / `gta-a45f11f7b7fb` (`STACKPPU-REPL.md`).
Il ne répond pas « le levier vaut X » mais « la pile vaut X », ce qui est la
seule grandeur utile au budget.

**Règle de lecture.** En ms/image, pas en fps (non linéaire) :

- Δpile ≈ Δsomme des solos ⇒ additif, le budget 11,5 ms est atteignable ;
- Δpile < 50 % de la somme ⇒ recouvrement, double compte à corriger et budget
  ramené aux leviers réellement disjoints ;
- Δpile > 150 % ⇒ synergie, à expliquer avant de la créditer.

**Comment le mesurer.** `xbox-abab.py --base` base A/B `--variant` `stackppu`
+ ses deux répliques : moyenne, σ, **IC 95 %**, et l'IC doit exclure 0 pour que
la pile vaille quoi que ce soit. Bande `draws/image` par image, rétention
minimale 20 %, coût par draw en second. Un run de `stackppu` sans ses répliques
ne dit rien de plus que les solos.
