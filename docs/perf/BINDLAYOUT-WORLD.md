# bindlayout vs base76 — monde Linux (RADV)

A = base76 `0db9c388`, B = bl76 `4ac42364`. Marche `ly-` 60 s,
captures t0/t30/t60, `WGPU=1 BG_CACHE=1 LEDGER_PROBE=1`.

**RTX 4060 / PC Maxime / noext (interdit depuis 16:15, relatif
seulement)** — manche tolérée seq11, dos-à-dos, rc=0 des deux
côtés, 0 crash, monde atteint. Fenêtre marche ~230 k draws A,
~225 k B : mirror 23,84→21,41 µs/draw (Δ −2,43, −10 %), p50/p95
22,9/30,7→20,8/26,2. `bind_for` units 1,58→1,35, upload 0,19→0,13.
Captures >99,4 % non-noires, magenta 0, monde texturé, aucune
unité manquante repérée.

**Harbor RX 6600, mesure claim** (`perf-alloc`, libéré après runs)
— base76 rc=0 en 1 essai ; bl76 : 2 SIGSEGV en chargement
(`wgpu::draw`, `_Rb_tree_increment`) sur 4 essais, puis rc=0 au
4e. Manche réussie : 0 crash, monde atteint, captures >99,5 %
non-noires, magenta 0, terrain texturé sous overlays tutoriel.
Δ mirror non concluant sous charge bac (load 80–130, draws
83 k vs 122 k) : 174,92→222,41 µs/draw.

**Verdict Xbox : BLOQUÉ.** Gain RTX encourageant, mais crash
reproductible bl76 Harbor à investiguer avant A/B Xbox.
