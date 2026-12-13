# RESYNC-BURSTS — `fair-session-gridanchor-hist-0025` B (analyse, aucun run)

217 fenêtres `gridanchor:` (60 ticks), **deux sites confondus** (`a41410d6`/`fc0d1624`) : tid 3808 = tick vblank, tid 1236 = limiteur flip fps-unlock (`0x102`, thread FIFO).

**Vblank** : 149 fenêtres, `k_resync=0` partout, p50 0,29 ms, pas 1,001 s. Le tick ne rate jamais une période.

**Flip** : 68 fenêtres, pas 2,0→2,6 s. `k_resync` compte les appels où `now−deadline ≥ P` (16,683 ms) : grille 59,94 Hz, appels invité à 33–47 ms. Chaque appel arrive ≥1 période après l'échéance → resync sans dormir. Ce n'est **pas** un retard d'1 s : `err` = intervalle d'arrivée (≈gap image) ; `k=60` = 60 appels >P de suite. Menu (57/s) : `k`≈2 ; jeu : `k`=54–60 structurel.

| fenêtre | site | p50 | max | k |
|---|---|---:|---:|---:|
| t=6,80 boot | flip | 31,2 ms | 1 577 ms | 52/60 |
| t=15,85 menu | flip | 7,3 ms | 18 ms | 2/60 |
| t=38,85 pause | flip | 17,8 ms | 2 438 ms | 35/60 |
| t=62,08 jeu | flip | 24,6 ms | 38 ms | 60/60 |
| t=151,30 jeu | flip | 38,5 ms | 60 ms | 60/60 |
| manche entière | vblank | 0,29 ms | ~0,9 ms | 0/60 |

**Croisement `frames.bin`** (4080 recs = 68×60, alignement exact) : fenêtre *i* ↔ recs [60i,60i+60) ; ρ(max, max gap)=1,00. Les 4 gaps >1 s sont de vraies pauses (boot/chargement), présentes au bras A sans gridanchor (6 gaps >1 s des deux côtés).

**Gravité : nulle pour `k=60`.** Régime normal d'un titre ~25 fps sur grille 60 Hz : resync = pas de sommeil, ré-ancrage immédiat. Seuls les `max` >200 ms (10 fenêtres) sont de vraies pauses, déjà dans `frames.bin` A et B.
