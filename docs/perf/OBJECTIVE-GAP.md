# OBJECTIVE-GAP — objectif Maxime (≥3 vb ≈ 0) et jalon (0 ≥4 vb) : écart (analyse, aucun run)

Référence `frames-hist-2155`, session `20261213-0016` A1 (`frames.bin`, fenêtre
`ly-` +5,2→+62,2 s, 57 s). **Objectif final (Maxime, non reformulé)** : 30 fps sans spike = chaque image à 2 vb ; **≥3 vb ≈ 0 en marche**. **Jalon intermédiaire autorisé : 0 image ≥4 vb**, jamais objectif atteint. Règle de reporting : chaque verdict donne `% ≥3 vb` et `% ≥4 vb`, avec la fenêtre et le n.

| État A1 (référence) | Valeur |
|---|---|
| n / p50 / p99 / p99.9 / max | 1324 / 41,07 / 80,80 / 172,39 / 581 ms |
| ≤33,4 ms | 72 (**5,4 %**) |
| 33,4–50 ms / ≥50 ms | 1133 / 119 (**125 spikes/min**) |
| >33,4 ms | **1252 images** |

`pipecache` prouvé (B1 propre) : max 581→180 ms, p99.9 172→139 ms, Δgap
−1,83 ms/img [−3,19 ; −0,66] — mais B1 reste à 7,0 % ≤33,4 ms, 66 ≥50 ms :
la queue baisse, le corps non.

**Distribution par vblank — fenêtre de marche `ly-` +5,2→+62,2 s, n=1 187**
(corr. 13/12 ; remplace l'ancien calcul sur le log entier 4 173 frames) :

| vb | n | % marche |
|---:|---:|---:|
| 1 | 83 | 7,0 |
| 2 | 439 | 37,0 |
| 3 | 347 | 29,2 |
| 4 | 206 | 17,4 |
| 5 | 97 | 8,2 |
| 6–11 | 16 | 1,3 |
| **≥4** | **318** | **26,8** |

Total moyen de la fenêtre : **48,0 ms**. Répartition relue : 29,2 % de
franchissements par le draw (3 vb), 26,8 % de stalls d'attente (≥4 vb),
37 % seulement à 2 vb — attente et draw pèsent autant, et l'attente donne les
images les plus visibles. Les deux chiffres de reporting (fenêtre `ly-`
+5,2→+62,2 s, n=1 187) : **% ≥3 vb = 56,0 %, % ≥4 vb = 26,8 %** — l'écart à
l'objectif final est 56,0 %→≈0 ; 26,8 %→0 n'est que le jalon intermédiaire.

**Seuil de référence (`REFERENCE-BAND` `190e3368`, n=4 frames).** 1 paire :
|Δmoy| ≤4,6 ms = bruit. Le gap moyen de cette fenêtre (48,0 ms) dépasse la
moyenne des quatre manches de référence (42,12 ± 1,67 ms) de 5,88 ms, hors
bande ±4,6. Question ouverte : écart de scène (trajet de marche contenu)
ou de build (framebudget-hist vs référence) ? À trancher avant tout Δ
attribué à un levier sur cette fenêtre.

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
seulement la queue : l'objectif final ≥3 vb ≈ 0 exige de couper le corps du
`draw` (**24,6 ms dont 17,7 de `record`**) — **`RECORD-BREAKDOWN` est la priorité**.
