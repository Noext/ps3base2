# Décision produit : qualité visuelle contre 33,4 ms

## 1. Fait chiffré

Sur la référence, ~700 draws/image tiennent en 33,4 ms ; l'image médiane en
fait 1049 (p99 : 1330). Pour 100 % ≤33,4 ms, retirer **27–35 % des draws en
médiane, 44–51 % en queue** : changer la scène rendue, pas régler. Les leviers
coût/draw cumulés : 11,4 ms, contre 122 ms requis (p99.9 <50 ms) et ~500 ms
(zéro image ≥50 ms) — facteur 10 à 47.

## 2. Trois leviers visuels

**a) Culling distance/occlusion (−20…−40 %, effort moyen).** Joueur : objets
qui « poppent » au seuil. Valide : draws/image + gate. Risque : seuils mal
posés = trous dans la scène.

**b) LOD/batching (−10…−30 %, effort élevé).** Joueur : détail lointain
grossier. Valide : draws/image + captures avant/après. Risque : LOD absents =
refonte du contenu.

**c) Fréquence réduite des distants (−~25 %, effort faible).** Joueur :
objets lointains saccadés, surtout en conduite. Valide : draws/image + revue
conduite. Risque : conduite nauséeuse.

## 3. Option d) : réviser l'objectif

Par exemple « 0 image ≥50 ms » sans imposer 100 % ≤33,4 ms, ou 30 fps accepté
avec chutes rares. Coût visuel nul ; renoncement : le 60 fps constant.
Légitime — peut-être la seule voie réaliste vu le facteur 10–47.

## 4. Recommandation

Préalable : mesurer `drawgroups` ; sans répartition par groupe,
tout choix est aveugle. Décider **maintenant** : l'objectif (d) ou le sacrifice
visuel (a–c). **Plus tard** seulement : le seuil exact. À défaut de réponse, je
recommande (d) assorti d'un culling léger (a) : seul combo crédible sans refonte.

## 5. Répondre oui/non

1. Acceptes-tu (d) : « 0 image ≥50 ms », sans 100 % ≤33,4 ms ?
2. Acceptes-tu, sinon, le pop visible d'un culling ~40 % ?
3. Valides-tu la mesure `drawgroups` avant tout code ?

## Annexe — note LOD-cull pour Maxime

`LOD-NOTE-MAXIME.md` : note en 10 lignes (retrait sous seuil de vertices
16/32/64/128, gain estimé, pop-in/perte de détail lointain, captures uniquement
si Maxime autorise une session de comparaison) + encart « ce que je ne propose
pas ». Étude seule (`lodcull-0145`, `VARIANT-LODCULL.md`), hors pile, liée à
`DRAWS-MODEL.md` (`b2a17c81`).
