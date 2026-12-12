# V12 — décodage vertex déporté hors FIFO (`vtxoffload`)

DLL NAS `//192.168.100.100/xbox-dev/_candidates/gta/vtxoffload-1916.dll`
(63 583 232 o, `.text 0x039dfa40`), md5 `17e72927cce99ed103d538153c9a6156`,
build-id `vtxoffload-1916` (préflight gta OK), branche `perf/vtxoffload`
← `76ae9448`. Seul diff : `runtime/src/gpu/rsx_renderer.cpp` (+85/−5).

Les attributs différés (`pending[]`, stride≠0, freq≤1) sont découpés en
chunks ≤1024 sommets soumis à `TextureDecodePool` ; le draw synchronise
sur ses propres jobs (spin 50 µs puis vol de tâches, jamais bloquant).
Fallback inline si pool indisponible, trace, ou `PS3BASE_VTX_OFFLOAD=0`.
Rendu inchangé : même `decode_vertices`, mêmes buffers.

Attendu : phase `vertices` ↓ (base 1,77 ms/image), FIFO busy ↓, ≥50 ms ↓ ;
ligne `vtx offload … chunks/frame … inline draws/frame … stolen jobs/frame`.
Risque : contention pool avec les textures, latence si pool saturé.
