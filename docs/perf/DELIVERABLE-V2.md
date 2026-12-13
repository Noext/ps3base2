# Livrable V2 — ce qu'on peut livrer aujourd'hui

## Livrable, sans risque

`mirror-lite` seul est livrable : **coût prouvé** — draw −4,4 ms [−5,2 ; −3,5] (`MIRROR-ROBUSTNESS`, signe jamais inversé) ; **cadence non prouvée** — Δgap apparié −1,5 à −2,6 ms, ≥3 vb −13,7 pts apparié brut non acquis, borné à ≈ −6 pts tant qu'une session propre n'a pas tranché. Image identique, aucun retrait visuel. Un levier peut être prouvé sur le coût et non prouvé sur la cadence ; les deux ne se confondent pas.

`pipecache` peut être conservé, sans le vendre : à charge égale, Δgap −0,25 ms, IC95 incluant 0 — sans effet mesuré, sans risque.

## Non livrable

Le jalon ≤5 % exige 11,6 ms de gap ; **0 ms compté sur la cadence** tant que la session propre `mirror-lite` n'a pas tranché (valeur mesurée ≈2 ms de gap, non comptabilisée au budget). Le « −6,3 ms » cumulé additionnait deux draws jamais mesurés ensemble, dont `pipecache` révoqué. À ne plus annoncer.

## Gain joueur

Avec `mirror-lite` seul, sur 100 images, jusqu'à ~13 images ≥3 vb en moins en apparié brut (26 → 13) — **non acquis** : borné à ≈6 images en moins (≥3 vb ≈ −6 pts) tant que le biais d'ordre A2 n'est pas retranché par une session propre. Inchangé : les spikes >50 ms restent ; ≥4 vb neutre confirmé.

## Pour aller plus loin

| Levier | Gain gap estimé | Condition |
|---|---|---|
| `frustumcull-guards` | Inconnu : draws écartés non mesurés | Manche ON ; `skipped/tested` ≥10 % = levier vivant |
| `smallcull` | ≈−1,9 ms ; ~20 % d'objets en moins | Retrait visuel : accord explicite |
| `winlite` | −0,15 à −0,4 ms | Preuve pixel identique |
| Cible révisée | — | ≥3 vb ≤20 % @1000 apparié brut 12,7 % non acquis (borné ≈ −6 pts vs brut −5,1) ; verrouiller sur session(s) propre(s) |

## Demande à Maxime

1. Valider `mirror-lite` seul (coût prouvé, cadence à prouver en session propre) ; `pipecache` neutre, sans claim.
2. Réviser la cible : ≥3 vb ≤20 % @1000, abandon du ≤5 % — cible à verrouiller après la session propre, pas avant.
3. Décider `smallcull`, autoriser manche ON `frustumcull-guards`.
