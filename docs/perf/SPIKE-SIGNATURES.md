# SPIKE-SIGNATURES — frames ≥50 ms en marche (aucun run)

Sources : bindlayout A/B (A 41/1440, B 37/1380 ≥50 ms) ; `frames.bin` (5 451, biaisé) ;
pollless 2052 ; BUDGET/SPIKES/SHADER/WAIT, WAIT-MAP. CSV : 0 o.

Champs réels/frame : `gap, draw, tex, draws, uploads` + `shader dumped`,
`SLOWCREATE_*`, `phases:`. `present/fence/pipelines/copies/gpu`=0 partout :
inopérants. `readback` : jamais appelé.

Extrêmes = 2 familles ; majorité mixte (A 30/41, B 27/37) : draw >26,5 ms + attente.

| Famille | Signature | Variante | Preuve | Seuil |
|---|---|---|---|---|
| F1 shader | draw ≥50 (86–158), wait ≤15 ; `dumped` ±1,5 s 59/61-62 ; `SLOWCREATE` méd.139/144, max741 ms | `precreate-probe-2021` ; repli `asyncpipe`, `pollless` | `SLOWCREATE`+`dumped` en marche | 0 et 0 |
| F2 attente | draw 19–35, wait 40–64, uploads 0, tex≈0,3 ; trou FIFO seul 66,8 ms, submit <1 ms | `putspin-2015`, `fifoaffinity-1918` | nbre wait≥40 & draw<50 | 0 (A5/B2 auj.) |
| F3 mixte | gap 50–71, draw 25–46, wait 15–39, draws ≈950–1250 | `statememo-2023`, `chunkbudget`, `interleave`, `clearless` | médianes draw/record, %≤33,4 | draw <26,5 ; ≥50=0 |

Écartés : uploads, vblank (retard ≤0,96 ms), readback, `chunk800`.

**Inexpliquées** : F2 — attente FIFO non instrumentée draws→submit (vblank/
IO contredits) — et part attente F3. `putspin` (75 µs) ≠ 40–64 ms ; seul
draw <26,5 ms résorbe F3.

**Sonde unique** : horodater fin de fence GPU/frame (`gpu`, 0,0 partout).
`gap−draw` confond idle FIFO, GPU, vblank ; immédiate ⇒ trou pré-submit,
tardive ⇒ GPU sous-estimé.
