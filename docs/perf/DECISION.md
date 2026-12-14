# DECISION — les deux étages se neutralisent (14/12)

> **Corrigé le 14/12 — voir `CANON.md`.** `38,1 → 38,7` sont des **moyennes de runs de 400 s** (`LIMITER`), pas des p50 de 180 s : ne pas les mettre dans une phrase avec 36,6 ou 39,1.

**La découverte.** Aucun thread ne sature. `stackppu` retire 1,9 ms de CPU au FIFO
(ringfast) et 2,7 ms au PPU (memmove HLE) : la trame passe de 38,1 à 38,7 ms. FIFO
occupé 84,1 → 77,7 % (32,0 → 30,0 ms), `draw` 26,2 → 24,5 ms, famine 6,1 → 8,6 ms,
sémaphore 0,0 % : le gain réapparaît en attente. **Tout levier monolatéral est
absorbé** — instruction (`-O3`, GPR), `memmove`, `ringfast`, `drawfast`, `ffifast`,
audio. Meilleur fidèle : `stackop`, 36,6 ms en bande (2 runs, non prouvé).

**Le cadre.** Un draw coûte 18,8–20 µs (FFI 12 + préparation 7). Bindless/multi-draw
supprime 9,6–13,2 ms côté FIFO mais plafonne à ≈4 ms sur la trame tant que le PPU
n'est pas allégé. Pour 33,4 ms il faut donc alléger **les deux étages** : moins de
draws par image, chacun coûtant du PPU et du FIFO. C'est un changement visuel.

| option | ce qui change à l'écran | coût de développement | probabilité honnête |
|---|---|---|---|
| (i) bindless seul | rien, image identique | lourd : backend wgpu, 3 étapes, sha256 | ≈10 % : −4 ms, plancher ≈34 ms, insuffisant |
| (ii) bindless **+** −20–25 % de draws | popping : débris, petits props, particules, géométrie fine lointaine | très lourd : bindless + LOD/cull + réglage du popping | ≈50 % : −4 ms et −3,6 à −5,7 ms, 33,4 atteint |
| (iii) réviser la cible | rien | nul | 100 % de clore, mais renonce à la queue (< 5 ≥ 50/min) |

**Question à trancher :** accepte-t-on de retirer ~20–25 % des draws les plus petits
(popping sur débris, petits props, particules, géométrie fine lointaine) pour
atteindre 30 fps verrouillés, ou garde-t-on l'image intacte et révise-t-on la cible ?
