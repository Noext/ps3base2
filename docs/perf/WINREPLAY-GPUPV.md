# WINREPLAY GPU-PV — gpupv1 (Hyper-V)

VM `gpupv1` démarrée, GPU-PV actif : partition RX 6600 (DEV_73FF),
VRAM 1 Go. Guest : AMD Radeon RX 6600 (drv 10.0.26100.1150), aucun jeu.
Paquet servi en HTTP LAN (port 18099), téléchargé par `curl.exe` dans
`C:\winreplay2` (MD5 conformes), zéro noext. Env `PS3BASE_WGPU=1
BG_CACHE=1 LEDGER_PROBE=1`, backend `d3d12` (backend=4), 2 reps,
3470 draws/4 frames. DLL dxcompiler/dxil chargées, 0 erreur, exit 0.

| Exe | p50 | p95 | stage_draw | stage_bind | wall |
|---|---|---|---|---|---|
| base76 | 9,0 µs | 17–18 µs | ~20,5 | ~4,9 | 17,6–18,7 ms |
| bl76 | 4,0 µs | 9 µs | ~15,0 | ~2,7–3,3 | 13,1–13,5 ms |

Delta bindlayout : p50 −56 %, stage_draw −5,5 µs, stage_bind −1,8 µs,
bgcreate 0,00, wall −28 %. Vs virtio (12–13 / 6–7 µs) : GPU-PV plus
rapide, plausible, D3D12 confirmé. **Paquet prêt pour Kimi.**

Problèmes : `Invoke-Command` direct bloque (session `gpuvm` requise) ;
stderr PowerShell bruitée (relancer via Start-Process) ; `drawprof2`
absent (`bind_for` présent). Aucun manque DLL.
