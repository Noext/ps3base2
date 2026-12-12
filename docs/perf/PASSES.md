# Passes — coût par passe (base76, 12/12)

> **Note réalignement (12/12)** : les structures décrites ici (`LivePass`,
> `PendingClear`, `guard_sampled_before_draw`, `live_flush_pass`, passes
> multiples par cible) sont celles de `perf/base76` (`0db9c388`),
> **absentes de `76ae9448` (`c36ba73b`, référence Xbox)** — voir
> `ARCH-ALIGNMENT.md`. Ne pas appliquer les devis ci-dessous à la référence.


Modèle (`wgpu_backend.cpp` :1894) : passe vivante par `(color,depth)` ;
bascule = pointeur seul. Réouverture : première du segment, après
`clear()` (→`loadOp`, :6462), ou flush forcé (texture partagée
:1712/:1735/:2045). `live_flush_pass` (:1612) = End+Finish+Submit ;
frontières chunk (:6321), `present_frame` (:6651). `passes==submit`.

RADV mesuré ce jour (sonde `PS3BASE_PASSES_PROBE`, bac `perf-alloc`,
1 157 draws/tr., 52 trames chaudes) ; `lg_ck_*` jamais alimenté :

| réglage | passes/tr. | flushs/tr. | total/flush | µs/passe |
|---|---:|---:|---:|---:|
| non posé | 15 | 1 | 7 383 µs/tr. | 492 |
| 400 | 18 | 4 | 8 840 µs/tr. | 491 |
| 150 | 23 | 9 | 9 475 µs/tr. | 412 |

Ventilation : **Finish 76 %, Submit 24 %, End+Begin <1 %**. Non posé :
chunkpost 0,00, tout en `present`. Xbox 400 : chunkpost 6,66 µs/draw
(`MIRROR-BREAKDOWN`), ~18 passes (proxy D3D12) → **385-447 µs/passe**.

Réductions :

1. **Chunk 400→150** : D3D12 vérifié −1,58 µs/draw net malgré
   +5 passes/tr. ; borne Xbox −1,1 à −1,6 µs/draw. Pixel nul (PPM
   identique) : seul gain prouvable Linux sans changer un pixel —
   mais flush RADV +0,55 µs/draw, gain via `prof`. Valider console.
2. **Batcher les submits** (1 appel, N buffers) : borne haute
   17×112 µs ≈ **1,6 µs/draw**, →~0 si Submit ∝ liste. Ordre
   conservé : pixel-identique prouvable en rejeu. Risque faible.

Limites : logs Xbox bruts absents ; passes Xbox = proxy D3D12.
