# ABBA-SESSIONS — biais d’ordre, aucun run

Dry-run exit 0 (`xbox-proof` + `ps3base2`) : `--probe frames-hist --order ABBA`, A1/A2=`frames-hist-2332` (`fbb1c43f…`/63591936), B1/B2=`unifone-hist-2332` (`ab65a9a4…`/63593984), `BUDGET=960` (16 min, 4 manches ×~190 s, une session), restauration toujours `c36ba73b` (`c36ba73beeb2…`/69076418, `REF_MD5` figé, relu en flux après chaque manche + trap).

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=ab65a9a4cc88b046193827d8ca2c5d1c B_SIZE=63593984 EXPECT_B_ID=unifone-hist-2332 BUDGET=960 ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/unifone-hist-2332.dll' unifone-hist-2332
```

Agrégat : pool par bras (`A=A1+A2`, `B=B1+B2`, somme des comptes `k/n`, `xbox-vb-dist.py`) ; `Δ=B−A` Newcombe IC95. Verdict (`VB-THRESHOLDS`, poolé ~2 374/bras, seuil ~2,9 pts) : `amélioration` si IC95 `Δ≥3 vb<0` (cible MDE80 `≤−5,8 pts`, simple session), `≥4 vb` garde-fou ; mécanisme `xbox-record-delta.py` : `Δdraw≤−1 ms`, IC excluant 0.

**Cohérence (biais direct)** : si `|%≥3 vb(A1)−%≥3 vb(A2)|>5 pts`, session instable → verdict **invalide**, à refaire (ABBA encadre la dérive, ne la valide pas si elle explose).

Tour : GTA→LEGO→forge ; après `free` GTA, nouvelle GTA seulement si autre équipe `free` ou libre ≥300 s (`TURN-RULES.md`), sinon refus (exit 2).
