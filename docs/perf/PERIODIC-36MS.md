# PERIODIC-36MS — aucun de nos timers ne fait +36 ms

**Verdict.** Un seul travail de notre code tombe dans 3–6 s et dure des ms :
`guest::status_dump()` (`thread.cpp:242`), appelé par `tick % 3 == 2` (`main.cpp:588`).
Période mesurée **3,05 s** (3 journaux GTA). Il prend `thread::g_lock` puis, par thread
invité, `crash::sample_stack` (`crash.cpp:304` : SuspendThread, GetThreadContext,
StackWalk64 + symboles) : tous les threads invités sont gelés — c'est le seul mécanisme
de notre code qui peut produire le silence de 21 ms. Mais il coûte **6 ms** (60 lignes,
14,7 max ; 7 ms/136 lignes/19 max sur build à sondes), pas 36, et il n'est **pas corrélé**
(1/57 pics, 1,8 % contre 1,9 % des images normales). Tout le reste de la bande est un
compteur (µs) ; le seul écrit est `fflush(frames_out)` toutes les 120 images ≈ 4,8 s
(`rsx_renderer.cpp:5805`), et il est hors du poste `present` des images lentes. Les images
lentes lisibles ont `production_ms` 1,3 pour `gap` 133 ms : le temps est perdu **hors
invité** → blocage hôte, pas timer.

**Mesure minimale** : `d0=uptime_ns(); guest::status_dump(); LOG_INFO("dumpcost",…)`
(une ligne, coût nul) + `wall−guest` et `ctxsw` par image.

| site | fichier:ligne | période | coût | dans les pics |
|---|---|---|---:|---:|
| status_dump (stacks+status) | thread.cpp:242 ← main.cpp:588 | 3,05 s | 6–19 ms | 1,8 % (n=57) |
| sonde vblank | lv2/rsx.cpp:923 | 5,01 s | µs | 1,8 % |
| stats audio | hle/cellAudio.cpp:310 | 5 s | µs | — |
| jobsys stats | jobsys/stats.cpp:68 | 5 s | µs | — |
| zpass / frame timing | rsx_renderer.cpp:5344 | 120 img ≈ 4,8 s | µs | 0 % |
| flip 60 | lv2/rsx.cpp:198 | 2,68 s | µs | 0 % |
| fflush frames.bin | rsx_renderer.cpp:5805 | 120 img ≈ 4,8 s | écriture | — |
| rsvfast | (variante storefast, store invité) | 3,03 s (sf2-266) | 4 lectures atomiques | — |
