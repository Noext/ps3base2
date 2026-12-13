# GAP-TO-JALON — écart restant vers ≤5 % ≥3 vb

Depuis `vslots2` (52,1 % ≥3 vb ajusté @1000, tracker `59733b7`), il reste **47,1 pts** vers le jalon ≤5 % : ≈243 draws/image, ≈5,9 ms/image en linéaire `LOAD-CURVE`. Ce linéaire est optimiste : les seuils réels de `VB-SAVING-SIM` sont **9–16 ms/image** pour ≤5 %. Besoin à retenir : 9–16 ms ; 5,9 ms n'est qu'un plancher.

`mirror-lite` (7,7–8,5) + `ringmap` (1,5–2,5) = **9,2–11,0 ms/image** : au-dessus du plancher, juste au niveau du besoin réel bas (9 ms), insuffisant si le pire cas A1 (15,6 ms) s'applique.

`frustumcull` (3,7–6,2 ms, image identique) porte le cumul à 12,9–17,2 ms et peut faire basculer — sous condition : preuve pixel ≥200 images identiques et `skipped/tested ≥20 %` (régime franc de `FRUSTUM-COST`).

| Combinaison | Gain (ms/image) | Besoin réel 9–16 ms | Jalon ≤5 % |
|---|---|---|---|
| `mirror-lite` seul | 7,7–8,5 | <9 | Non (linéaire seul) |
| + `ringmap` | 9,2–11,0 | ≥9, <15,6 | Cas favorable seul |
| + `frustumcull`* | 12,9–17,2 | couvre ≤15,6–16 | Oui, si conditions* |

\* Preuve 200 images identiques + `skipped ≥20 %` ; sinon abandon (`FRUSTUM-COST`).

**Conclusion.** Le duo ne suffit qu'au cas favorable ; le trio, conditions remplies, est la seule combinaison couvrant le pire cas — la plus sûre. Valider le duo d'abord, `frustumcull` ensuite, jamais l'empilement théorique seul.
