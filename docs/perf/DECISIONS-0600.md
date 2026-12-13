# DECISIONS-0600 — pour Maxime (à trancher)

## Prêts à mesurer

| Id | Détail |
|---|---|
| `mirror-lite-hist-0452` (`e9844786…`) | 7,7–8,5 ms attendus. **Banc seulement** jusqu'à décision. |
| `ringmap-0455` (`e99314bc…`) | 1,5–2,5 ms attendus. |
| `frustumcull-0515` (`2f298291…`) | OFF par défaut, preuve 200 images exigée. |
| `smallcull-0502` (`74bc60a6…`) | Étude seule : ne retire des draws que sous ton accord. |

## Après les deux premières sessions

On saura si la voie « coût par draw » tient sur Xbox, et si le cumul atteint
le jalon `≥3 vb ≤5 %`.

## Hors périmètre sans ton accord

Tout ce qui retire des draws (smallcull, LOD, fréquence). Même si
`frustumcull` est image identique par construction, tu dois valider la
preuve 200 images.

## Pas atteignable

L'objectif `≈0` (il faudrait 35–50 ms, contre 6–17 ms réalistes) et le
`0 ≥4 vb` (plancher ≈2 %, attentes). Le jalon `≥3 vb ≤5 %` reste, lui,
à portée des deux premiers leviers.

## Trois décisions fermées

- **(a)** Autoriser la campagne pixel 200 images pour `frustumcull`.
- **(b)** Autoriser `smallcull` en test visuel.
- **(c)** Accepter de viser le jalon comme livrable.
