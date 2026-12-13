# MIRROR-VERIFY — preuve mirror-lite

`scripts/xbox-mirror-verify.py MANCHE_A MANCHE_B [--pixels] [--json]`
(ou `SESSION` A1/A2 vs B1/B2). Lit les lignes `mirrorlite:` (cumulatives
/5000 draws) : µs/draw, `candidates`, `hash_hits/miss`, `memo_hits`.

µs/draw incrémental par fenêtre reconstitué depuis `avg` cumulatif ;
Δ = moy(B) − moy(A), IC95 bootstrap blocs (L=3), Δ relatif/cumulatif/
p50/hit% rapportés.

Verdict : **actif** si IC95 < 0, Δ ≤ −2 % et `hash_hits(B) > 0` ;
**partiel** si gain < 2 %, Δ < 0 avec hits (IC ⊃ 0) ou gain sans hit
compté ; **inactif** sinon. Compteurs absents : `n/a`, jamais estimé.

`--pixels` via `xbox-capture-diff.py` (t0/t20, repli t30/t60/readback) :
identique (RMSE=0) ou acceptable (PSNR ≥ 35, RMSE ≤ 8) exigés ;
divergent (magenta ≥ 0,5 %, PSNR < 25, RMSE > 20, > 10 % différents)
= rejet. Absent : pixels `n/a`. Exits : 0 actif, 1 rejet, 2 `n/a`,
3 inactif/partiel. Tests : `test_xbox_mirror_verify.py`.
