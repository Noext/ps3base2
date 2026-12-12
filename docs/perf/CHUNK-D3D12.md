# Chunks de submit — D3D12 (RYZEN9-VM, 12/12/2026)

`perf-replay-base76.exe` (md5 `651e6005…`), `capture-cutscene.gta`
(4 frames, 3 470 draws), backend 4 (D3D12, RX 6600). Env : `WGPU=1
BG_CACHE=1 LEDGER_PROBE=1 CALL_PERF=1`, 3 reps/invocation, ordre ABBA
def–150–150–def–400–400–def–800–800–def–1600–1600–def (défaut = variable
absente). Médianes chaudes (def n=15, autres n=6) :

| chunk | p50 µs | p95 µs | stage_draw µs/draw | submit/trame | poll/trame | chunkpost ms/1000 | prof ms/1000 |
|---|---|---|---|---|---|---|---|
| défaut | 13 | 30 | 23,04 | 15,0 | 1,00 | 0,00 | 15,8 |
| 150 | 12 | 27,5 | 20,87 | 22,7 | 1,00 | 6,75 | 7,0 |
| 400 | 12 | 28 | 22,45 | 17,9 | 1,00 | 6,35 | 8,5 |
| 800 | 12,5 | 28 | 22,95 | 16,4 | 1,00 | 5,05 | 10,9 |
| 1600 | 12 | 28 | 23,31 | 15,7 | 1,00 | 1,95 | 15,1 |

`set_bind`/`drawidx` 1,000/draw, `create_bind` 961/invocation (0 en
régime) : inchangés. **0 erreur** partout (aucun DEVICE LOST).

**Meilleure taille : 150** (−7 à −8 % `stage_draw` vs défaut, recalcul
indépendant `CHUNK-VERIFY.md`, commit `03984f89`, l.3-6 ; les ratios ABBA
d'origine ne sont pas retrouvés) :
`prof` −8,8 ms/1000 dépasse le `chunkpost` payé (+6,8). 400 : −2,6 % ;
800/1600 : bruit. Coût/chunk plat en régime (0,015 ms/draw à 150/400).

**Limite.** VM paravirtualisée (virtio-GPU) : ni coûts absolus ni
`submit` extrapolables au nu ; seule la tendance vaut. `chunkpost` mal
instrumenté ici (détail à 0,00) : médiane ledger seule.

**Xbox.** Poser `PS3BASE_WGPU_CHUNK_DRAWS=150` et remesurer en session
réelle (`prof` deck fixe 400 = 13,7 ms/1000 doit chuter ; ventiler
`chunkpost` avant réglage fin).
