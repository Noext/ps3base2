# SPIKES-IO — les pics sont-ils des écritures disque ? Non

`ppureg2-2400` (266), 10 368 images, 153 ≥60 ms ; bornes `submit(frame): exit`.

Sept marqueurs d'écriture à zéro : `fs: write`, `cellFsWrite`, `cellSaveData`, `O_WRONLY`/`O_CREAT`,
`shader_cache`, `cache.dat`, `dev_hdd1`. Les 1 280 `fs: open` sont tous `flags 00` (lecture) ;
`savedata` = 2 `stat` (6,8 / 15,1 s). Idem 259/245/198/218.

PPM : 669 fichiers, 26 salves de 24–32 toutes les **15,5 s** (périodique, incompatible avec des pics sans
période) ; l'image prend +17 ms (25/26) et couvre **6 pics (3,9 %)**. `.spv` : 62 en streaming, 20 images
≥60 ms mais de **107 à 1 887 ms** — autre phénomène.

60 des 67 pics du régime (t ≥ 110 s) n'ont aucune écriture et portent **+35,9 ms** (39,2 → 75,0). Journal
200 ms avant pic : 216 l/s contre 208 (r = −0,02).

| marqueur | images | part des pics | enrich. |
|---|---:|---:|---:|
| PPM | 26 (0,25 %) | 6 (3,9 %) | 15,6× |
| `.spv` | 20 (0,19 %) | 20 (13,1 %) | 67,8× |
| `fs: open` | 62 (0,60 %) | 8 (5,2 %) | 8,7× |
| écritures | 0 | 0 | — |

**IO : non** — 10,4 % des pics du régime (17 % run entier, tous en streaming), aucune source dominante.
