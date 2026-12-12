# bindlayout × cache — D3D12 RYZEN9-VM (12/12/2026)

VM virtio RX 6600, backend 4, rejeu 3 470 draws, `WGPU/LEDGER/CALL_PERF=1`,
3 reps (0 jetée), 12 lancements entrelacés. A `651e6005…`, B `1d33c005…`.
Médianes chaudes, µs/draw.

| cfg | p50/p95 | wall ms | draw | bind | bgent | create/set |
|---|---|---|---|---|---|---|
| A ON | 13/35 | 22,3 | 24,6 | 6,5 | 44* | 0,069/1,0 |
| B ON | 6/16,5 | 14,8 | 15,9 | 3,5 | 14,8 | 0,069/1,0 |
| A OFF | 33/62,5 | 44,9 | 48,9 | 28,8 | 44* | 1,0/1,0 |
| B OFF | 14/36 | 26,0 | 27,8 | 14,6 | 14,8 | 1,0/1,0 |

\*legacy. `bgcreate` B OFF : 11,1.

**Réponse : gain sans cache, amplifié** (Δp50 −7 ON, −19 OFF ;
Δbind −3,1 ON, −14,2 OFF). OFF = création/draw des deux côtés :
le groupe B (14,8 entrées) coûte ~11 µs contre 28,8 de `bind` A —
layout réduit moins cher par création, pas qu'au hit.

UWP : `uwp_entry` (`93107cdb…`, identique A/B) force `BG_CACHE=1` ;
ON mesuré = défaut Xbox. `LEGACY_LAYOUT` absent (variantes ON).
12/12 rc 0, zéro erreur. Risque Xbox : nul ici.
Limites : virtio (absolus non transposables), rejeu seul.
