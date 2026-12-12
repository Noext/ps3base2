# HIST-PORTABLE — histogramme par image sur `76ae9448`

Patch : `docs/perf/hist-portable.patch` (`format-patch` `76ae9448..9329f743`
= `c96b3134+08d3889e+6f405d1b+4893cf96` + gate sémaphore). Mesure seule :
frametimeline/image, 5 buckets demi-ouverts + p50/p95/p99/max, inerte désarmée.
Armement : constante partagée `frametimeline.h` (`GOWA_FRAMES_HIST` +
alias), sentinelle `LocalState\sessionframes` seule suffit (0 `env.txt` lu).

## Application

```sh
git apply docs/perf/hist-portable.patch
# conflit wgpu : git apply --exclude=runtime/src/gpu/wgpu_backend.cpp, puis hunk ci-dessous
```

Fichiers : `frametimeline.{h,cpp}` (nouveaux, glob CMake), hooks
`rsx_renderer.cpp`, `wgpu_backend.cpp`, `lv2/rsx.cpp`, sentinelle
`uwp_entry.cpp`, `session.cpp`.
Sorties : `LocalState\session\{frames.bin,frametimeline.csv,frametimeline-summary.txt}`.

## Tests réels (`git apply`, worktrees jetables)

`perf/texbudget`, `perf/unifone` : propre. `perf/pollless`,
`perf/finishgate` : 1 hunk rejeté (`wgpu_backend.cpp`, submit de trame) —
les candidates insèrent `poll_boundary();`/`fg_note_frame();` après
`ring_note_submit();`. Résolution vérifiée : appliquer le reste, encadrer
le `wgpuQueueSubmit` par `submit_begin()`/`submit_end(...)`, garder la
ligne candidate. Aucun autre conflit.

## Inertie

Désarmé : 1 branche/hook, 0 `now_ns()`, 0 ligne/fichier/allocation
(`g_gaps` jamais alimenté ; timer sémaphore gaté `armed()`, correctif du
patch). Armé : `steady_clock`+`fprintf`/`fflush` par image, tri `/600`.
Détail : `XBOX-FRAMES-PROBE.md`.
