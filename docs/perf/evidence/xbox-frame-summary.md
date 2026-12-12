# Xbox — découpage final de la trame (référence vs base76)

Sources : `xbox-frame-lines.md` (lignes horodatées, logs `run2-ref/ps3base.log`
réf. `c36ba73b`, fen. 112,8–169,8 s ; `run-base76/ps3base.log`, fen.
86,5–148,5 s) et `docs/perf/XBOX-FRAME-DECOMP.md`. FPS réf. 26,37
(`xbox_ref_metrics.csv`, fen. eff. 114,085–168,694 s) ; base76 22,5 fps.

| Étage (par trame) | Référence | base76 |
|---|---|---|
| `draw()` renderer (médiane) | 23,5 ms (23,68 ex. t=122,841615) | 26,2 ms (26,22 ex. t=145,113389) |
| `before mirror` | 6 µs/draw → 6,2 ms ×1 041 | 9 µs/draw (+3 µs) |
| mirror wgpu | 16–17 µs/draw → 16,7–17,7 ms | 14–16 µs/draw (16 µs ex. t=111,027576) |
| draws/frame (ex. slowframe) | 1 041 (t=113,196065) | 1 500 (t=116,362564) |
| FIFO busy RSX | 79,5 % agrégé (79,3 % t=145,465789 ; 79,7 % t=150,466641) | 71 % (XBOX-FRAME-DECOMP §base76) |
| vblanks/flip (16,68 ms) | 2,3 (2,29 t=118,147401, 2,33 t=143,172450) | 2,7 (2,70 t=142,698093) |
| `usleep` lr `0x57268` (1/500) | 130 µs (t=112,826535) | 130 µs (t=86,530528) |
| present/fence/submit | 0,00 ms (`renderer per frame`) | 0,00 ms |

**Chemin critique.** Thread RSX occupé 30,5 ms/38,3 ms (80 %) en référence
(XBOX-FRAME-DECOMP §référence : draw 23,5 + autres RSX ~7,0 ; idle 7,9 ms),
dont le mirror (44 %). Le PPU attend la RenderQueue : site `0x57268` =
723 éch. ×500 ×130 µs ≈ 47,0 s/57 s (82 %) réf., 750 éch. ≈ 48,8 s (86 %)
base76 (XBOX-FRAME-DECOMP §PPU) — renderer-bound, pas PPU/SPU-bound.

**Cible.** Modèle `frame = ceil((draw+6,3)/16,68)×16,68` ms (MAE 0,38 vb,
64 fen.) : seuil 2→3 vb à draw ≈ 26,5–27,0 ms (réf. marge 4,3 ms, base76
1,6 ms). 30 fps ⇒ `draw < 26,5 ms` ; 60 fps (1 vb) ⇒ `draw ≤ 10,3 ms`
(−12,4 ms réf., −15,1 ms base76, −59 %). Cible = mirror 16 µs/draw Xbox
(appels wgpu/D3D12) et le `before mirror` dégradé de 3 µs ; present déjà à 0.
