# Record — composition (16,5 ms/image)

Analyse statique des logs `precreate-session/A|B`. Aucun run.

## 1. Définition

`phase[6]` (`rsx_renderer.cpp:4947`→`6072`) : après lookup pipeline,
`begin_pass`/`guard_sampled` inclus, jusqu’à `wgpu::draw`. B médian
17,4–18,3 ms, A 24–26 ms ; 1 091 draws/frame (B) / 1 291 (A), non
comparables. Mirror 16 µs/draw (B) × ~1 100 ≈ le total.

## 2. Appels wgpu/draw

- `SetPipeline` 0–1, élagué `:5932` ; 0,00 µs mesuré.
- `SetBindGroup` (hit) 1 — 0,07–0,11 µs.
- `SetVertexBuffer` ×1 entrelacé `:6058` — différé au draw ; ≤0,3 µs.
- `SetIndexBuffer` `:6120` — 0,000 µs.
- `SetBlendConstant` 0–1, élagué `:6195` ; 0,000 µs.
- `DrawIndexed` `:6207` — différé ; ≈0 en record.
- `QueueWriteBuffer` ~0 — stage CPU, 1 flush/trame.
- `DevicePoll` 0 (pollless) — créations ≈0 en régime.

`bind_for` 6,04 µs/draw (37 %) : uniform 2,30 + units 1,18 + cachekey
0,26 + set 0,10 — **CPU pur**. `chunkpost` 6,66 µs/draw (40 %) :
`End+Finish+Submit`/chunk 400 (Finish 76 %). Reste ≈3,6 µs/draw :
`begin_pass`+`guard_sampled`. Barriers aux seules transitions.

## 3. Leviers

Testés, sans gain : polls (artefact) ; chunk 800 (record ↓, 3 vb
57 %) ; écritures uniform (≤0,5 µs/draw) ; réuse contenu (≤0,3) ;
bind group dynamique (0,52→10,1 ms/draw, réfuté). Non testés :
mémos VB/IB/BG (`statememo`, ≤0,4 µs/draw) ; saut de passes
(`clearless`, 0,3–0,5 ms/image) ; moins de draws (~16 µs/draw) ;
court-circuit `guard_sampled` (0–3,6 µs/draw).

## 4. Variante recommandée

**`clearless` seul** (`0a8dd578`, kill-switch `PS3BASE_CLEARLESS=0`).
Gain borné ≤0,5 ms/image (~3 %), pixel nul si draw plein écran.
Preuve : Xbox appariée, `record` médian + passes, readback identique ;
rejet si Δ <0,2 ms ou pixel ≠.
