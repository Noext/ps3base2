# Jalon atteint — définition exacte

**Cible officielle révisée par Maxime le 13/12 : `% ≥3 vb ≤ 20 %` à charge appariée, sur deux sessions valides, sans aucun changement d'image. Le jalon « ≤5 % » est abandonné et hors périmètre. `smallcull` et tout retrait de draws sont exclus. `frustumcull` est reporté (inutile pour cette cible).**

Toutes les conditions, sur **deux sessions consécutives valides**, sans exception.

1. (a) `% ≥3 vb ≤ 20 %` — métrique primaire : charge **appariée ±10 %** ; repli : **ajustée @1000** draws/image si l'apparié est inexploitable. Discordance apparié/ajusté sur le seuil = session non remplie.
2. (b) **Deux sessions consécutives valides** remplissent toutes les conditions.
3. (c) `n ≥ 300` images/**bras**, brut et apparié, et fenêtre exploitable (`xbox-window-check`).
4. (d) `≥4 vb` non dégradé (IC95 Δ incluant 0 : borne basse ≤ 0).
5. (e) `DEVICE_LOST = 0`.
6. (f) **Image identique** : aucun levier visuel actif (`smallcull`, retrait de draws, `frustumcull` exclus) ; si une preuve pixel est produite, elle doit être identique.
7. (g) Restauration `c36ba73b` prouvée.

**Ne compte pas** : session isolée, brut non apparié, fenêtre KO, une seule manche, `%` sur <300 images, tout gain obtenu par retrait visuel.

- **atteint** : toutes les conditions remplies sur deux sessions consécutives valides (+ attestations (e)(f)(g)).
- **à confirmer** : une seule session remplit les conditions.
- **non atteint** : sinon (sessions valides mais conditions non remplies, ou aucune session valide).

| Apparié/ajusté | Brut | Décision |
|---|---|---|
| bon (≤20 %) | mauvais | Retenir l'apparié/ajusté ; documenter la composition (médianes draws). |
| bon (≤20 %) | bon | Retenir l'apparié/ajusté ; documenter la composition (médianes draws). |
| mauvais (>20 %) | quelconque | Pas de jalon ; statut selon sessions valides. |
