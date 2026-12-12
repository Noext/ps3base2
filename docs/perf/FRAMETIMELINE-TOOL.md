# FRAMETIMELINE-TOOL — rapporteur par image (outillage, aucun run)

`tools/frametimeline_report.py` lit `frametimeline.csv` (une ligne/image :
`prod_start/end`, `draw_start/end`, `flip_req`, `flip_done`, `vblank_tick` ;
suffixes `_ms/_us/_ns/_s/_ticks`, alias tolérés, dérivées recoupées si
fournies). `frames.bin` n'est pas lu.

Sorties : histogramme des gaps `<33,4 / [33,4,50) / ≥50 ms`, médiane/p95/p99/max
par delta, décomposition moyenne, poste dominant des frames `≥33,4 ms`
triées, recouvrement production/draw. JSON + Markdown + CSV annoté.

```
python3 tools/frametimeline_report.py frametimeline.csv --check \
  --json out.json --markdown out.md --csv annotated.csv
```

Vérifié : `tools/test_frametimeline_report.py` (CSV synthétique calculé à la
main : sérialisation, recouvrement, flip tardif ; exit 2 absent, exit 1
`--check` KO). Hypothesis : une seule horloge monotone pour tous les
horodatages. Limites : biais d'horloge inter-threads indétectable, gaps
signés (négatif = recouvrement), `vblank_align` = distance au tick déclaré,
quantification d'entrée héritée par les percentiles.

**CSV factice — refus `--check` (exit 1)** : en-tête incomplet (colonnes
brutes requises `prod_start/prod_end/draw_start/draw_end/flip_req/flip_done`
absentes), colonne brute présente mais sans aucune valeur numérique, ou
cellule vide sur une colonne requise : `Coherence: KO` avec
`en-tete incomplet`, jamais « Coherence OK ». Sans `--check`, exit 0 si
lisible. Test : fixtures `factice_*` (frame seul, en-tête inconnu, flip
absent, valeurs vides) dans `tools/test_frametimeline_report.py`.

## Sonde sessionframes (`frames-timeline-1641`, `perf/sessionframes` c96b3134)

En-tête exact de `runtime/src/frametimeline.cpp` (virgule ; horodatages
`steady_clock` en **ns** entiers, dérivées en **ms** à 3 décimales, attentes
en **µs** entiers) — les noms ci-dessous sont les seuls attendus, dans cet
ordre (39 colonnes) :

```
frame,buffer,flip_seq,prod_first_ns,prod_last_ns,put_first,put_last,put_first_ns,put_last_ns,draw_first_ns,draw_last_ns,submit_begin_ns,submit_end_ns,flip_req_ns,present_done_ns,flip_done_ns,vb_before_ns,vb_after_ns,packets,draws,production_ms,guest_put_span_ms,draw_ms,gap_draw_to_submit_ms,submit_span_ms,present_tail_ms,gap_submit_to_flipreq_ms,flip_wait_ms,vblank_align_ms,vblank_lag_ms,gap_ms,put_wait_us,sema_wait_us,sync_wait_us,stageu_us,submit_us,live_flush_us,sum_segments_ms,residual_ms
```

Correspondance lue par l'outil : `prod_start=prod_first_ns`,
`prod_end=prod_last_ns`, `draw_start=draw_first_ns`, `draw_end=draw_last_ns`,
`vblank=vb_before_ns`, `vblank_next=vb_after_ns`. Son `vblank_align_ms`
(= `vb_after-flip_done`) est recoupé via `vb_after` ; le `vblank_align_ms`
de l'outil vaut `flip_done-vb_before` = son `vblank_lag_ms` (recoupé aussi).
`sum_segments_ms`/`residual_ms`/`gap_ms` et les six attentes `*_us` sont
lus en passthrough dans le JSON/CSV annoté. L'identité de la sonde
`gap = sum_segments + residual` est vérifiée à `--tol-ms` ; `gap_ms`
fourni est confronté au gap flip-à-flip recalculé.

**Résidu / frames manquantes — refus `--check` (exit 1)** : frames absentes
dans `[min,max]` ; `|residual_ms| > --residual-max-ms` (défaut **5 ms**,
`0` désactive ; ligne 1 exemptée car la sonde y pose `gap_ms=0` donc
`residual=-sum_segments`) ; colonnes jumelles `sum_segments_ms`/
`residual_ms` exigées ensemble. Sans `--check`, exit 0 si lisible.

**Commande exacte dès récupération du CSV** (dossier de session récupéré) :

```sh
python3 tools/frametimeline_report.py <DIR>/frametimeline.csv --check \
  --json <DIR>/frametimeline.json --markdown <DIR>/frametimeline.md \
  --csv <DIR>/frametimeline-annotated.csv
python3 tools/frames_report.py <DIR>/frames.bin \
  --json <DIR>/frames.json --markdown <DIR>/frames.md --csv <DIR>/frames.csv
# témoin : <DIR>/frametimeline-summary.txt :
#   frames=N gap<33.4ms=… 33.4-50ms=… >=50ms=… / gap_ms p50/p90/p95/p99/max
```

`frames.bin` : écrivain **identique** entre `perf-draws` et
`perf/sessionframes` (vérifié par extraction du bloc `frames.bin` des deux
branches) : magic `GFRM1\0\0\0`, records `<d12f6I` de 80 octets
(`t` s uptime double ; `gap,draw,tex,vertices,indices,bind,record,copy,
complete,present,fence,gpu` float ms ; `draws,skipped,uploads,upload_kb,
pipelines,copies` uint32 delta). `tools/frames_report.py` inchangé.
Test : `tools/test_frames_report.py` (12 records synthétiques).
