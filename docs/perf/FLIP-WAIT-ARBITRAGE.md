# FLIP-WAIT — arbitrage `pending_flip` vs `sleep_until`

## Verdict

Le FIFO attend ~4,46 ms/image en Xbox sur `sleep_until_ns` (`rsx.cpp:258`), jamais `pending_flip`. Le guest est libre : handler posté avant (`241`).

## Preuve

- `0x102` : `present()` `231`, `gcm_post_flip()` `241`, branche unlock `252-263` : `sleep_until_ns(next_flip)` `258` si en avance, puis `flip_done` `262`. `pending_flip` + spin `265-266` seulement si `!fps_unlock_active()` (`fps_unlock.cpp:168`) ; levée par le thread vblank `935-936`.
- `GOWA_FPS_UNLOCK=1` (`fps_unlock.cpp:51-57`) : cible = refresh guest (`170-176`).
- Comptage : `x0` `727` → `dx` `776` → kind flip `844-847`. Busy, jamais idle.
- Logs A/B 94-151 s : ligne 2 `GOWA_FPS_UNLOCK=1` ; flip médian 11,2 % A / 7,2 % B ; période 39,76/39,91 ms. 11,2 % × 39,78 = 4,46 ms ✓.

## Conséquence levier

Déplaçable hors FIFO : après `231/241` ne restent que sleep + `flip_done` (`177-202`) ; le verrouillé fait déjà ce découplage (`935`). Borne ≤ 4,46/2,87 ms ; gain fps seulement si la trame suivante est en anneau — FLIP-GUEST suggère producteur-bound, à prouver via `frametimeline`. À corriger : FIFO-NONDRAW §2, FLIP-GUEST l.13-14.
