# Décision produit : qualité visuelle contre 33,4 ms

## 1. Fait chiffré

Sur la référence, ~700 draws/image tiennent en 33,4 ms ; l'image médiane en
fait 1049 (p99 : 1330). Pour 100 % ≤33,4 ms, retirer **27–35 % des draws en
médiane, 44–51 % en queue** : changer la scène rendue, pas régler. Les leviers
coût/draw cumulés : 11,4 ms, contre 122 ms requis (p99.9 <50 ms) et ~500 ms
(zéro image ≥50 ms) — facteur 10 à 47.

## 2. Rectificatif levier bundles + coût mirror (nouveau)

Deux voies fermées ou déclassées, une piste rouverte :

- **Bundles fermés** (`BUNDLES-FEASIBILITY@396052b9`) : un bundle fige les
  offsets ring ; GTA en alloue de frais à chaque draw → réemploi ≈0. Le gain
  FFI wgpu est ≤0,44 ms/image, très loin des 9–16 ms (jalon ≤5 %) et 35–50 ms
  (≈0) requis.
- **`unifone` nul** (`UNIFONE-NULL@37c879f4`) : 1 réserve contiguë par draw,
  0 directe, Δ draw = −0,027 ms (IC ∋ 0) → borne de 2,4 ms surestimée,
  levier abandonné. Le cumul nominal des autres micro-leviers tombe donc à
  **3,1–4,6 ms, non prouvés** : chaque borne doit être **re-mesurée une par
  une** avant tout cumul — `unifone` est le précédent qui l'impose.
- **Mirror (piste ouverte)** : `drawprof2` place **15–20 µs/draw** dans le
  « mirror » (était 8 µs), soit **~17 ms/image** — le poste de taille à
  attaquer (analyse `MIRROR-COST` en cours). Le coût est dans les copies et
  la préparation CPU par draw, pas dans les uniforms ni les bundles.

## 3. Trois leviers visuels

**a) Culling distance/occlusion (−20…−40 %, effort moyen).** Joueur : objets
qui « poppent » au seuil. Valide : draws/image + gate. Risque : seuils mal
posés = trous dans la scène.

**b) LOD/batching (−10…−30 %, effort élevé).** Joueur : détail lointain
grossier. Valide : draws/image + captures avant/après. Risque : LOD absents =
refonte du contenu.

**c) Fréquence réduite des distants (−~25 %, effort faible).** Joueur :
objets lointains saccadés, surtout en conduite. Valide : draws/image + revue
conduite. Risque : conduite nauséeuse.

## 4. Option d) : réviser l'objectif

Par exemple « 0 image ≥50 ms » sans imposer 100 % ≤33,4 ms, ou 30 fps accepté
avec chutes rares. Coût visuel nul ; renoncement : le 60 fps constant.
Légitime — peut-être la seule voie réaliste vu le facteur 10–47.

## 5. Recommandation

Préalable : mesure `drawgroups` (répartition par groupe) et verdict
`MIRROR-COST` ; sans eux, tout choix est aveugle. Décider **maintenant** :
l'objectif (d) ou le sacrifice visuel (a–c), sachant que (b′) mirror est la
seule voie technique de taille comparable au besoin. **Plus tard** seulement :
le seuil exact. À défaut de réponse, je recommande (d) assorti d'un culling
léger (a) : seul combo crédible sans refonte.

## 6. Répondre oui/non

1. Acceptes-tu (d) : « 0 image ≥50 ms », sans 100 % ≤33,4 ms ?
2. Acceptes-tu, sinon, le pop visible d'un culling ~40 % ?
3. Valides-tu les mesures `drawgroups` + `MIRROR-COST` avant tout code ?

## Annexe — note LOD-cull pour Maxime

`LOD-NOTE-MAXIME.md` : note en 10 lignes (retrait sous seuil de vertices
16/32/64/128, gain estimé, pop-in/perte de détail lointain, captures uniquement
si Maxime autorise une session de comparaison) + encart « ce que je ne propose
pas ». Étude seule (`lodcull-0145`, `VARIANT-LODCULL.md`), hors pile, liée à
`DRAWS-MODEL.md` (`b2a17c81`).
