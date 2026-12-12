# FRAME-MODEL — d'où vient la médiane 39,8 ms (Xbox A/B uniquement)

Sources : `bindlayout-session/A|B/ps3base.log` (marche 94–151 s), `XBOX-FRAME-BUDGET.md`.
A : frame 39,78 ms, draw 21,98, `fifo 5s` busy 69,6 %, idle sleeps ≈245/s.

## 1. Relation temporelle

`present 0,00` + `frame complete 0,04` : l'attente n'est pas un `draw+vblank`.
Décomposition exacte par image : **39,8 = 22,0 (draw) + 5,7 (busy non-draw) + 12,1 (idle FIFO)**,
soit `busy 27,7 = draw + reste (flip/décodage/submit)`, `frame−draw = 17,8 = 5,7+12,1`.
L'idle est **éparpillé** (≈10 sleeps/image, ~1,2 ms chacun), pas un bloc final :
le consommateur FIFO rattrape le `put` PPU en cours d'image. Draw et production
se recouvrent partiellement, via la file FIFO, mais le consommateur **ne peut pas
être en avance** : production en retard ⇒ idle, production en avance ⇒ idle→0.
Dumps `status: ppu` (marche A) : `RenderQueue` running 8/19, bloqué `usleep 141`
11/19 ; `main_thread` 19/19 bloqué — le producteur émet par rafales synchrones
au loop guest, il n'est pas un flux continu.

## 2. Modèle minimal

PPU `prod_start→prod_end` (RenderQueue) → file (`put`) → FIFO `draw_start→draw_end`
(record 15,48 + tex/ubo 3,83 + vertices 1,77 + reste ≈0,7 = 22,0) → `submit`
(`wgpuQueueSubmit` <1 ms mesuré) → `flip_req→flip_done`.

- `T_frame = T_busy + T_idle = (T_draw + T_autre) + T_idle` — **mesuré** : 39,8.
- `T_idle = max(0, T_prod_effectif − avance_en_file − recouvrement)` — inconnues :
  durée/phase de production, profondeur d'avance au `draw_start`, répartition de
  l'idle dans l'image, `flip_wait` GPU/vblank (confondu dans `wait` des spikes).
- `drawprof2` confirme record : mirror méd. 18 µs × 1 049 draws/flip ≈ 18,9 ms ≈ record.

## 3. Scénarios (médiane ; départ fixe, pas de remplissage par l'idle)

| Scénario | Médiane | Lecture |
|---|---:|---|
| (a) draw −6,4 → 15,6 | 33,4 ms | seuil touché, ~50 % ≤2 vb ; nul si producteur-bound (l'idle absorbe) |
| (b) idle →0 (prod/draw recouverts) | 27,7 ms | <33,4 avec 5,7 marge ; ≤2 vb sauf spikes (~3 %) |
| (c) (a)+(b) | 21,3 ms | 2 vb confortable ; restent compilations shader (famille 1) |

Leviers : (b) vaut 12,1 ms, (a) 6,4 ms — **(b) est le levier principal**, si la
production peut être mise en avance (file plus profonde) plutôt qu'accélérée.

## 4. Départage : session `frames-timeline`

Lire dans `frametimeline.csv` (rapporteur `tools/frametimeline_report.py`),
**médianes sur frames calmes** : `gap_prod_to_draw_ms` signé, `overlap_ms`,
`production_ms` vs `draw_ms`, `serialisation_ms`, `flip_wait_ms`.
- `overlap≈0`, `serialisation≈12 ms`, `prod_start ≥ flip_done` précédent ⇒
  séquentiel producteur-bound : (a) inefficace, viser (b).
- `gap_prod_to_draw≈0`, recouvrement élevé, `flip_wait≈0` ⇒ draw-bound : (a) suffit.
- `flip_wait` dominant ⇒ vblank/GPU, ni (a) ni (b).
