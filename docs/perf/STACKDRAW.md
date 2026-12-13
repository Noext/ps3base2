# STACKDRAW — stackop + drawfast

Pile assemblée sur `76ae9448` :

- **stackop** — `-O3` sur le code généré et `RELWITHDEBINFO`
  (`CMakeLists.txt`, `2c2763f0e`) + GPR en locales (`recomp/ppu/ppureg.py`,
  `codegen.py`, `a24b18c2`), arbre PPU régénéré (`PS3BASE_PPUREG=1`,
  contrôle RC=0). Mesuré seul : p50 38,3 ms.
- **drawfast** — un seul `wgpuQueueSubmit` par image (`5f88d226`), audité
  sûr (`docs/perf/DRAWFAST-AUDIT.md`) : sha256 identiques, submits 3→1,
  ≈7 ms/image sur le poste `chunkpost` (6,66 µs/draw).

**Critères** : `flips>2000`, `device_lost=0`, draws/flip identiques à la
base. **Cible** : p50 ≤ 34 ms et pics ≥60 ms ≤ 5/min. **Repli** : si la pile
régresse, mesurer `drawfast` seul — il est en file.
