# bindlayout vs base76 — parcours monde Linux (RADV)

A = base76 `0db9c388`, B = bl76-bindlayout `4ac42364`, builds frais
`out-mc/ppu` (sha256 `8e01837a…` / `4b7d5071…`). Env `WGPU=1
BG_CACHE=1 LEDGER_PROBE=1`, disque mc-port seed 42. Boucle fermée
`INPUT_CMD`, marche `ly-` 60 s, captures t0/t30/t60/t65. Runs dos-à-dos
16:53–16:58, load ~7–12. Les deux atteignent le monde (rc=0), 0 crash,
0 erreur wgpu/validation.

Fenêtre marche (walkmark) : ~230 k draws A, ~225 k B.

| µs/draw | A | B | Δ |
|---|---|---|---|
| mirror | 23,84 | 21,41 | −2,43 (−10 %) |
| p50 / p95 | 22,9 / 30,7 | 20,8 / 26,2 | −2,1 / −4,5 |
| prof / tail | 21,26 / 2,57 | 19,17 / 2,24 | −2,09 / −0,33 |

`bind_for` : uniform 0,87→0,91 ; units 1,58→1,35 ; upload 0,19→0,13 ;
cachekey 0,02→0,00 ; set 0,02→0,03. `bind cost` create/set/poll/scope
= 0,0 des deux côtés.

Captures : >99,4 % non-noires, magenta 0,0, monde texturé des deux
côtés, icônes inventaire correctes — aucune texture noire ni unité
manquante repérée à l'œil. PSNR 19,6/14,5/13,3 dB non interprétable :
les pages `HOW TO PLAY` diffèrent entre A et B et la caméra dérive ;
le monde reste flouté derrière le tutoriel. Cohérence sémantique
vérifiée, pas pixel-à-pixel.

Xbox : gain directionnel cohérent avec le replay, pas de régression
visuelle bloquante. GO, sous réserve d'une capture HUD propre si un
pixel-diff est exigé.
