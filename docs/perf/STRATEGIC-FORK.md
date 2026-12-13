# STRATEGIC-FORK — bundles fermés, coût dans le mirror

## Faits nouveaux

- **Bundles fermés** (`BUNDLES-FEASIBILITY@396052b9`) : un bundle fige les offsets ring ; GTA en alloue de frais à chaque draw → réemploi ≈0. Les 13–17 ms d'encodage ne sont pas des appels FFI (borne mesurée ≤0,44 ms/image) mais des copies et de la préparation CPU.
- **`unifone` nul** (`UNIFONE-NULL@37c879f4`) : exercé en scène (1 réserve contiguë/draw, 0 directe), Δ draw = −0,027 ms, IC ∋ 0 → borne de 2,4 ms surestimée, levier abandonné.
- **`drawprof2`** : le « mirror » coûte **15–20 µs/draw** (était 8 µs), soit **~17 ms/image**. C'est là, pas dans les uniforms ni les bundles. Analyse `MIRROR-COST` en cours.

## Manques recalculés

Besoin inchangé (`VB-SAVING-SIM@10ab3adc`) : 9–16 ms pour ≥3 vb ≤5 %, 35–50 ms vers ≈0. Reste de (a) après retrait d'`unifone` : 3,1–4,6 ms nominaux (`ringmap`, `texmemo2`, `bindmemo`, `vslots2`), **non prouvés** — `unifone` impose de re-mesurer chaque borne une par une. Manque résiduel : 4,4–12,9 ms (≤5 %) ; 30,4–46,9 ms (≈0), davantage si la re-mesure baisse encore les bornes.

## Options

- **(a) Micro-leviers** : re-mesure individuelle puis cumul de ce qui survit ; jalon ≤5 % au mieux, jamais ≈0 seul.
- **(b′) Mirror / CPU par draw** : décomposer puis attaquer les ~17 ms du mirror ; seul poste de taille comparable au besoin (≈0). Verdict de `MIRROR-COST` d'abord.
- **(c) Retrait de draws** sous accord visuel (culling/LOD/fréquence, `PRODUCT-DECISION`) : arithmétiquement capable, coût visuel à faire valider.
- **(d) Objectif révisé** : ex. 0 image ≥50 ms sans 100 % ≤33,4 ms.

## Recommandation

**(b′) en principal, (a) en re-mesures une par une, (c)/(d) après verdict `MIRROR-COST`.** Ne plus cumuler de bornes non re-mesurées.

**Au superviseur : autorises-tu (b′) — mirror — comme voie principale vers ≥3 vb ≈ 0, (a) limité aux re-mesures, (c)/(d) en réserve ? Oui / Non.**
