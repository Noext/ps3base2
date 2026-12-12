# `CHUNK_DRAWS` × bindlayout — D3D12 (RYZEN9-VM, 12/12/2026)

B `blclean` md5 `1d33c005…`, A `base76` md5 `651e6005…`, backend 4,
`capture-cutscene.gta`, 3 reps (0 jetée), 26 invocations entrelacées
16:08–16:11, défaut en ancres. µs/draw, `chunkpost` ms/1000.

| bin | chunk | p50/p95 | wall | draw | bind | present | passes/submit/tr | chunkpost |
|---|---|---|---|---|---|---|---|---|
| B | défaut | 6,0/17,0 | 20,49 | 14,65 | 3,45 | 4,90 | 15/16 | 0,00 |
| B | 150 | 5,0/14,5 | 18,44 | 14,80 | 2,56 | 2,99 | 23/24 | 8,00 |
| B | 400 | 5,0/14,0 | 17,50 | 13,94 | 2,76 | 3,09 | 18/19 | 5,05 |
| B | 800 | 5,0/13,5 | 18,58 | 14,27 | 3,06 | 3,77 | 16/17 | 3,55 |
| B | 1600 | 5,5/15,0 | 20,25 | 15,28 | 3,31 | 4,30 | 16/17 | 1,30 |
| A | défaut | 12,0/28,0 | 27,47 | 21,86 | 5,95 | 4,99 | 15/16 | 0,00 |
| A | 150 | 11,0/28,5 | 26,94 | 23,09 | 5,48 | 3,09 | 23/24 | 8,93 |
| A | 400 | 11,0/23,0 | 25,03 | 20,73 | 5,30 | 2,97 | 18/19 | 4,98 |
| A | 800 | 12,0/26,0 | 27,20 | 22,81 | 5,77 | 3,66 | 16/17 | 4,40 |
| A | 1600 | 12,0/27,5 | 27,97 | 23,31 | 6,05 | 3,66 | 16/17 | 1,58 |

`poll`/tr 2, `create_bind` chaud 0. 0 erreur (26 rc 0).

**Meilleur : 400** des deux côtés (wall B −14,6 %, A −8,9 %).
150 paie +8 ms/1000 `chunkpost`, `stage_draw` pire ; 800/1600
bruit. **Interaction nulle.**

**Xbox :** `PS3BASE_WGPU_CHUNK_DRAWS=400`, bras défaut apparié ;
ne pas poser 150. **Incertitudes :** VM virtio-GPU, `present`
non extrapolable ; n=4–8/cellule ; PPM/FNV par réglage non
vérifiés (rejeu sans dump).
