# FRAME-MODEL — médiane 39,8 ms (Xbox A/B)

Sources : `bindlayout-session/A|B/ps3base.log`, marche 94–151 s ; `XBOX-FRAME-BUDGET.md`.

## 1. Décomposition (A, médiane)

frame 39,8 = draw 22,0 + busy non-draw 5,7 + idle FIFO 12,1 (busy 69,6 % = 27,7 ms).
`present 0,00` : ni `draw+vblank`, ni draw pur. Idle éparpillé (~245 sleeps/s ≈ 10/image) :
le consommateur FIFO suit le `put` PPU, sans avance durable — recouvrement partiel via la file.
`status: ppu` (marche) : RenderQueue running 8/19, `usleep 141` 11/19 ; `main_thread` bloqué 19/19 :
production par rafales guest, non continue.

## 2. Modèle

PPU `prod→file(put)` → FIFO draw (record 15,48 + tex/ubo 3,83 + vertices 1,77 + reste ≈ 22,0) → submit (<1 ms mesuré) → flip.

- `T_frame = T_draw + T_autre(5,7) + T_idle(12,1)` — mesuré.
- `T_idle = max(0, prod_effective − avance_file − recouvrement)`.
- Inconnues : durée/phase production, avance au `draw_start`, répartition idle, `flip_wait` (confondu dans `wait`).

## 3. Scénarios (médiane)

- (a) draw −6,4 → 15,6 : frame 33,4, seuil touché (~50 % ≤2 vb) ; nul si producteur-bound.
- (b) idle →0 : frame 27,7 (<33,4, marge 5,7) ; ≤2 vb hors spikes (~3 %).
- (c) (a)+(b) : 21,3 ms ; restent les compilations shader (famille 1).

Levier principal : **(b), 12,1 ms**, si la production peut prendre de l'avance (file plus profonde).

## 4. Départage `frames-timeline`

Session `frames-timeline`, médianes calmes dans `frametimeline.csv` (`tools/frametimeline_report.py`) :
`gap_prod_to_draw_ms` signé, `overlap_ms`, `serialisation_ms`, `production_ms`, `draw_ms`, `flip_wait_ms`.

- `overlap≈0`, `serialisation≈12` : séquentiel producteur-bound → (b), pas (a).
- `gap_prod_to_draw≈0`, fort recouvrement, `flip_wait≈0` : draw-bound → (a) suffit.
- `flip_wait` dominant : vblank/GPU — ni (a) ni (b).
