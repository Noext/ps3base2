⚠ SNAPSHOT DATÉ — ne pas utiliser comme état courant ; voir STATE-0800.md / DELIVERABLE-V2.md
# Résumé perf — 07h00, pour Maxime

**Bonne nouvelle : l'objectif n'est plus hors d'atteinte.**

Deux leviers sont prouvés séparément : — chiffre rétracté le 13/12 — voir PIPECACHE-REVISED.md

- `pipecache` : **−1,83 ms/image**, pic max **581 → 180 ms**.
- `mirror-lite` : **−4,5 ms/image** ; images à ≥3 vb (appariées) : **26,0 % → 12,7 %**.

Cumul attendu : **−6,3 ms** — chiffre rétracté le 13/12 — voir PIPECACHE-REVISED.md.

**Distance au jalon.** Le jalon `≥3 vb ≤5 %` demande encore **2,7 à 9,3 ms** supplémentaires. `frustumcull` est le levier susceptible de les apporter : selon la part de draws hors-champ, **5 à 15 %** de gain sont plausibles.

**Prochaines étapes.** Valider la pile `spikestack3` (les deux leviers ensemble), puis une manche `frustumcull` (une seule suffit pour le compteur `skipped`), enfin confirmer sur deux sessions.

**Demande.** Rien pour l'instant : juste être au courant. Si `frustumcull` ne donne pas assez, on reviendra avec l'arbitrage (retrait visuel ou cible révisée).

*Prudence : les deux leviers sont prouvés séparément — chiffre rétracté le 13/12 — voir PIPECACHE-REVISED.md, leur cumul n'est pas encore mesuré, et `≥4 vb` doit rester bas.*
