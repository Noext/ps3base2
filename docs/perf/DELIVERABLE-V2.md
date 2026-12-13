# Livrable V2 — ce qu'on peut livrer aujourd'hui

## Livrable, sans risque

**Aucun levier de la famille mirror/pipe n'est livrable comme gain — joué, aucune différence visible.** Le Δdraw −4,4 ms [−5,2 ; −3,5] de `mirror-lite` (`MIRROR-ROBUSTNESS`) est un fait de coût, mais trois variantes ont été **jouées par Maxime le 13/12** — `mirror-vb2-0902`, `mirrorwin-0816`, `mirrorpipepre-0822` — avec le même verdict à l'œil : « même performance pourrie », aucune différence visible (`FAMILY-MIRROR-CLOSED`). La cadence perçue est le juge ; le coût par draw n'y change rien. `pipecache` (Δgap −0,25 ms, IC95 incluant 0) est clos avec la famille, sans claim.

## Non livrable

Le jalon ≤5 % exige 11,6 ms de gap ; **0 ms compté sur la cadence**. Le « −6,3 ms » cumulé additionnait deux draws jamais mesurés ensemble, dont `pipecache` révoqué. À ne plus annoncer. Toute la famille mirror/pipe (`mirror-lite`, `winlite`, `stageu-lite`, `pipepre`, `pipecache`, `mirrormap`, `spikestack*`, `stack-pdb`) est close : plus aucune soumission, même si un chiffre de mécanisme est bon.

## Gain joueur

**Aucun gain joueur démontré pour cette famille.** Les Δgap/≥3 vb des sessions ABBA restent des faits de mesure sans traduction perçue : les trois runs joués sont indiscernables à l'œil (`BASELINE-JOUE`).

## Pour aller plus loin

| Levier | Gain gap estimé | Condition |
|---|---|---|
| `frustumcull-guards` | Inconnu : draws écartés non mesurés | Manche ON ; `skipped/tested` ≥10 % = levier vivant |
| `smallcull` | ≈−1,9 ms ; ~20 % d'objets en moins | Retrait visuel : accord explicite |
| Cible révisée | — | `% ≥3 vb ≤20 %` apparié : à verrouiller sur sessions jouées/valides, hors famille mirror/pipe |

## Demande à Maxime

1. Ne plus soumettre la famille mirror/pipe (`mirror-lite`, `winlite`, `stageu-lite`, `pipepre`, `pipecache`, `mirrormap`, `spikestack*`, `stack-pdb`) — close au verdict à l'œil du 13/12 (`FAMILY-MIRROR-CLOSED`).
2. Réviser la cible : ≥3 vb ≤20 % @1000, abandon du ≤5 % — cible à verrouiller sur sessions valides, pas avant.
3. Décider `smallcull`, autoriser manche ON `frustumcull-guards`.
