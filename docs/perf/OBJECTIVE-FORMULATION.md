# OBJECTIVE-FORMULATION — reformuler l’objectif

## Constat

Marche `ly-` +5,2→+62,2 s, n=1 187 : 37,0 % à 2 vb, 29,2 % à 3 vb (draw), 26,8 % à ≥4 vb (tick manqué). À 2 vb : 34,4 ms > 33,37 ms ; « 100 % ≤33,4 ms » échoue même sans défaut.

|Formulation|Aujourd’hui→cible|Implication|Levier|Atteignable ?|
|---|---|---|---|---|
|(a) 0 ≥4 vb|26,8 %→0|Attente supprimée|`nopace-hist`, `timeres`, `fifoprio`|Oui en principe, cause à nommer|
|(b) ≥90 % ≤2 vb|44,0 %→≥90 %|Draw <26,5 ms|`pipecache` seul insuffisant ; `lodcull` à valider|Non|
|(c) 0 ≥3 vb / 60 s|56,0 %→0|Draw court **et** attente nulle|Les deux familles + coupe ~1049→~700 draws|Non|

## Recommandation

Retenir **(a)**, lue dans la distribution des vb (`frames.bin`, marche 60 s, 2 sessions). (b) laisse 10 % d’images libres, donc les spikes ≥4 vb. (c) confond seuil et cadence : 2 vb vaut déjà 34,4 ms en moyenne. (a) vise le stall visible (≥66,7 ms) sans couper l’image.
