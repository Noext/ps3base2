# V10 — cache de décodage vertex seul

DLL `vtxcache2-1838.dll` (64 499 200 o), md5
`ddbe7eafb1f75454016f6adbf3d03726`, build-id `vtxcache2-1838`
(pré-vol `dll-preflight.py` : VERDICT OK), branche `perf/vtxcache2` ←
`76ae9448`. Seul diff code : `runtime/src/gpu/rsx_renderer.cpp` — le bloc
cache de `perf/base76` (`0db9c388`), sans chunk, bindlayout ni `object.h`.
Copie flux : `/root/Dev/ps3/artifacts/xbox/vtxcache2-1838.dll`.

Le decode complet `[0..vmax]` est mémorisé par
`(EA,type,size,stride,count)` ; hit prouvé par epoch write-watch, sinon
hash, puis memcpy de la tranche `[vmin..vmax]`. Bornes : 4096 entrées,
64 Mio, source ≤ 256 Kio. Kill-switch : `PS3BASE_VTXCACHE=0`.

Attendu : phase `vertices` ↓ (base 1,77 ms/image), `draw` ↓, ≥50 ms ↓ ;
ligne `vtxcache … hits … miss … saved … MB` par seconde. Risque : mémoire
du cache, invalidation par churn (désarmement après 3 invalidations).
