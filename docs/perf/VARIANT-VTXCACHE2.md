# V10 — cache de décodage vertex seul

DLL `vtxcache2-1839.dll` (64 439 808 o), md5
`57268e84cb6700e99a5d365a7b85b93c`, build-id `vtxcache2-1839`
(pré-vol OK ; bac Harbor neuf `vtxcache2-1839`, build vierge, GCC
14-posix, wgpu v29.0.1.1, imports/exports identiques à la réf.
`dll-gta-ref-c36ba73b.dll`), branche `perf/vtxcache2` ← `76ae9448`.
Seul diff code : `runtime/src/gpu/rsx_renderer.cpp` — le bloc cache de
`perf/base76` (`0db9c388`), sans chunk, bindlayout ni `object.h`.
Copie flux : `/root/Dev/ps3/artifacts/xbox/vtxcache2-1839.dll`.
`vtxcache2-1838` (bac `precreate-uwp`, GCC win32, sans `libwinpthread`)
est **rejetée** : crash démarrage 0,1 s comme `precreate-1711b`/`chunk1600-1811`.

Le decode complet `[0..vmax]` est mémorisé par
`(EA,type,size,stride,count)` ; hit prouvé par epoch write-watch, sinon
hash, puis memcpy de la tranche `[vmin..vmax]`. Bornes : 4096 entrées,
64 Mio, source ≤ 256 Kio. Kill-switch : `PS3BASE_VTXCACHE=0`.

Attendu : phase `vertices` ↓ (base 1,77 ms/image), `draw` ↓, ≥50 ms ↓ ;
ligne `vtxcache … hits … miss … saved … MB` par seconde. Risque : mémoire
du cache, invalidation par churn (désarmement après 3 invalidations).
