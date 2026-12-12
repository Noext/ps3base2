# XBOX-FRAMES-PROBE (BUILD only, aucun run)

Branche `perf/sessionframes` depuis `76ae9448`. Artefact :
`/root/Dev/ps3/artifacts/xbox/ps3base_uwp-frames-timeline-1812.dll`
(md5 `3bd75e20fa7dbc254872814295e9c7da`, 67 847 315 o).

## Armement

Sentinelle `LocalState\sessionframes` : `GOWA_SESSION=1`,
`GOWA_SESSION_DIR=<writable>\session`, `GOWA_FRAMETIMELINE=1`,
`GOWA_SLOW_FRAME_MS=0` (17:56 : 1 183 `slowframe`/56 s perturbaient
la mesure ; `frames.bin` = source par image), `GOWA_CRITPATH=0`.
Preuves : `sessionframes armed` (`session/ps3base.log`),
`csv … header written` au premier hook. Dossier créé par
`session::begin()`, re-créé avant `fopen` ; échec loggé.

## Sorties (`<writable>\session\`)

- `frames.bin` : `GFRM1`, recs 80 o — t,gap,draw,tex,vertices,indices,
  bind,record,copy,complete,present,fence,gpu,draws,skipped,uploads,
  upload_kb,pipelines,copies. fence/gpu = **0 en D3D12**.
- `frametimeline.csv` : 1 ligne/image, `steady_clock` ns unique.
  En-tête et chaque ligne flushés (chaque flip), summary /600. Colonnes : frame,buffer,flip_seq,
  prod_first/last_ns, put_first/last, draw_first/last_ns,
  submit_begin/end_ns, flip_req_ns, present_done_ns, flip_done_ns,
  vb_before/after_ns, packets, draws ; ms : production,
  guest_put_span, draw, gap_draw_to_submit, submit_span, present_tail,
  gap_submit_to_flipreq, flip_wait, vblank_align, vblank_lag, gap ;
  µs : put/sema/sync_wait, stageu, submit, live_flush.
- `frametimeline-summary.txt` : buckets <33,4 / 33,4–50 / ≥50 ms + p50…p99.

Overhead : 0 log/image, `slowframe` off ; sans sentinelle, 1 branche/hook.

## Lecture / procédure

put↑=guest lent ; sema/sync↑=attente/décodage ; gap_draw_to_submit↑
=trou CPU ; flip_wait≈vblank (16,7 ms) ; residual≈0 = couvert.
Déployer, sentinelle, jouer, récupérer `session/*`, retirer la
sentinelle, redémarrer. Correctif 17:56 : drapeau paresseux (gelé
au chargement DLL → CSV 0 o avant), flushé.
