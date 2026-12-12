# Verdict par image

Critères, à côté du fps moyen : `% ≤33,4 ms`, `% 33,4–50 ms`, nombre et
`% ≥50 ms`, `p99`, `max`. Avec l'histogramme corrigé (`frames-hist`),
`%≤33,4` et `p99` viennent de lui ; sinon `n/a` (jamais inventé).

Extraction ≥50 ms : `>50ms`/`>100ms` sont par bloc de 60 flips, pas
cumulatifs. Somme des blocs dans la fenêtre / flips de la fenêtre
(delta compteur). Jamais d'incréments.

Verdict : `gain prouve` si Δfps ≥5 % apparié (IC95 ∌0) et Δ%≥50 ms
≤ −30 % relatif (ou 0 des deux côtés) ; `perte` si Δfps < 0 ; `neutre`
sinon ; `invalide` si N insuffisant, DEVICE LOST, build-id identiques.
**Portée du seuil (corrigée, `AA-NOISE-2026-12-12.md`)** : le
« ≥5 % apparié IC∌0 » ci-dessus ne prouve un effet que s'il est
appliqué à une estimation poolée sur n répétitions ou intra-session.
Sur un ABBA unique (ou un BA/AB seul), les Δ de code identique
valent +4,75 % (apparié 10 %, 22:28) et −9,89 % (23:12) ; brut
+8,96 % / −8,63 % (crosscheck) ou −9,48 % (script session) ; aligné
1200 +7,14 % / −13,14 % — σ_manche ≈ 7–10 pts, signe inversé à ordre
BA constant (pas de biais d'ordre fixe). Un Δ unique entre −10 % et
+10 % est donc `indetermine` (bruit entre-démarrages), pas
`gain prouve`/`perte` : l'IC bootstrap intra-manche ne contient pas
σ entre-démarrages. Preuve de +5 % : n≈16 paires (borne optimiste
σ=10 %) à n≈32–65 paires à puissance 80 % au σ mesuré
(`n ≥ ((z_{1−α/2}+z_{1−β})·σ_Δ/D)²`), ou bascules intra-session
(kill-switch vivant, même démarrage). L'ABBA unique reste un
screening, pas une preuve.

N'invalide plus : écart `draws/flip` (contrôle affiché, alerte 25 %) ;
0 paire appariée.

Limite : granularité de 60 flips.

Lecture : taux ≥50 ms de la référence, 4,1 % à 26,8 % entre sessions ;
à code identique (AA) : 4,09 %→3,40 % en 22:28 (−16,8 % relatif) mais
6,25 %→7,42 % en 23:12 (+18,8 %) — un ABBA même session ne « conclut »
donc pas à lui seul sur les spikes non plus (même réserve de bruit
entre-démarrages) ; ~2× de réduction sur estimation répétée ou
intra-session pour être significatif.

ABBA : une session de 16 min (960 s, réserve ≈240 s/manche, nav ≤120 s)
= screening uniquement (cf. portée du seuil ci-dessus).
`WALK_SCHED_FIXE=1` : caméra fixe, aucune entrée, pour isoler la charge.
