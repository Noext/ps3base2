# Livrable — nuit du 13 décembre

## Prouvé et utilisable

`pipecache` : max 581 → 180 ms, p99.9 172 → 139 ms, Δgap −1,83 ms. Gain réel sur les pics de frame, sans risque pixel. C'est le seul levier livrable en l'état.

## Prometteur, non prouvé

- `mirror-lite` : 1–2 ms probables, à confirmer en mesure appariée.
- `frustumcull` : potentiel important, mais sous preuve pixel — aucun gain ne vaut sans identité visuelle vérifiée.
- `stageu-lite` : piste ouverte, sans verdict.

## Non livrable

- **Objectif 30 fps sans spike** : à 56 %, il faudrait encore gagner 9–16 ms. Hors de portée cette nuit.
- **Jalon ≤5 % de frames dégradées** : hors d'atteinte, sauf `frustumcull` à 40–50 % de draws retirés, non prouvé.
- `ringmap` : corrompu, à écarter.
- `drawbatch` : crash en cours de correction, non livrable.

## Recommandation

Livrer `pipecache` dès maintenant. Continuer `mirror-lite` et `frustumcull` sous preuve pixel et mesure appariée. Demander à Maxime l'arbitrage sur le retrait de draws, seul levier à la racine du coût.

## À dire à Maxime

« On livre un gain réel et sûr sur les pics, mais le 30 fps sans spike exige encore 9–16 ms que seule une réduction prouvée des draws peut donner. »
