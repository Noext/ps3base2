# La vérité, sans détour

## La cible n'est pas atteignable à image identique

Pour tenir ≤5 % d'images lentes, il manque 9–16 ms. Les leviers restants valent, au mieux : `mirror-lite` 1–2 ms (probable), `stageu-lite` 1–2 ms, `frustumcull` 5–15 % de dessins hors champ plausibles → 1–2 ms nets. `ringmap` est corrompu. Total réaliste : 3–6 ms. Moitié du besoin, au mieux.

## Ce qui a été prouvé

`pipecache` fonctionne : maximum 581→180, p99.9 172→139, Δgap −1,83 ms. La mesure tient : la charge explique tout, biais d'ordre, équité et sondes ont été établis. Deux voies sont fermées par l'analyse : les bundles et le replay.

## Les deux seules sorties

(a) Retirer 10–30 % de dessins visibles : un écart visuel à assumer, pas une optimisation. (b) Changer d'architecture — mais même là, `record` (17,7 ms) reste sous les 35–50 ms qu'exige l'objectif strict.

## Recommandation

Livrer `pipecache` + `mirror-lite`/`stageu-lite` : gain réel, sans risque. Ne plus poursuivre les micro-leviers. Poser l'arbitrage à Maxime : écart visuel accepté, ou cible révisée.

Conséquence pour « 30 fps sans spike » : hors d'atteinte cette nuit, quel que soit le nombre de sessions. Ce n'est pas un problème de temps ni d'effort ; les leviers, simplement, n'existent pas.
