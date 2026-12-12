# Xbox — découpage final de la trame (référence vs base76)

Sources : `xbox-frame-lines.md` (lignes horodatées, logs `run2-ref/ps3base.log`
réf. `c36ba73b`, fen. 112,8–169,8 s ; `run-base76/ps3base.log`, fen.
86,5–148,5 s) et `docs/perf/XBOX-FRAME-DECOMP.md`. FPS réf. 26,37
(`xbox_ref_metrics.csv`, fen. eff. 114,085–168,694 s) ; base76 22,5 fps.

| Étage (par trame) | Référence | base76 |
|---|---|---|
| `draw()` renderer (médiane) | 23,7 ms (23,68 ex. t=122,841615) | 26,2 ms (26,22 ex. t=145,113389) |
| `before mirror` | 6 µs/draw → 6,2 ms ×1 041 | 9 µs/draw (+3 µs) |
| mirror wgpu | 16–18 µs/draw → 16,7–18,7 ms | 14–19 µs/draw, méd. 16 (16 µs ex. t=111,027576) |
| draws/frame (ex. slowframe) | 1 041 (t=113,196065) | 1 500 (t=116,362564) |
| FIFO busy RSX | 79,7 % médiane fenêtre (n=11, 70,8–81,5 ; ex. 79,3 % t=145,465789) | 71 % (XBOX-FRAME-DECOMP §base76) |
| vblanks/flip (16,68 ms) | 2,3 (2,29 t=118,147401, 2,33 t=143,172450) | 2,7 (2,70 t=142,698093) |
| `usleep` lr `0x57268` (1/500) | 130 µs (t=112,826535) | 130 µs (t=86,530528) |
| present/fence/submit | 0,00 ms (`renderer per frame`) | 0,00 ms |

**Chemin critique.** Thread RSX occupé 30,2 ms/37,9 ms (80 %) en référence
(XBOX-FRAME-DECOMP §référence : draw 23,7 + autres RSX ~6,5 ; idle 7,7 ms),
dont le mirror (44–49 %). Le PPU attend la RenderQueue : site `0x57268` =
723 éch. ×500 ×130 µs ≈ 47,0 s/57 s (82 %) réf., 814 éch. ≈ 52,9 s/62 s (85 %)
base76 (XBOX-FRAME-DECOMP §PPU) — renderer-bound, pas PPU/SPU-bound.

**Cible.** Modèle `frame = ceil((draw+6,3)/16,68)×16,68` ms (MAE 0,38 vb,
64 fen.) : seuil 2→3 vb à draw ≈ 26,5–27,0 ms (réf. marge 3,4 ms, base76
0,8 ms). 30 fps ⇒ `draw < 26,5 ms` ; 60 fps (1 vb) ⇒ `draw ≤ 10,3 ms`
(−13,3 ms réf., −15,9 ms base76, −60 %). Cible = mirror 16 µs/draw Xbox
(appels wgpu/D3D12) et le `before mirror` dégradé de 3 µs ; present déjà à 0.
