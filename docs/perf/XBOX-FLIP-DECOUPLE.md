# XBOX-FLIP-DECOUPLE — attente vblank hors FIFO

Base `76ae9448` (= `c36ba73b`), branche `perf/flipdecouple`, kill-switch `PS3BASE_FLIP_DECOUPLE=0`, artefact `flipdecouple-<HHMM>` (Harbor, aucun run).

## Mécanisme

En débloqué (`GOWA_FPS_UNLOCK=1`), le FIFO attend ~4,46 ms/image sur `sleep_until_ns(next_flip)` (`rsx.cpp:258`), pas sur `pending_flip` (branche morte) — compté busy dans le paquet flip (FIFO-NONDRAW). `present()` et `gcm_post_flip()` sont déjà faits ; ne restent que sleep + `flip_done()` (reports, timestamp, événement bit 4).

Découplage : le FIFO pose `(buffer, deadline)` dans une file bornée à 2 (grille `next_flip` sous le même mutex, même période) et retourne ; un thread `RSX FlipDone` dort jusqu'à la deadline puis appelle `flip_done()` dans l'ordre. File pleine : backpressure (le FIFO attend), jamais de complétion inline hors ordre. Log `flipdecouple` toutes les 300 flips.

## Sûreté

Aucun rendu touché : `presenter`, `gcm_post_flip`, fences `kFrames=2` inchangés. La file (≤2) ne dépasse pas les slots en vol ; la réutilisation reste gardée par l'ordre FIFO + slot presenter. Mode verrouillé (`GOWA_FPS_UNLOCK=0`) : `pending_flip` inchangé. `flip_done` garde les mêmes effets, seulement différés.

## Risque

Événement bit 4 / timestamp `flip_done` retardés de ≤1 période : le guest qui scrute ce champ voit le flip un cycle plus tard, image inchangée. Aucun tearing possible (aucun submit anticipé). Gain nul si producteur-bound (FLIP-GUEST).

## Signature attendue

`frametimeline.csv` : `flip_wait_ms` ↓, `overlap_ms` ↑, `serialisation_ms` ↓ si la trame suivante est déjà dans l'anneau ; `fifo 5s` flip % ↓ à draw constant. Fps : inchangé si producteur-bound (borne ≤4,46 ms) ; +~10 % seulement si le FIFO limitait.
