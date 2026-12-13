# OBJECTIVE-GAP — « 0 ≥50 ms, 100 % ≤33,4 ms » : écart (analyse, aucun run)

Référence `frames-hist-2155`, session `20261213-0016` A1 (`frames.bin`, fenêtre
`ly-` +5,2→+62,2 s, 57 s). Cible : 2 vblanks (33,4 ms) pour toutes les images.

| État A1 (référence) | Valeur |
|---|---|
| n / p50 / p99 / p99.9 / max | 1324 / 41,07 / 80,80 / 172,39 / 581 ms |
| ≤33,4 ms | 72 (**5,4 %**) |
| 33,4–50 ms / ≥50 ms | 1133 / 119 (**125 spikes/min**) |
| >33,4 ms | **1252 images** |

`pipecache` prouvé (B1 propre) : max 581→180 ms, p99.9 172→139 ms, Δgap
−1,83 ms/img [−3,19 ; −0,66] — mais B1 reste à 7,0 % ≤33,4 ms, 66 ≥50 ms :
la queue baisse, le corps non.

Pile (`SPIKE-STACK.md`, corpus 880 ≥50 ms) : F1 606→489→236→137→81→49, plus
117 pipelines hors rasage ⇒ **166/880 ≥50 ms restantes** même à additivité
parfaite. Familles : pipelines confirmés 117, attente pure 137, mixte 588,
**résiduel non attribué 38** (+ résidu `gap−draw` +11…+21 ms sans nom) ;
uploads/I-O réfutés (0).

**Non atteignable avec les leviers connus.** La pile laisse ~19 % ≥50 ms et
ne touche pas les 85,6 % entre 33,4 et 50 ms. D'abord `framebudget-0014`
(attribuer `wait`/`submit`/`top1`), puis `finishgate` instrumenté.

Cible 2 vblanks : déficit médian 41,07−33,4 = **+7,67 ms** ; déficit max
581−33,4 = **+547 ms** (après pipecache : +147 ms). Rabaisser le corps, pas
seulement la queue.
