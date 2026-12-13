# Arbitrage performance

Objectif : 30 fps stables, ≤5 % d'images ≥3 vb. Manque initial : 9–16 ms/image.

**Prouvé.** `pipecache` : −1,83 ms/image (max 581→180 ms, p99,9 172→139 ms, pixel inchangé). `mirror-lite` : **−4,5 ms/image**, confirmé par le `drawprof2 mirror` dans la même session, post-init (`hash_hit_pct` 99, `memo_hits` 11 %). L'ancien verdict « nul » comparait un cumul contaminé par l'init à une référence inter-sessions.

**Nul mesuré.** `unifone` : Δ nul. `counterbatch` : ~15 M d'updates sauvées, Δ inclut 0. `nopace` : +37 pts brut, neutre à charge égale. `finishgate` : perte +4,06 ms [3,05 ; 5,02].

**Reste, image identique.** `stageu-lite` : 1–2 ms espérés. `frustumcull` : 1–2 ms nets si 5–15 % hors champ, preuve pixel à faire. `winlite` : 0,3–0,9 ms. `residprobes` : 0,15–0,3 ms.

## La question a changé

Ce n'est plus « rien ne suffit ». Prouvé : `pipecache` −1,8 + `mirror-lite` −4,5 = **−6,3 ms** ; avec `stageu-lite`/`frustumcull` : **8,3–10,3 ms**, dans le bas de la fourchette 9–16 ms. **La pile peut suffire** : faut-il la valider, et jusqu'où la livrer ?

## Options

1. **Valider la pile `spikestack3` en ABBA** (recommandée). Joueur : image inchangée. Coût : sessions de mesure ; tranche par paliers — `pipecache`+`mirror-lite` seuls (−6,3), puis +`stageu-lite`, puis +`frustumcull`.
2. **Retirer 10–30 % de draws visibles.** Plan B si la pile ne tient pas : écart visuel à assumer.
3. **Architecture ou cible révisée.** Plan B seulement, si la validation échoue.

## Recommandation

Option 1 maintenant : valider `spikestack3` à charge fixée et trancher le niveau de livraison au vu des mesures. Aucun arbitrage visuel tant que la pile n'a pas été jugée.

- [ ] Valider `spikestack3` en ABBA (`pipecache`+`mirror-lite`, puis paliers)
- [ ] Livrer jusqu'où la mesure confirme : socle −6,3 ms, extension `stageu-lite`/`frustumcull`
- [ ] Plan B seulement si échec : retrait de draws visibles / architecture / cible révisée
