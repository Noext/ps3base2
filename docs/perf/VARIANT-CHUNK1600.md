# V6 — chunk de submit 400 → 1600

DLL `chunk1600-1812.dll` (63 578 624 o), md5
`d806128d2dbf53bf4bf0ac1eb1c34fc3`, build-id `chunk1600-1812`
(pré-vol `dll-preflight.py` : VERDICT OK), branche `perf/chunk1600` ←
`76ae9448`. Seul diff code : `runtime/src/platform/uwp_entry.cpp`.
Dépôt NAS : `//192.168.100.100/xbox-dev/_candidates/gta/` (+ `.json`,
md5 relu identique). Écartée : `chunk1600-1811` (build GCC win32,
cache contaminé) crashait au boot à 0,1 s.

`set_chunk_1600()` force `PS3BASE_WGPU_CHUNK_DRAWS=1600` dans les deux
chemins (`gpu_preinit` : était 800 ; `uwp_main` : était 400) — listes
flushées 4× moins souvent que la base, 2× moins que V3. Kill-switch :
une valeur d'environnement déjà présente gagne (`=400` restaure la base).

Attendu : submit/trame ↓, `chunkpost` ↓, ≥50 ms ↓. Risque : listes plus
longues → `tail`/`record` ↑. La courbe 400/800/1600 tranche.
