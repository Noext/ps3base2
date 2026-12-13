# STACK3-PLAN — pile `spikestack3` et paliers jusqu'au jalon (aucun run)

## Composition

`spikestack3` = `pipecache-disk` (−1,83 ms) + `mirror-lite` (−4,5 ms) = **−6,3 ms**.
`mirror-lite` inclut déjà `_STAGEU` (audit code, `STAGEU-OVERLAP`) : **ne pas** ajouter `stageu-lite`.

## Paliers

1. `spikestack3` validée : cumul additif ? Δdraw attendu ≈ −6,3 ms ; `≥3 vb` attendu ≈ −13 à −20 pts à charge appariée (cohérent avec les −13,3 pts appariés de `mirror-lite` seul).
2. `frustumcull` : besoin restant 2,7–9,3 ms selon `skipped` (jalon 9–16 ms, `FRUSTUM-CEILING`).

## Calcul `frustumcull`

Seuil `skipped` nécessaire : **22–30 % brut** pour combler le bas (2,7 ms) ; au-delà, le haut (9,3 ms) reste incertain, hors de portée.
Risque 5–15 % : ne donne que ~0,6–1,9 ms bruts — le requis est au-dessus du plafond dur supposé (~20 %).

## Critère de déclaration

Jalon déclaré si, sur **deux sessions**, charge appariée/ajustée : `% ≥3 vb ≤5 %`, pixel identique, restauration prouvée, `≥4 vb` non dégradé.

## Ordre des prochaines sessions

1. **Confirmation `mirror-lite` (seconde session)** d'abord : valide la base −6,3 ms avant tout levier discutable ; sans elle, le cumul `spikestack3` resterait non probant.
2. **`frustumcull` manche unique** ensuite : seul levier pouvant combler le reste, mais `skipped` requis incertain et risque pixel.
