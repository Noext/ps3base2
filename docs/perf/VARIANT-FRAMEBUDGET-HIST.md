# VARIANT-FRAMEBUDGET-HIST — combiné framebudget + histogramme portable (build only, aucun run)

Branche `perf/framebudget-hist` depuis `ce2ed447` (= `perf/framebudget` sur
`76ae9448` = `c36ba73b`), commit `e3f87d4d`. Application de
`docs/perf/hist-portable.patch` (sentinelle seule, inerte quand désarmé) à
`ce2ed447` : tous les champs `framebudget:` inchangés.

## Artefact déposé

`_candidates/gta/framebudget-hist-0117.dll` (63 599 616 o, md5
`56dd9a183d8dd4c030101466c825ad7e`, relu en flux NAS = bac) +
`framebudget-hist-0117.json` (md5 `90ab5c37335978f06c150d9003971b69`).
Build-id `framebudget-hist-0117`, `PS3BASE_BUILD_ID=framebudget-hist-0117`.

Bac neuf `gta-framebudget-hist-0117` (`sbx_pg45aw63ok`, xlarge, source clonée
GitHub `origin` public `perf/framebudget-hist`), recette corrigée POSIX
(toolchain explicite md5 `8374f61c…`, `poll_wait.h` build-local md5
`d213cbd5…`, `out-gta` + wgpu repris du bac témoin `witness-posix`, md5
vérifiés), cible unique `ps3base_uwp`, `RelWithDebInfo`, `-j8`, strip.

Preflight `--profile gta` : `VERDICT: OK` (12 DLL, `KERNEL32=77`, exports
6/6, `wgpu_native=51`, build-id exact à l'ancre). Chaînes binaires (ASCII +
UTF-16LE) : `framebudget:` (1), `sessionframes` (2 + 1 UTF16),
`GOWA_FRAMES_HIST` (3 + 1 UTF16), `sessionframes armed` (2). Le pré-contrôle
binaire `--probe frames-hist` accepte donc ce bras B, contrairement à
`framebudget-0014` (0 hit) qui serait refusé à la preuve `sessionframes armed`.

## Ce que la session prouve (frames appariées ≥ 50 ms)

Ligne par frame `framebudget: f=… draws=… draw_ms=… top1_ms=… top5_ms=…
submit_ms=… wait_ms=… vb=… total_ms=…` (inchangée), plus histogramme
`session/frames.bin` (`GFRM1`), `frametimeline.csv`,
`frametimeline-summary.txt` (`hist_*` 5 buckets + `gap_ms p50/p90/p95/p99/max`).
Sur les frames appariées ≥ 50 ms (total ±5 ms, draws ±10 %), Δ `draw_ms` vs
`wait_ms` vs `submit_ms`/`top1_ms` tranche : régime draw (beaucoup de draws,
`top1` modeste) vs draw extrême (`top1 ≈ draw`) vs attente (`wait` dominant,
`vb ≥ 2`) vs submit. Juger le levier uniquement sur les parts Δ appariées
(IC95, |Δ| ≥ 1 ms, dominant ≥ 1,5×), jamais sur `spike/min` ni `fps`.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, `draws`/flip
divergent > 12 % entre bras, `DEVICE LOST`/crash (restaurer `c36ba73b` avant
relance), fenêtre effective divergente > 10 %, build-id mismatch,
`framebudget:` absent ou < 80 % des frames, `draw+submit+wait ≠ total`,
< 3 frames appariées ≥ 50 ms ⇒ non concluant.

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/xbox-proof
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=56dd9a183d8dd4c030101466c825ad7e \
B_SIZE=63599616 \
EXPECT_B_ID=framebudget-hist-0117 \
./scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/framebudget-hist-0117.dll'
```

Budget BA par défaut 480 s (2 manches, une session). Même commande avec
`--dry-run` d'abord. Restauration `c36ba73b` après chaque manche prouvée par
md5 en flux (exit 3 = restauration non prouvée ⇒ arrêt). Kill-switch sonde :
`PS3BASE_FRAMEBUDGET=0` (comportement base `ce2ed447` désarmé).
