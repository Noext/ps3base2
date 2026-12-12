# V6 — chunk de submit 400 → 1600

DLL `chunk1600-1811.dll` (64 490 496 o), md5
`4e005b460f503ef39b21d8368355591c`, build-id `b4d4af04-2026-12-12`
(pré-vol `dll-preflight.py` : VERDICT OK), branche `perf/chunk1600` ←
`76ae9448`. Seul diff code : `runtime/src/platform/uwp_entry.cpp`.
Copie flux : `/root/Dev/ps3/artifacts/xbox/chunk1600-1811.dll`.

`set_chunk_1600()` force `PS3BASE_WGPU_CHUNK_DRAWS=1600` dans les deux
chemins (`gpu_preinit` : était 800 ; `uwp_main` : était 400) — listes
flushées 4× moins souvent que la base, 2× moins que V3. Kill-switch :
une valeur d'environnement déjà présente gagne (`=400` restaure la base).

Attendu : submit/trame ↓, `chunkpost` ↓, ≥50 ms ↓. Risque : listes plus
longues → `tail`/`record` ↑. La courbe 400/800/1600 tranche.
