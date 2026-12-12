# RUN-AHEAD — trame d'avance : producteur-bound, seul le découplage flip aide

## Anneau : mémoire guest, pas de file hôte

`rsx.cpp:620-625,848` : le FIFO suit `put` (`ctrl+0x40`) → `get` (`+0x44`) en mémoire guest mappée iomap 1 Mo (`97-109,1117-1122`) ; le contexte hôte 3 Mo (`1009-1014`, `_gcmQ` `0x20` :1040) ne contient ni commandes ni queue. `_cellGcmInitBody` est un stub (`cellGcmSys.cpp:94-99`) : taille et wrap sont choisis par libgcm guest. Aucun contrôle hôte « ring plein ».

## Ce qui sérialise

- **Guest (principal)** : `MainThread` running 37/37, jamais bloqué en marche (GUEST-WAITS) ; `RenderQueue` poll le ring vide (usleep 130 µs, `0x57268`), kick ~1×/flip puis attente d'événement (`0x57a70/0x57d34`, RENDERQUEUE-WAIT). Il *peut* poster pendant le drain, mais au rythme calcul+polls : l'idle FIFO 12,1 ms = `put` tardif.
- **Hôte (FIFO seul bloqué, guest libre)** : Xbox débloqué, `sleep_until_ns` 4,46 ms/image sur le thread FIFO (`258`, FLIP-WAIT-ARBITRAGE) ; verrouillé, spin `pending_flip` (`265-266`). Handler flip posté avant (`241`). Sémaphore `0x68` : 0 wait/57 fenêtres (FIFO-SEMAPHORE). Fence presenter 0,00 ms, `kFrames=2` (`presenter.cpp:51,524-537`).

## Verdict

**(c) d'abord** : agrandir l'anneau (a) exigerait de patcher l'init guest et son masque de wrap — non simple, inutile si le `put` est tardif. **(b) borné ≤4,46 ms** : sortir `sleep_until`+`flip_done` du FIFO vers le thread vblank (comme le verrouillé `:935-936`), pour dessiner la trame suivante déjà postée. Gain théorique si production résolue : 39,8 → 27,7 ms ; réaliste ≤4,5 ms. Risque : +1 trame de latence, sémantique `_gcmQ` bit 4 (`201`).

Signature `frametimeline` (`tools/frametimeline_report.py:266-285`) : `gap_prod_to_draw_ms` < 0, `serialisation_ms` → 0, `overlap_prod_cov_pct` ↑, `put_wait_us` ↓.
