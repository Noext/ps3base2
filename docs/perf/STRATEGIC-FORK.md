# STRATEGIC-FORK — bifurcation : ≥3 vb 56 % → ≤5 % ou ≈0

## Le fait (`VB-SAVING-SIM@10ab3adc`)

Ramener ≥3 vb de 56 % à ≤5 % exige **9–16 ms/image** ; à ≈0 : **35–50 ms**. Leviers `record` connus — `unifone` 2,4, `ringmap` 1,5–2,5, `texmemo2` 1,2, `bindmemo` 0,4, `vslots2` 1,5 — total : **5,5–7 ms**, aucun mesuré en session. Manquent **2–10 ms** pour ≤5 %, **30–44 ms** pour l'objectif.

## Ce qu'on sait déjà

Trame invitée-bornée. `draw` : 24,6 ms, dont `record` 17,7 ms et encodage 13–17 ms. Attente disculpée (grille exacte, `nopace` pire). Uploads et compilation de pipelines : secondaires.

## Les trois issues

- **(a)** Cumuler les leviers, viser ≥3 vb ≤5 % sans jamais zéro : utile, pas l'objectif.
- **(b)** Attaquer l'encodage (bundles ou équivalent) : faisabilité en cours d'analyse.
- **(c)** Revoir la cible avec Maxime : non reformuler, mais acter que 30 fps sans spike exige un changement de voie technique lourd.

## Recommandation

**(b) en principal, (a) en jalon.** (a) : 5 sessions BA de 8 min (A contemporaine ; rebuilds hist pour 4 leviers sans sonde), risque faible, gain borné. (b) : analyse (0 session) puis prototype console — sessions nombreuses, risque élevé, faisabilité non prouvée ; seul poste assez gros pour attaquer les 30–44 ms manquants, et son verdict décidera si (c) s'impose.

**Au superviseur : autorises-tu (b) en voie principale vers ≥3 vb ≈ 0, avec (a) limité au jalon ≤5 % ? Oui / Non.**
