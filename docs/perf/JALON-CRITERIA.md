# Jalon atteint — définition exacte

Toutes les conditions, sur **deux sessions consécutives**, sans exception.

1. `% ≥3 vb ≤ 5 %` à charge appariée ±10 % (ou ajustée @1000), `n ≥ 300` images/bras, fenêtre exploitable (`xbox-window-check`).
2. `≥4 vb` non dégradé (IC incluant 0).
3. `DEVICE_LOST = 0`.
4. Pixel identique si un levier visuel est actif.
5. Restauration `c36ba73b` prouvée.

**Ne compte pas** : session isolée, brut non apparié, fenêtre KO, une seule manche, `%` sur <300 images.

- **jalon atteint** : conditions remplies sur les deux sessions.
- **à confirmer** : une seule session remplit les conditions.
- **non atteint** : sinon.

| Apparié/ajusté | Brut | Décision |
|---|---|---|
| bon (≤5 %) | mauvais | Retenir l'apparié ; documenter la composition (médianes draws). |
| bon (≤5 %) | bon | Retenir l'apparié ; documenter la composition (médianes draws). |
| mauvais (>5 %) | quelconque | Pas de jalon ; statut selon sessions valides. |
