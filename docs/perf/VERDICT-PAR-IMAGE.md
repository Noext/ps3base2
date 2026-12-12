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

N'invalide plus : écart `draws/flip` (contrôle affiché, alerte 25 %) ;
0 paire appariée.

Limite : granularité de 60 flips.

Lecture : taux ≥50 ms de la référence, 4,1 % à 26,8 % entre sessions ;
~17 % relatif à code identique intra-session (4,09 vs 3,40) → seul un
ABBA même session conclut ; ~2× de réduction pour être significatif.

ABBA : une session de 16 min (960 s, réserve ≈240 s/manche, nav ≤120 s).
`WALK_SCHED_FIXE=1` : caméra fixe, aucune entrée, pour isoler la charge.
