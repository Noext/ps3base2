# FLIP-REPORT-TIMING — rapport à present : gain non prouvé, risque réel

## Code

Paquet flip 0x102 (FIFO) : `present()` :231, `gcm_post_flip()` :241 (handler guest immédiat, thread « gcm callbacks », plafond 4/run). Ensuite seulement l'attente : grille `sleep_until` débloqué :257-262 ; spin `pending_flip` verrouillé :265-266, levée au vblank :935. `flip_done()` :177-202 écrit statut tête+timestamp+buffer, efface reports, `send_event(bit 4)` :201 sur `_gcmQ`, drainée par `_gcm_intr_thread` (receive 130). Handler tôt, rapport tard : deux canaux distincts.

## Logs A/B (débloqué)

Zéro ligne flip_done/`_gcmQ`/report ; seul `rsx: flip` 1/60 (24,8/24,3 par s). `frame published` = readback wgpu retardé ≥1 trame (`wgpu_backend.cpp:7047`) : compteur incompatible (3631 vs 4441), inutilisable pour dater present. Régime : published→final bind méd. 16,3 ms (A seul), →submit-enter ≈ période (34–39 ms). Dumps 3 s : `_gcm_intr` bloqué 97/97, `MainThread` running 37/37 — il attend la file, non prouvé bloquant.

## Verdict

Avancer le rapport à present ne touche que reports/bit 4 ; le handler est déjà posté. Retard = reste de grille ≤16,68 ms (verrouillé) ou busy flip ≤4,46 ms (débloqué). Producteur-bound ⇒ gain ≈0, sauf scrutation tête/bit 4 invisible aux logs de 3 s. Risque : buffer réutilisé avant fence `kFrames=2` (`presenter.cpp:51`), corruption/tearing.

## flipdecouple

Distinct et opposé : `perf/flipdecouple` (`ece7c9ca`) sort sleep+`flip_done` du FIFO vers un completer, même deadline, rapport inchangé. Avancer le rapport déplace la deadline. Composables mécaniquement, à mesurer séparément : flipdecouple d'abord (prêt, aucun run).
