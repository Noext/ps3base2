# Livrable V2 — ce qu'on peut livrer aujourd'hui

## Livrable, sans risque

`mirror-lite` seul est prouvé : draw −4,29 ms, gap −1,95 ms, ≥3 vb apparié 26,0 → 12,7 %. Image identique, aucun retrait visuel.

`pipecache` peut être conservé, sans le vendre : à charge égale, Δgap −0,25 ms, IC95 incluant 0 — sans effet mesuré, sans risque.

## Non livrable

Le jalon ≤5 % exige 11,6 ms de gap ; acquis ≈2 ms. Le « −6,3 ms » cumulé additionnait deux draws jamais mesurés ensemble, dont `pipecache` révoqué. À ne plus annoncer.

## Gain joueur

Avec `mirror-lite` seul, sur 100 images, ~13 images ≥3 vb en moins (26 → 13) : fluidité moyenne en hausse, ~4 images sur 5 restent ≤2 vb. Inchangé : les spikes >50 ms restent ; ≥4 vb stable en apparié.

## Pour aller plus loin

| Levier | Gain gap estimé | Condition |
|---|---|---|
| `frustumcull-guards` | Inconnu : draws écartés non mesurés | Manche ON ; `skipped/tested` ≥10 % = levier vivant |
| `smallcull` | ≈−1,9 ms ; ~20 % d'objets en moins | Retrait visuel : accord explicite |
| `winlite` | −0,15 à −0,4 ms | Preuve pixel identique |
| Cible révisée | — | ≥3 vb ≤20 % @1000 déjà tenue (12,7 %) ; verrouiller sur 2 sessions |

## Demande à Maxime

1. Valider `mirror-lite` seul ; `pipecache` neutre, sans claim.
2. Réviser la cible : ≥3 vb ≤20 % @1000, abandon du ≤5 %.
3. Décider `smallcull`, autoriser manche ON `frustumcull-guards`.
