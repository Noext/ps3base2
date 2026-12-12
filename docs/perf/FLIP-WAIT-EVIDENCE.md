# FLIP-WAIT-EVIDENCE — `76ae9448`

**Verdict :** grille en moyenne, **non alignée par image**. Fence absente du code ; swapchain Fifo possible, non prouvée.

**Code.** `rsx.cpp:265-266` spin sur `pending_flip`, levée `:935` par `vblank_thread` (`sleep_until_ns`, 16 683 333 ns, `:862-893`) : tick logiciel 59,94 Hz, pas vsync Xbox. Sessions : `GOWA_FPS_UNLOCK=1` → `:252-263` `sleep_until_ns(next_flip)`, `pending_flip` jamais armé. `wgpu_backend.cpp` : submit `:5045`, `SurfacePresent` Fifo `:3205,5328`, polls non bloquants `:522`, `OnSubmittedWorkDone:552` = recyclage ring seul.

**Logs** (7 sessions, marche 90–160 s) : sonde vblank moy. 16,68–16,69 ms, 2,1–2,4 vb/flip. Gaps slowframes méd. 53–70 ms ; distance au multiple de 16,68 ms : méd. 2,4–3,6 ms. `present=fence=0` sur 1 010 slowframes, `present` renderer 0,00 ms, zéro stamp GPU.

**Trancher** (`vblanksync-2316`/GVBS1) : grille = `attendu_vblank_us≤0`, pré/post <1 ms ; fence = `attente_post_submit_us≥3 ms` + `attendu>1000 µs` ; swapchain = post long, `attendu≤0`, `nb_vb≥3`.

| Hypothèse | Signature | Données | Verdict |
|---|---|---|---|
| Grille vblank | tick respecté, attendu≤0 | moy. 16,68 ms, dispersion ±3 ms | moyen oui, image non |
| Fence GPU | post long, attendu>0 | 0/1 010, aucun poll bloquant | improbable, non mesurée |
| Swapchain Fifo | post long, relâche au tick | Fifo `:3205`, getfail absent | possible |
