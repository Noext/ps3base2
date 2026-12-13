# STALL-TIMING — ≥4 vb `framebudget-hist-0117` (analyse, aucun run)

B : 4 173 `framebudget:`. 359 = vb 4–8 (8,60 %) ; ≥4 brut = 385 (queue boot vb>8). « 43–118 ms » : moyennes `WAIT-VS-DRAW`, individuels 14,9–141,4 ms. Fenêtre `ly-` : 318 ≥4 vb/1 187, 347 à 3 vb. `wait` = résidu present→present (`wgpu_backend.cpp:4108`).

| classe | n | draw | wait | submit | top1 | total | draws |
|---|---:|---:|---:|---:|---:|---:|---:|
| ≥4 vb | 318 | 24,3 | 45,9 | 0,59 | 12,1 | 71,4 | 1 002 |
| 3 vb | 347 | 24,5 | 20,4 | 0,62 | 12,1 | 47,0 | 1 049 |

Médianes ms.

**Distribution.** Isolées, anti-groupées (runs ≤3, lag1 −0,30, motif `2,4,2`, P(≥4|≥4)=0,05), sans périodicité. Creux t=35–47 s = scène ~700 draws/im. 242/318 : wait ≥40 ms, draw <40 ms. ρ(wait, draw/top1/submit) ≤0,22.

**Croisements.** `SLOWCREATE` : 0 partout. `shader dumped` : 4 en fenêtre, sans lien. `pipelines (created)`/`wtex` = compteurs périodiques : proximité égale (41–46 %). `fs: open` 3 % des deux classes. Aucune erreur. `submit(frame)` 0,65 ms des deux côtés.

**3 vb vs ≥4 vb.** Même draw, même `top1` 12,1 ms, mêmes draws : seul le tick franchi diffère. Draw prédit mal : P(≥4 vb) 0,34 (22–26 ms) → 0,46 (30–33,4 ms), encore 11 % sous 16,7 ms.

**Cause probable.** Image prête (submit 0,6 ms) qui rate le flip visé et glisse d'1–2 ticks : temps mort jusqu'au tick, pas du travail. Preuve : alternance stricte, total ≈4,3 ticks, submit/événements non corrélés. Confirmer : `fifoprio`, puis `presentmode`, `gridanchor`/`timeres`.
