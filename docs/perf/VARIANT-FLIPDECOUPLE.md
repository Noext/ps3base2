# V2 — découplage vblank + sonde

Base `76ae9448` (`ece7c9ca` + sonde `c96b3134` corrigée), branche
`perf/flipdecouple-probe`, build Harbor `flipdecouple-probe-1815`, aucun run.

Changement unique : en `GOWA_FPS_UNLOCK=1`, `sleep_until(next_flip)` +
`flip_done` quittent le thread FIFO pour un thread dédié (file bornée 2,
même grille, même ordre). `PS3BASE_FLIP_DECOUPLE=0` restaure l'inline.
Rendu inchangé (`presenter`, `gcm_post_flip`, fences).

Sonde : sentinelle `sessionframes`, `GOWA_SLOW_FRAME_MS=0`,
`frametimeline.csv` flushé par ligne, `frames.bin`.

Attendu : `flip_wait` médian ↓, `overlap` ↑, `serialisation` ↓,
histogramme ≥50 ms ↓, fps apparié ≠. Risque : `flip_done` retardé ≤1
période (trame vue une période plus tard par le guest ; pas de tearing,
aucun submit anticipé) — captures t0…t120 à contrôler.
