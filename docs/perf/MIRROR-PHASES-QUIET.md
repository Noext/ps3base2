# Mirror-phases — à hôte calme

Base76 `0db9c388` (`8d7c9335…`), mirror `5f862751` (`2dbd1251…`).
**Machine : RTX 4060, PC de Maxime (noext)** — mesure tolérée avant la règle
du 12/12 16:15 ; **absolus relatifs à cette machine uniquement** (un jeu ne
tourne plus sur noext ; mesures désormais en bac Harbor GPU, claim d'exclusivité).
`capture-cutscene.gta` (md5 `b672331b…`), `WGPU`+`BG_CACHE`+
`LEDGER_PROBE`, 4 reps, entrelacé ABBA 14:49Z. Load1 6,4–7,7 ;
sclk 2370 MHz constant. Résidu 0. Médianes chunk=0 (n=4) :

| phase | µs/draw | % |
|---|---:|---:|
| pre | 0,24 | 3,9 |
| pipeline | 0,14 | 2,2 |
| guard | 3,30 | 52,5 |
| begin | 0,13 | 2,1 |
| vert | 0,63 | 10,0 |
| index | 0,18 | 2,8 |
| units* | 1,04 | 16,5 |
| bindgrp | 0,45 | 7,1 |
| draw | 0,03 | 0,4 |
| tail | 0,17 | 2,7 |

Total 6,29 µs/draw (publié : 15,14 sous charge 30–50).
\*Uniformes 0,43, upload 0,12 dans `units`.

**Guard.** Part réelle (52,5 % ≈ 56,9 %), absolu gonflé sous
charge (8,61 → 3,30 µs) ; même repli ×~2,5 partout.

**Chunk.** 150 : guard 0,59, tail 3,46, flush 1,87
µs/draw, total 7,09. 400 : 0,93 / 2,76 / 1,40, total 6,59.
Coût déplacé guard→tail, pas de gain net. `begin` ~0,15.

**PPM/FNV.** Aucun émis : hook `PS3BASE_DRAW_REPLAY_PPM`
absent de ces branches (test réel sans `.ppm`).
