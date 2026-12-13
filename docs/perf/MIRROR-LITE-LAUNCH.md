# MIRROR-LITE-LAUNCH — session prête, aucun run

NAS relu en flux : `mirror-lite-hist-*` DLL+JSON **absent** de `_candidates/gta`. A conforme : `frames-hist-2332`, md5 flux `fbb1c43f067fded4ce823aa051a0584a`, 63591936 o, JSON présent. Build en cours : compléter `<n>`, `B_MD5`, `B_SIZE`, `EXPECT_B_ID` depuis le JSON du bac, après vérif flux md5/taille et chaînes `mirror-lite` (`PS3BASE_MIRROR_LITE`/`mirrorlite:`), `sessionframes`, `GOWA_FRAMES_HIST` (`scripts/xbox-hist-verify.py`, ARMABLE exigé).

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=<md5-B> B_SIZE=<size-B> EXPECT_B_ID=mirror-lite-hist-<n> WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag mirror-lite ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/mirror-lite-hist-<n>.dll' mirror-lite-hist-<n>
```

ABBA si budget 960, sinon `--order BA`/`BUDGET=480`. Fenêtre 20 s `ly-@0.20:25` (défaut du script) ; garde de charge `CHARGE_BAND=999` ±10 % dès ~10 s, manche hors bande rejetée. Lancement détaché uniquement ; suivi `xbox-session-follow.sh <pid>`.

Verdict à charge appariée/ajustée, jamais brut (`SESSION=/root/Dev/ps3/xbox-proof/fair-session-mirror-lite-hist-<n>`) :

- `% ≥3 vb` et `% ≥4 vb` : `xbox-vb-dist.py SESSION --match-draws 10`, `xbox-load-adjusted.py SESSION` ; seuil σ 6,8 pts à charge fixée.
- `Δ draw ms` : `xbox-record-delta.py SESSION` ; `Δ µs/draw` : `xbox-ms-per-draw.py SESSION` (mécanisme attendu ≈ −8,15 µs/draw).

Preuves : captures t0/t30/t60 par bras + `xbox-capture-diff.py`, aucune différence tolérée ; `DEVICE_LOST`=0 (4 manches) ; restauration `c36ba73b` prouvée.
