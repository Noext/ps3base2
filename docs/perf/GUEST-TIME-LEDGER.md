# GUEST-TIME-LEDGER — temps invité hors `draw()` déjà mesuré (analyse, aucun run)

Sources : `frametimeline.csv` + `frames.bin` + `ps3base.log` (`20261213-0016-pipecache-abba`, `framebudget-hist-0117`, `fifospin-hist-0214/B`). Stable : frame > 60, gap < 200 ms, ≥ 500 draws ; n = 17 944 CSV / 10 159 binaires.

Identité/trame : `gap = production + (prod_last→flip_done)`, résidu médian 0,0000 ms. `production = put_wait + busy_FIFO` ; `draw_span ≈ production` (`pre` 0,07 ms) : la tranche contient déjà les inter-draw. Le « 16–46 ms » de `GUEST-BOUND` comparait gap p90 à `draw` médian ; en distributions le hors-`draw()`(timer) vaut ~11–13 ms médian, ~20–32 ms lent — et il est attribué ci-dessous.

| Poste (ms/trame) | Médiane | Lente ≥50 ms | Source |
|---|---:|---:|---|
| gap flip→flip | 37,3 | 58,5 | CSV `gap_ms` |
| draw corps (timer) | 24,6 | 34,3 | `frames.bin` |
| dont `record` | 17,7 | 26,7 | bin / phases log |
| dont `bind` (+tex/vert/idx ~2,1) | 3,8 | 4,1 | idem |
| `put_wait` famine FIFO | 3,8 (moy 5,2) | 9,6 prod / 0 flip | CSV µs |
| `sema_wait` sémaphore RSX | 0,000 | 0,000 | CSV, 100 % zéros |
| `sync_wait` `texture_pool.sync()` | 0,000 | 0,000 | CSV, 99,8 % zéros |
| `stageu` ⊂ draw | 5,0 | 6,7–13,7 | CSV µs |
| `submit` file GPU | 0,53 | 0,54 | CSV µs |
| `flip_wait` req→done (grille vb) | 4,2 | 5,3 prod / 31,1 flip | CSV |
| `live_flush/fence/present/copy/gpu` | ≤0,03 | ≤0,05 | CSV + bin |
| inter-draw FIFO (soustraction) | ~3 | ~2 | span−timer−put |
| `chunk` (log, 400 draws) | 8,0 ms | — | `wgpu: chunk` |
| audio retards/underruns | 0/0 | — | `cellAudio` |

Lentes : 67 % production (`put_wait` 15,1 ms, busy gonflé), 31 % flip (grille, `stageu` 13,7 ms). Ni `record` (dans `draw()`) ni `put_wait` (~1/3 du hors-draw) ne ferment le trou seuls ; flip_wait + inter-draw déjà nommés. Reste utile à `guestprobe` (`c2fbebb4`, format inchangé : `guestprobe: f=… pre_draw_ms=… inter_draw_ms=… post_draw_ms=… total_ms=…` + fenêtre 60) : découper `busy_FIFO`/trame (corps vs inter-draw) sans soustraction d'agrégats. Aucune autre sonde avant ce résultat.
