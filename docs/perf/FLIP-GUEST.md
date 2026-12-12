# FLIP-GUEST — publication ≠ blocage guest (Xbox A/B)

## Chemin du flip

Méthode 0xE920/0xE924 → `context_attribute(0x102)` sur le thread FIFO
(`lv2/rsx.cpp:231,241,265,935`) : `gpu::rsx::present()` soumet (Vulkan :
`vkQueueSubmit`+`vkQueuePresentKHR`, fence de slot attendue au `begin_frame`
suivant, `kFrames=2` ; wgpu : `flush_all_live`, readback en anneau de 3, poll
non bloquant), puis `gcm_post_flip()` réveille le thread guest
« gcm callbacks » (compteur plafonné à 4, handler OPD hors FIFO).
`flip_done()` — reports, timestamp, événement bit 4 vers `_gcmQ` drainée par
`_gcm_intr_thread` (bloqué en receive 130, 19/19 snapshots A) — n'arrive qu'au
vblank suivant en config verrouillée (`pending_flip`, FIFO en spin), ou après
`sleep_until` grille refresh en mode débloqué (`GOWA_FPS_UNLOCK=1`, cas Xbox).
Le handler flip part donc avant `flip_done`, jamais après publication.

## Preuves (94–151 s, A/B)

`present 0,00`, fence 0,00 (FRAME-MODEL) ; submit-exit → `frame published`
médiane 0,77/0,80 ms ; published → prochain submit-enter 38,0/37,1 ms ≈
période complète 39,8 ms, → prochain chunk 17–19 ms : aucun rebond
post-publication. La production part en rafales (`main_thread` bloqué 19/19,
RenderQueue en `usleep` 130 µs ~13/s, idle FIFO 12,1 ms/image éparpillé) ;
paquets flip : 6,6–10,7 % du busy FIFO.

## Levier et risque

(iii) : publier plus tôt ne gagne rien (≈0,8 ms). Seul reliquat (ii) : en
config verrouillée, découpler `pending_flip` du thread FIFO (achèvement au
vblank sans spin) laisserait le guest produire une trame d'avance dans
l'anneau ; risque décalage d'une trame/tearing si le buffer est réutilisé
avant fence, et sémantique du sémaphore flip. Sur Xbox débloqué, le guest est
déjà libre : le levier (b) est la production guest, pas la présentation.
