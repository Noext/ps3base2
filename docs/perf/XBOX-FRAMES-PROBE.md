# XBOX-FRAMES-PROBE (BUILD only, aucun run)

Branche `perf/sessionframes` depuis `76ae9448` (=`c36ba73b`).
Artefact : `/root/Dev/ps3/artifacts/xbox/ps3base_uwp-frames-timeline-1641.dll`.

## Armement

Sentinelle `LocalState\sessionframes` (patron `probe_gpu`,
`uwp_entry.cpp:ps3base_uwp_main`) : `GOWA_SESSION=1`,
`GOWA_SESSION_DIR=<writable>\session`, `GOWA_FRAMETIMELINE=1`,
`GOWA_SLOW_FRAME_MS=33` (vs 50 forcé), `GOWA_CRITPATH=0`, log
« sessionframes armed: frames.bin + slowframe>=33 ms ».
`session::begin()` (`session.cpp:27`) crée le dossier. Aucun
chunk/rendu/bindlayout touché ; sans sentinelle, une branche/hook.

## Sorties (`<writable>\session\`)

- `frames.bin` (existant) : `GFRM1`, recs 80 o (`rsx_renderer.cpp:5766`) :
  t,gap,draw,tex,vertices,indices,bind,record,copy,complete,present,
  fence,gpu,draws,skipped,uploads,upload_kb,pipelines,copies.
  **Limite** (`frames_report.py` f650e649, `presenter.cpp:544,557`) :
  fence/gpu = Vulkan only, **toujours 0 en D3D12**. Inutilisables.
- `frametimeline.csv` (nouveau, `frametimeline.cpp`) : 1 ligne/image,
  `steady_clock` ns unique. Bruts : prod_first/last, put_first/last(+ns),
  draw_first/last, submit_begin/end, flip_req, present_done, flip_done,
  vb_before/after, packets, draws. Dérivés ms : production,
  guest_put_span, draw, gap_draw_to_submit, submit_span, present_tail,
  gap_submit_to_flipreq, flip_wait, vblank_align, vblank_lag, gap.
  Attentes µs : `put_wait_us` (`idle_wait` `lv2/rsx.cpp:525`, `get==put`),
  `sema_wait_us` (`semaphore_wait:306`/`0x68`), `sync_wait_us`
  (`TextureDecodePool::sync` `rsx_renderer.cpp:1857`),
  `stageu_us` (`stageu_flush` `wgpu_backend.cpp:298`), `submit_us`
  (submit final `:5045`), `live_flush_us` (=0 en 76ae, réservé).
  `sum_segments_ms`=put+sema+sync+draw+flip_wait ; `residual_ms=gap−somme`.
- `frametimeline-summary.txt` : gaps <33,4 / 33,4–50 / ≥50 ms + p50…p99.

## Threads / insertions

FIFO unique : consommation+draw(t0/t2 `rsx_renderer.cpp:5556`)+submit+
flip demandé (`lv2/rsx.cpp:494/335` → `present:5657` →
`wgpu::present_frame:5002`). Vblank séparé (`:852`, `flip_done:177`).
Guest PPU séparé : `put` sans hook d'écriture = poll (borne sup.).
Pas de thread renderer distinct en UWP à ce commit ; submit = file CPU
`wgpuQueueSubmit`, aucun timestamp GPU.

## Lecture / procédure

put↑=guest lent ; sema/sync↑=attente mot/décodage ; draw bas +
gap_draw_to_submit↑=trou CPU stageu/submit ; flip_wait≈align= vblank
(16,7 ms) ; residual≈0 sur spikes = trou couvert, sinon segment à nommer.
Session : déployer, sentinelle, jouer, récupérer
`session/{frames.bin,frametimeline.csv,summary}`+log, supprimer
sentinelle, redémarrer (=`c36ba73b`).
