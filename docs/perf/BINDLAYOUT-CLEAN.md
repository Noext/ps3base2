# bindlayout propre — DLL B (`6613a56c`)

Branche `perf/bindlayout-clean` @ `6613a56c` (parent `0db9c388`),
poussée sur `origin`. Diff = 3 fichiers GPU seulement (`draw_capture.h` 6,
`draw_capture.cpp` 19, `wgpu_backend.cpp` 273 ; 279+/19−) ;
`runtime/src/lv2/` = 0 ligne ; `grep guard` = vide (guard base76 restauré).

DLL UWP profil `gta`/`BLES02219`, build-id `bindlayout-clean-1435`,
bac `unif-uwp-xl`, sondes OFF. Artefact hôte
`/root/Dev/ps3/artifacts/xbox/ps3base_uwp-bindlayout-clean-1435.dll` :
md5 `587b4646ac44bceacf97ffc9d9621b49`, 63 689 728 o, pré-vol OK.
Forme bac `--strip-debug` : md5 `44f78002bab25b5e8760f97c89eb42fa`,
67 972 531 o (même build). URL (30 min) :
http://192.168.101.249:3010/api/v1/transfer?sandbox=sbx_r3ntlfj2e7&path=%2Fworkspace%2Fblclean%2Fps3base_uwp-bindlayout-clean-1435.dll&expires=1797092164880&token=feXb0JpUs9AA4hEbq8dG-Q-Te_A3zaRlK4VUcO_U4g8

Monde Linux (`perf-prof`, RADV, A/B même script même minute) : propre
atteint le monde — `t0` CJ course Grove Street HUD complet (07:13, $350,
radar), `t30`/`t60` CJ toujours en course (08:13), aucun noir/magenta ;
base76 appariée idem. Pixdiff marche t0→t60 : propre 52,5 %, base76
60,5 % ; clean vs base76 même instant RMS 30,7/63,3/55,4 (PSNR
18,4/12,1/13,3) = écart de caméra, pas de corruption. Journaux : 0 crash,
0 erreur wgpu, flips 3541/3121, draws 1 315 000/1 360 000.
Captures : `evidence/bls-blclean-t0.jpg`, `bls-blclean-t60.jpg`,
`bls-base76-t0.jpg`, `bls-base76-t60.jpg`.

Caveat : le p50 D3D12 12→6 (`BINDLAYOUT-D3D12.md`) portait sur le paquet
contaminé `4ac42364` (`object.h` + guard pré-fix) ; à re-confirmer sur ce B.

Verdict : **prêt pour demander le go**.
