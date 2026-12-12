# Paquet winreplay corrigé — bindlayout propre `6613a56c`

Paquet `/root/Dev/ps3/artifacts/winreplay/` (307 993 238 o, < 500 Mo) :
`perf-replay-base76.exe` (A, `0db9c388`, md5 `651e6005…`, 2 671 210 o),
`perf-replay-blclean.exe` (B propre, `6613a56c`, md5
`1d33c00538a7d5b3a9971cdc757662e0`, 1 022 133 o ; `perf-replay-bl76.exe`
= copie identique, alias), DLL `wgpu_native`/`dxcompiler`/`dxil` et
`capture-cutscene.gta` (md5 `b672331b…`) inchangés. Exe propre vérifié
sur RYZEN9-VM `C:\agent-gta` (md5 conforme) et bac local
`artifacts/blclean/` : imports `wgpu_native.dll` + `KERNEL32` +
`msvcrt`, aucun rebuild. L'ancien `bl76` (`4ac42364` contaminé
`object.h` + guard pré-fix, md5 `78fbced5…`) est retiré du paquet et
archivé hors paquet `artifacts/bl76-contamine/` avec mention
« contaminé, ne pas utiliser pour la décision » dans les deux
LISEZMOI (corrigés).

Retest GPU-PV (`gpupv1` Hyper-V, RYZEN9 `192.168.100.40`, téléchargement
LAN port 18099, rien sur noext, 2 reps, D3D12 backend=4, 0 erreur wgpu,
rc 0) : A p50 9,0 µs / p95 17 / `stage_draw` ~20,3 / wall ~18,2 ms ;
B propre p50 4,0 µs / p95 9–9,5 / `stage_draw` ~15,3 / wall ~13,7 ms,
`bgcreate` 0,00, `bgentries/draw` 14,80, layouts +0. Identique au test
GPU-PV précédent (base76 9,0 / bl76 contaminé 4,0) : le gain se
reconfirme sur l'exe propre. Réserve GPU-PV inchangée : absolus non
transposables hors backend, seuls les deltas comptent.
