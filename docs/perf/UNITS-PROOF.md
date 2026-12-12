# perf/units (e9d94bc1) vs perf/base76 (0db9c388) — preuve Linux

Diff audité : 4 fichiers, +192/−29, `wgpu_backend` seul (+stub, +banc).
Aucun cas par jeu, aucun draw retiré, entrées 44 intactes. Sandbox
`perf-prof` (RADV), charge hôte 50–65, rejeu ABBA 3 reps × 2 cycles.

| métrique | base76 | units | Δ |
|---|---:|---:|---:|
| `units` (µs/draw) | 2,45 | 2,47 | +0,02 [−0,18 ; +0,26] |
| total (µs/draw) | 20,22 | 19,91 | −0,31 [−3,3 ; +2,9] |
| p50 / p95 | 7,33 / 17,94 | 7,24 / 17,70 | −0,09 / −0,24 |
| mirror steady (µs) | 307,6 | 294,2 | −13,4 |

Le −1,12 µs/draw annoncé n'est pas reproduit : les IC95 contiennent 0,
le signe varie entre lots. Compteur exact ns (units) : 2,375 µs/draw.

Pixels : FNV identique (`3bcbf9fa42be6ed7`, 1 525 380 octets non nuls),
audits UAF/StageU OK, `skipped=0`. Monde 260 s ×2 : ~250 flips,
85 200 draws, 0 erreur wgpu, aucun crash.

`pend_keys[64]` : au-delà de 64 passes, repli chemin d'origine —
correction préservée, gain seul perdu. Risque faible.

Recommandation : correcte mais gain non démontré. A/B Xbox utile comme
mesure (seuil pré-défini), pas comme validation ; ne pas merger sur
cette preuve — rejouer en hôte calme d'abord.
