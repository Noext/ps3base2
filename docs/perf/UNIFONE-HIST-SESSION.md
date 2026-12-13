# UNIFONE-HIST-2332 — BA (aucun run)

Flux : B `ab65a9a4cc88b046193827d8ca2c5d1c`/63 593 984 o = JSON. `xbox-hist-verify.py --counters unifone:` ARMABLE : `sessionframes` 3/1, `GOWA_FRAMES_HIST` 3/1, `armed` 2/0, `unifone:` 1/0. A `fbb1c43f067fded4ce823aa051a0584a`/63 591 936 o = JSON, ARMABLE.

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=ab65a9a4cc88b046193827d8ca2c5d1c B_SIZE=63593984 EXPECT_B_ID=unifone-hist-2332 BUDGET=480 ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA 'smb:_candidates/gta/unifone-hist-2332.dll' unifone-hist-2332
```

Dry-run exit 0 (BA/480 s, aucun verrou).

Verdict :

```
vb : ≥3 vb A=… vs B=… — Δ=… pts IC95 […] [source]
vb : ≥4 vb A=… vs B=… — Δ=… pts IC95 […] [source]
verdict : … — objectif ≥3 vb ≈ 0 ; jalon 0 ≥4 vb, jamais atteint
```

Mécanisme `xbox-record-delta.py SESSION` : `Δ draw` B−A. Seuils (`VB-THRESHOLDS`) : `Δ≥3 vb ≤−5,8 pts` ; `Δ draw ≤−1 ms` IC excluant 0.

Invalidations : build-id A=B ; `sessionframes armed` absent ; `frames.bin` absent/`hist_total`≠flips ; fenêtre >10 % ; `DEVICE LOST` ; restauration non prouvée ; `unifone:` absent ; sources vb≠/n<100.

Objectif `≥3 vb≈0`, jalon `0 ≥4 vb` ; `unifone` seul insuffisant (2,41 ms sur ~8 ms). Tour GTA→LEGO→forge, `free` autre équipe ou libre ≥300 s (`TURN-RULES.md`).
