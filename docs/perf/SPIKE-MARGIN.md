# SPIKE-MARGIN — marge draw manquante (analyse, aucun run)

9 journaux `xbox-proof/sessions/**` (timeline + `flipdecouple-B` exclus) ;
marche `ly-→fin` : **880 images ≥ 50 ms**, 572 s. F1 = `draw > 26,5 ms` :
**606 (69 %)**, draws/image médian 1286. Marge `draw−26,5` : médiane
**9,7 ms** (p25 4,7 ; p75 15,9 ; max 217) — sauver la médiane exige ≈
**7,5 µs/draw**. Modèle grille : `draw−X ≤ 26,5` ⇒ 2 vblanks. À X fixe,
F1 sauvées : **44/79/99/126/166/197** pour X = 1…6 ms.

« 100 % ≤ 33,4 ms » linéaire (`gap−X ≤ 33,4`) : **0 sauvée à 6 ms**
(excès mini 16,6, médian 24,9 ms) — le `wait` médian survit au gain draw,
sauf absorption grille (FLIP-WAIT-EVIDENCE : grille moyenne seulement).

| Levier | µs/draw | ms/img | F1 sauvées | /min |
|---|---:|---:|---:|---:|
| `finishgate` | 6,66 | 8,6 | 253/606 | 26,5 |
| `unifone` | 2,30 | 3,0 | 99 | 10,4 |
| `texmemo2` | 1,18 | 1,5 | 56 | 5,9 |
| `constmemo` | ≤0,5 | 0,6 | 24 | 2,5 |
| `bindmemo` | 0,36 | 0,5 | 15 | 1,6 |
| Cumul (sans `constmemo`) | 10,50 | 13,5 | 440 | 46,1 |

Bornes hautes (gain × draws/image). `texprewarm` : introuvable, effet ≈ 0.
`constmemo` chevauche `unifone` (uniform 2,30) : non cumulable.

**Verdict** : aucun levier seul → 0. `finishgate` laisse 353 F1 ; le cumul
166, dont 117 explosions `draw ≥ 50 ms` (pipelines) → `precreate`
indispensable. Ordre : `finishgate`, puis `unifone`+`texmemo2`+`bindmemo`,
puis `precreate` ; valider l'absorption grille sur console.
