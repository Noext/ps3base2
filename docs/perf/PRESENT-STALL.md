# PRESENT-STALL — `flip_wait` 39,1 ms : deux attentes empilées

Analyse seule, `76ae9448`. `flip_wait` couvre tout l'aval du flip, pas la grille.

**Où attend le CPU.** `flip_requested` verrouillé avant `present()` (`lv2/rsx.cpp:231`), synchrone sur le FIFO : submit (`wgpu_backend.cpp:5045`), fence slot suivant (`presenter.cpp:533`, `kFrames=2`), `vkAcquireNextImageKHR(∞):1238`, `vkQueuePresentKHR:1189` ; coquille, `Present1(1)`, `BufferCount=2` (`panel_dx.cpp:614`). Au retour, spin `pending_flip` levée au tick (`rsx.cpp:265,935`), ou `sleep_until_ns` en unlock (`:258`). Tick 16,68 ms (`:893`) et vsync swapchain : deux horloges. Display puis tick : empilement ≈2×16,7+queue ; 17 % des `flip_done` <3 ms après tick. Exclus : fence wgpu (polls non bloquants `:522`) ; grille seule (`nopace` rejeté).

**Variante `presentq3` — un changement.** `PS3BASE_PRESENT_IMAGES=3` seul (`BufferCount` 2→3, `Present1(1)` inchangé) : file plus profonde, `Present1` ne bloque que pleine. Build `presentmode-hist-0157` (`d785c146`) préparée, jamais tournée. Kill-switch : images `=2` = `76ae9448`. Image identique (Fifo, ordre/vblank) ; risque +≤1 trame de latence, guest inchangé.

| Mesure | Avant | Espoir si `presentq3` |
|---|---|---|
| `flip_wait` méd. attente-dom. | 39,1 ms | ≤26 ms (−1 tick) |
| Lentes poolées | 9,8 % | ~6–7 % |
| Cumul draw acquis (−6,3 ms ×0,46) | — | Δgap −2,9 ms ; ≈−19,6 ms/at.-dom. |

**Critère (tous requis).** Δgap apparié ±10 % draws <0, IC95 hors 0 ; Δ≥3 vb <0 ; Δ≥4 vb ≤+0,5 pt ; captures t0/t30/t60 sans tear. Réfutation : `present_wait_us` p50≈0 en A ⇒ file jamais pleine, hypothèse morte.
