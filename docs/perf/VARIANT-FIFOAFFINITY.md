# V11 — affinité CPU dédiée FIFO/RSX

DLL `fifoaffinity-1918.dll` (63 580 160 o), md5
`e1b2c015116aa41c2f787525e303c2ae`, build-id `fifoaffinity-1918`
(pré-vol OK, KERNEL32=77), branche `perf/fifoaffinity` ← `76ae9448`.
NAS : `//192.168.100.100/xbox-dev/_candidates/gta/fifoaffinity-1918.dll`.

Seul diff : `runtime/src/lv2/rsx.cpp` (+59). `GOWA_PLACE` reste forcé
off ; seul le FIFO (et le vblank) est épinglé dans le masque processus,
jamais le cœur 0 si possible. Kill-switch `PS3BASE_FIFO_AFFINITY=0`.

Attendu si CPU-FAMINE : trous 50–67 ms ↓, spikes attente ↓, fps stable.
Risque : contention sur petit masque conteneur, baisse fps possible.
