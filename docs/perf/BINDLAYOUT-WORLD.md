# bindlayout vs base76 — monde Linux (RADV)

A = base76 `0db9c388`, B = bl76-bindlayout `4ac42364`, builds frais
`out-mc/ppu`. Env `WGPU=1 BG_CACHE=1 LEDGER_PROBE=1`, disque mc-port
seed 42. Boucle fermée `INPUT_CMD`, marche `ly-` 60 s, captures
t0/t30/t60/t65, runs dos-à-dos. Les deux atteignent le monde (rc=0),
0 crash, 0 erreur wgpu/validation.

Fenêtre marche : ~230 k draws A, ~225 k B.

| µs/draw | A | B | Δ |
|---|---|---|---|
| mirror | 23,84 | 21,41 | −2,43 (−10 %) |
| p50 / p95 | 22,9 / 30,7 | 20,8 / 26,2 | −2,1 / −4,5 |

`bind_for` : uniform 0,87→0,91 ; units 1,58→1,35 ; upload 0,19→0,13 ;
cachekey 0,02→0,00 ; set 0,02→0,03. `bind cost` = 0,0 des deux côtés.

Captures : >99,4 % non-noires, magenta 0,0, monde texturé, icônes
inventaire correctes, aucune texture noire ni unité manquante
repérée. PSNR 19,6/14,5/13,3 dB non interprétable : pages
`HOW TO PLAY` différentes A/B, caméra dérivée, monde flouté derrière
le tutoriel. Cohérence sémantique vérifiée, pas pixel-à-pixel.

Xbox : gain directionnel cohérent, pas de régression visuelle
bloquante. GO sous réserve d'une capture HUD propre si pixel-diff
exigé.
