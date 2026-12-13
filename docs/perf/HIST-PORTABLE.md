# HIST-PORTABLE — histogramme par image sur `76ae9448`

Patch : `docs/perf/hist-portable.patch` (`format-patch` `76ae9448..` =
`c96b3134+08d3889e+6f405d1b+4893cf96+a0615e78+26b5b47b` + gate, 59 666 o).
Mesure seule : frametimeline/image, 5 buckets demi-ouverts + p50/p95/p99/max.
Armement : constante partagée `frametimeline.h` (`GOWA_FRAMES_HIST` + alias
`GOWA_FRAMETIMELINE`), sentinelle `LocalState\sessionframes` seule (0 `env.txt`).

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
`ring_note_submit();`. Résolution vérifiée : appliquer le reste, encadrer le
`wgpuQueueSubmit` par `submit_begin()`/`submit_end(...)`, garder la ligne
candidate. Aucun autre conflit.

## Inertie

Désarmé : 1 branche/hook, 0 `now_ns()`, 0 ligne/fichier/allocation
(timer sémaphore gaté `armed()`). Armé : `steady_clock`+`fprintf`/`fflush`
par image, tri `/600`. Détail : `XBOX-FRAMES-PROBE.md`. Builds livrés :
`frames-hist-2332` (bras A officiel, `2155` obsolète) + `unifone-hist-2332`,
fiche `UNIFONE-HIST-SESSION.md`.
