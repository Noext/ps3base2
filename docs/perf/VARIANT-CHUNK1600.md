# V6 — chunk de submit 400 → 1600

## Paquet

| | |
|---|---|
| DLL | `chunk1600-1811.dll`, 64 490 496 o, md5 `4e005b460f503ef39b21d8368355591c` |
| Build-id | `b4d4af04-2026-12-12` (relu par `dll-preflight.py` : VERDICT OK) |
| Branche | `perf/chunk1600` ← `76ae9448` ; seul diff : `runtime/src/platform/uwp_entry.cpp` |
| Copie flux | `/root/Dev/ps3/artifacts/xbox/chunk1600-1811.dll` (md5 relu identique) |

## Ce qui change

`set_chunk_1600()` force `PS3BASE_WGPU_CHUNK_DRAWS=1600` dans les deux
chemins d'entrée (`ps3base_uwp_gpu_preinit` : était 800 ; `ps3base_uwp_main` :
était 400). Les listes de commandes D3D12 sont donc flushées 4× moins souvent
que la base, 2× moins que V3 (800). Kill-switch : une valeur déjà présente
dans l'environnement gagne (`PS3BASE_WGPU_CHUNK_DRAWS=400` restaure la base
sur le même binaire).

## Ce qu'on doit voir

Submit/trame ↓, `chunkpost` ↓, histogramme ≥50 ms ↓. Risque symétrique :
listes plus longues → `tail`/`record` qui monte (coût d'enregistrement par
draw croissant avec la longueur de liste, mesuré 0.8.20). C'est la courbe
400/800/1600 qui tranche, pas un seul point.
