# Extrait ps3base.log — session sonde critpath/ledger (Xbox)

Source : `/tmp/opencode/xbox-proof/probe-session-critpath-ledger/ps3base.log` (43255 lignes, 6182529 o, md5 `c04ea8361ee058fced8ade7472740bcd`) ; DLL sonde `probe-critpath-1151` (md5 `b03b49c68b281a64ad50c36bfe448643`).
Lignes retenues : 40 (≤200). Fenêtres marche : [86.897948 ; 148.897948] s (reload `ly-` 86,697948 +0,20 s, +62 s). `L<n>` = n° de ligne dans le log source. Lignes tronquées à 240 car.

## build id (n=1 dans le filtre)

- L1 : `I   0.106496 [ 3428] build: id probe-critpath-1151`

## critpath on (n=1 dans le filtre)

- L5 : `I   0.312801 [ 3428] critpath: critical-path recording on (tsc 1.746 GHz)`

## vpad ly- (declenche marche) (n=1 dans le filtre)

- L26172 : `I  86.697948 [ 2288] input: vpad file: ly- at 0.20s for 62.00s`

## ledger: window (fenetre marche) (n=1618 dans le filtre)

- L26229 : `I  86.921089 [ 3680] wgpu: ledger: window 34.8 ms for 1000 draws | in draw 6.8 ms (19.61%) = pre 0.0 (0.0%) + prof 1.5 (4.4%) + tail 5.3 (15.2%) + post 0.0 (0.0%) + chunkpost 7.4 | outside draw 28.0 ms (80.39%)`
- L26236 : `I  86.957179 [ 3680] wgpu: ledger: window 36.1 ms for 1000 draws | in draw 6.7 ms (18.61%) = pre 0.0 (0.0%) + prof 1.5 (4.1%) + tail 5.2 (14.5%) + post 0.0 (0.0%) + chunkpost 6.2 | outside draw 29.4 ms (81.39%)`
- L43021 : `I 148.850190 [ 3680] wgpu: ledger: window 23.8 ms for 1000 draws | in draw 6.1 ms (25.57%) = pre 0.0 (0.0%) + prof 1.2 (5.1%) + tail 4.9 (20.5%) + post 0.0 (0.0%) + chunkpost 7.7 | outside draw 17.7 ms (74.43%)`
- L43039 : `I 148.890372 [ 3680] wgpu: ledger: window 40.2 ms for 1000 draws | in draw 6.9 ms (17.14%) = pre 0.0 (0.0%) + prof 1.4 (3.5%) + tail 5.5 (13.7%) + post 0.0 (0.0%) + chunkpost 5.2 | outside draw 33.3 ms (82.86%)`

## bind_for detail (fenetre marche) (n=324 dans le filtre)

- L26248 : `I  86.989599 [ 3680] wgpu: bind_for detail: uniform 2965138 us, units 4665276 us (dont upload 606573 us / 1263782 appels), cachekey 172565 us, set 85775 us | bg hits 1154241 miss 758 (per draw: uniform 2, units 4, upload/0, cachekey 0, set `
- L26291 : `I  87.144507 [ 3680] wgpu: bind_for detail: uniform 2976801 us, units 4681742 us (dont upload 606643 us / 1269422 appels), cachekey 173392 us, set 86127 us | bg hits 1159241 miss 758 (per draw: uniform 2, units 4, upload/0, cachekey 0, set `
- L42988 : `I 148.718155 [ 3680] wgpu: bind_for detail: uniform 6673329 us, units 10269777 us (dont upload 914899 us / 2823406 appels), cachekey 597373 us, set 251696 us | bg hits 2763593 miss 1406 (per draw: uniform 2, units 3, upload/0, cachekey 0, s`
- L43035 : `I 148.890337 [ 3680] wgpu: bind_for detail: uniform 6684255 us, units 10285355 us (dont upload 915021 us / 2827551 appels), cachekey 598617 us, set 252078 us | bg hits 2768593 miss 1406 (per draw: uniform 2, units 3, upload/0, cachekey 0, s`

## bind cost (fenetre marche) (n=324 dans le filtre)

- L26249 : `I  86.989603 [ 3680] wgpu: bind cost: create 30995 us, set 161 us, poll 0 us, scope 0 us (per draw: create 0, set 0, scope 0)`
- L43036 : `I 148.890343 [ 3680] wgpu: bind cost: create 56377 us, set 286 us, poll 0 us, scope 0 us (per draw: create 0, set 0, scope 0)`

## counters bind_for (fenetre marche) (n=324 dans le filtre)

- L26244 : `I  86.989529 [ 3680] wgpu: counters: draws 1155000 textures 428 views 428 pipelines 89 (created 89) frame 27 | per draw: bind_for 5 us (of which poll 0 us), pre-t0 0 us (resize 3209 us over 2127)`
- L43031 : `I 148.890264 [ 3680] wgpu: counters: draws 2770000 textures 612 views 612 pipelines 127 (created 127) frame 47 | per draw: bind_for 5 us (of which poll 0 us), pre-t0 0 us (resize 6202 us over 4705)`

## drawprof wgpu (fenetre marche) (n=21 dans le filtre)

- L26737 : `I  88.524115 [ 3680] wgpu: drawprof 91200 draws: pipeline 0.000 ms, bind+vert 0.002 ms, index 0.000 ms, tail-after-index 0.006 ms (per draw) [tail: bind 0.006 blend 0.000 enc 0.000]`
- L27483 : `I  91.524121 [ 3680] wgpu: drawprof 60373 draws: pipeline 0.008 ms, bind+vert 0.002 ms, index 0.000 ms, tail-after-index 0.007 ms (per draw) [tail: bind 0.006 blend 0.000 enc 0.000]`
- L42150 : `I 145.537790 [ 3680] wgpu: drawprof 79708 draws: pipeline 0.002 ms, bind+vert 0.001 ms, index 0.000 ms, tail-after-index 0.006 ms (per draw) [tail: bind 0.006 blend 0.000 enc 0.000]`
- L42949 : `I 148.540116 [ 3680] wgpu: drawprof 78870 draws: pipeline 0.000 ms, bind+vert 0.001 ms, index 0.000 ms, tail-after-index 0.006 ms (per draw) [tail: bind 0.006 blend 0.000 enc 0.000]`

## drawprof2 before/mirror (fenetre marche) (n=1348 dans le filtre)

- L26233 : `I  86.928251 [ 3680] drawprof2: renderer draw: before mirror 7 us, mirror 22 us (per draw, 1153200 draws)`
- L26240 : `I  86.969532 [ 3680] drawprof2: renderer draw: before mirror 7 us, mirror 22 us (per draw, 1154400 draws)`
- L43020 : `I 148.835958 [ 3680] drawprof2: renderer draw: before mirror 7 us, mirror 19 us (per draw, 2768400 draws)`
- L43030 : `I 148.884008 [ 3680] drawprof2: renderer draw: before mirror 7 us, mirror 19 us (per draw, 2769600 draws)`

## renderer per frame draw (fenetre) (n=21 dans le filtre)

- L26643 : `I  88.237817 [ 3680] rsx: renderer per frame: draw 25.43 ms (textures 0.27 ms), present 0.00 ms, frame complete 0.22 ms, copy engine 0.00 ms`
- L41159 : `I 142.116976 [ 3680] rsx: renderer per frame: draw 49.43 ms (textures 0.28 ms), present 0.00 ms, frame complete 0.04 ms, copy engine 0.00 ms`
- L42191 : `I 145.700245 [ 3680] rsx: renderer per frame: draw 39.55 ms (textures 0.29 ms), present 0.00 ms, frame complete 0.27 ms, copy engine 0.00 ms`

## vblank sonde / flips (fenetre) (n=13 dans le filtre)

- L26458 : `I  87.677658 [ 5292] rsx: vblank sonde 5s: n=300 flips=145 vblanks/flip=2.07 intervalle ms min 14.96 moy 16.69 max 18.04 | reveils en retard 117 max 0.91 ms`
- L27825 : `I  92.682659 [ 5292] rsx: vblank sonde 5s: n=300 flips=106 vblanks/flip=2.83 intervalle ms min 14.95 moy 16.69 max 18.05 | reveils en retard 117 max 0.95 ms`
- L41339 : `I 142.732661 [ 5292] rsx: vblank sonde 5s: n=300 flips=79 vblanks/flip=3.80 intervalle ms min 14.97 moy 16.68 max 18.03 | reveils en retard 117 max 0.94 ms`
- L42747 : `I 147.737675 [ 5292] rsx: vblank sonde 5s: n=300 flips=83 vblanks/flip=3.61 intervalle ms min 14.95 moy 16.68 max 18.25 | reveils en retard 117 max 0.87 ms`

## fifo busy (fenetre) (n=12 dans le filtre)

- L27009 : `I  89.539804 [ 3680] rsx: fifo 5s: busy 89.5%, idle 10.5%, semaphore wait 0.0% (0/s), 94 idle sleeps/s, methods 87.2% (795k/s)`
- L28287 : `I  94.543058 [ 3680] rsx: fifo 5s: busy 73.2%, idle 26.8%, semaphore wait 0.0% (0/s), 251 idle sleeps/s, methods 71.3% (720k/s)`
- L40595 : `I 139.632982 [ 3680] rsx: fifo 5s: busy 80.2%, idle 19.8%, semaphore wait 0.0% (0/s), 180 idle sleeps/s, methods 77.9% (968k/s)`
- L41933 : `I 144.641043 [ 3680] rsx: fifo 5s: busy 85.2%, idle 14.8%, semaphore wait 0.0% (0/s), 137 idle sleeps/s, methods 83.3% (771k/s)`

## usleep lr 0x57268 130us (fenetre, echantillons) (n=757 dans le filtre)

- L26232 : `I  86.926691 [ 7096] lv2: usleep caller lr 0x00057268 us 130`
- L43024 : `I 148.859682 [ 7096] lv2: usleep caller lr 0x00057268 us 130`

## rsx flip compteurs (tout log) (n=69 dans le filtre)

- L412 : `I   2.746056 [ 3680] rsx: flip 1 (buffer 0) worst 0.0 ms, >50ms 0, >100ms 0`
- L2414 : `I   6.340639 [ 3680] rsx: flip 61 (buffer 0) worst 1350.2 ms, >50ms 3, >100ms 3`
- L42211 : `I 145.759925 [ 3680] rsx: flip 4021 (buffer 0) worst 180.1 ms, >50ms 53, >100ms 1`
- L43144 : `I 149.282281 [ 3680] rsx: flip 4081 (buffer 0) worst 72.6 ms, >50ms 59, >100ms 0`
