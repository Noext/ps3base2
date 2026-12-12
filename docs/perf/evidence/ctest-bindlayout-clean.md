# Preuve ctest — `perf/bindlayout-clean` (`6613a56c`)

`6613a56c47fe5d8b77e1316c561cbaa12fb5307f`, delta propre sur `0db9c388`
(sans `object.h` ni guard pré-fix), non poussée sur `dev`. Vérifiée octet pour
octet dans le bac Harbor `perf-alloc` (`git diff` vide). Entrées `out-gta`
(ppu/spu) réutilisées.

## Commandes

```sh
cmake -S /workspace/bls-blclean -B /workspace/bls-build-blclean -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DPS3BASE_GENERATED_DIR=/workspace/perf-src/out-gta/ppu \
  -DGOWA_SPU_GENERATED_DIR=/workspace/perf-src/out/spu \
  -DPS3BASE_SPU_NATIVE_GEN_DIR=/workspace/perf-src/out-gta/gen/spu -DWGPU_DIR=/workspace/wgpu
ninja -C /workspace/bls-build-blclean   # 1346/1346, rc=0
ctest --output-on-failure               # voir ci-dessous
python3 tools/check_no_game_conditions.py
```

## Résultats

- **ctest : 151 tests, 150 passés, 0 échec, 1 sauté** (`error_codes_ref`,
  `***Skipped`, skip 77 faute de `refs/rpcs3` absent), exit 0, 48,00 s.
- **check : clean** — « no title identity in 299 files of runtime/src
  outside game/ (0 justified) », rc=0.

## Périmètre

Diff `0db9c388..6613a56c` : 3 fichiers GPU, **aucun** `runtime/src/lv2/`.
`uwp_entry.cpp` md5 `93107cdba377ecd6b763b7c62d872120` identique à
`76ae9448` (= `c36ba73b`) et à `0db9c388`. Mergeable après l'A/B Xbox.
