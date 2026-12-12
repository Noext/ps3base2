# bindlayout vs base76 — arbitrage

RADV `bindlayout-clean-linux-1` (RX 6600 partagée, charge 27),
`capture-cutscene.gta` 3 470 draws, `PS3BASE_WGPU=1 PS3BASE_WGPU_BG_CACHE=1
PS3BASE_LEDGER_PROBE=1 PS3BASE_WGPU_BACKEND=vulkan`, 6 cycles ABBA × 3 reps.
A = `0db9c388` (`8e01837a…`), B = `4ac42364` (`4b7d5071…`).
sclk 0 MHz : l'appariement fait foi.

| métrique (µs/draw) | A | B | Δ apparié médian [IC95] |
|---|---|---|---|
| p50 | 7,50 | 5,84 | −1,29 [−2,42 ; −0,64] (10/12) |
| p95 | 17,14 | 14,44 | −2,21 [−4,11 ; +0,55] (9/12) |
| total | 18,98 | 15,57 | −3,29 [−5,71 ; −1,29] (10/12) |
| `stage_draw` | 18,10 | 14,74 | −3,23 [−5,57 ; −1,30] (10/12) |
| `stage_bind` | 3,53 | 2,66 | −0,82 [−1,47 ; −0,50] (10/12) |
| `present` | 0,24 | 0,21 | −0,04 [−0,08 ; +0,01] |

`bind cost` (10 000 draws) : création 19 690–37 978 µs (A) contre
7 753–14 050 µs (B) ; miss 961 identiques. Gain = création à layout
réduit (`bg_entries_per_draw` B = 14,797).

**Écart.** Définitions identiques : `stage_draw` borne
`draw()` (`wgpu_backend.cpp:5594` A / `:5826` B, inclut `bind_for`),
`stage_bind` borne `bind_for(in)` (`:6167` / `:6399`), `out[2]` =
`t_bind_for_us` (`replay_counters` `:7334` / `:7573`). Divergence de
campagne : charge 53–76 sans sha256 ni paires ABBA gonfle A
(`stage_bind` 12,62), incompatible avec deux ABBA (3,53 ici, 3,60
en BASE76). BASE76 tient ; MEASURE rejetée.

**Δ retenu** : p50 −1,3 µs/draw [−2,4 ; −0,6], total −3,3 µs.
Xbox (17 µs, 1 041 draws) : prudente **1,3 ms/image** [0,7 ; 2,5],
haute 3,4 ms [1,3 ; 5,9] sur Δ total.
