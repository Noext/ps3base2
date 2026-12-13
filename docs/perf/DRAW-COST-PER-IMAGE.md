# Coût par draw (`xbox-drawcost.py`)

```sh
python3 scripts/xbox-drawcost.py --arms DIR_A DIR_B [--json]
python3 scripts/xbox-drawcost.py SESSION [--exclude NOM …] [--json]
```

Par image `ly-` +5,2→+62,2 s (`draws>0`) : `us_per_draw = draw_ms·1000/draws` (GFRM1 `draw`@2, `draws`@13). Par bras : n, moyenne, σ, p50/p90/p95/p99, max, IC95 bootstrap blocs L=10 (2000 itérations, graine fixe). Δ B−A : coût, draws/image, draw effectif ; décomposition exacte (cB−cA)·nA/1000 + cB·(nB−nA)/1000 + résidu = Δdraw. Verdict : baisse IC95<0, ≥2 % — coût seul `coût par draw en baisse`, draws seuls `nombre de draws en baisse`, deux `scène différente`, sinon `non concluant`. Absent → `n/a`.

Session `20261213-0016-pipecache-abba` A1→B1 (B2 exclue) : coût 24,85→24,13 µs/draw (−2,9 %, IC [−1,54;−0,06]) ; draws/image 1085,8→1064,3 (−2,0 %, IC inclut 0) ; draw −1,48 ms = coût −0,77 + nombre −0,52 + résidu −0,18. Outil : `coût par draw en baisse`. Réserve : A1→A2 (même bras A) donne aussi −3,9 % IC<0 — critère non tranchant ici.
