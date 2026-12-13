# VB-EXACT — vb estimés vs exacts (aucun run)

**GVBS1** : `perf/vblanksync f7e126d4` — `emit_pending` écrit
`GFRM1[n],GVBS1[n]` (`<4q3q2Q2I`, `nb_vb`=Δ`g_vb_seq`). Build
`vblanksync-2316`, aucun run console, DLL absente ⇒ aucune session
appariée. `2332`/`0452` (`bdc566d7`) : non ancêtre, pas de stash ⇒
GFRM1 seul (33/33 locaux).

Témoin : `framebudget-0117/B` marche n=1187, log `vb=` vs `round(gap/16,667)`.

| exact\estimé | 1 | 2 | 3 | 4 | ≥5 |
|---|---:|---:|---:|---:|---:|
| 1 (83) | 50 | 33 | 0 | 0 | 0 |
| 2 (439) | 32 | 363 | 44 | 0 | 0 |
| 3 (347) | 0 | 98 | 218 | 31 | 0 |
| 4 (206) | 0 | 0 | 12 | 175 | 19 |
| ≥5 (112) | 0 | 0 | 0 | 30 | 82 |

Mal classées **26,0 % — confirmé** ; `==3` 29,2→23,1 %, **−6,1 pts
confirmé** (biais classe 3). `≥3` −4,5 pts ; `≥4` +1,6 pt.
Erreur-seuil ≥3 : 12,0 % ; ≥4 : 3,6 %.

`mirror-lite` −13,7 estimé : atténuation (÷0,77) ⇒ ≈−17 pts exacts,
même sens, IC excluant 0. `≥4` inchangé, neutre. Dominante : asymétrie
A1/A2 (+14,3), pas l'estimateur.

Minimal : ne pas refaire pour les vb (Δdraw −4,4 ms tient, estimé
sous-estime un gain). `GVBS1` si jalon ≤5 % ≥3 exacts : cherrypick
`f7e126d4` sur `2332`+`0452`, ABBA fraîche.
