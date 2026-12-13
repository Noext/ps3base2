# LOAD-ADJUSTED — lecture à charge fixée

Outil : `scripts/xbox-load-adjusted.py` (copies durable + `xbox-proof/scripts/`), lecture seule. Sources/fenêtre comme `xbox-vb-dist.py`.

```sh
xbox-load-adjusted.py SESSION|MANCHE… [--reference-load N] [--json]
xbox-load-adjusted.py --table [--archives RACINES] [--json]
```

Méthode : `ajusté = brut + pente·(référence − charge tardive)`, charge tardive (≥20 s). Pente commune intra-manche, bornée [−0,004 ; 0,40] pts/draw, repli entre-manche signalé. IC95 bootstrap (1000). Verdict sur les **ajustés**. `--table` : droite archives, 700–1400, extrapolation marquée.

| Manche 04:08 | charge | brut ≥3 vb | ajusté@1000 ≥3 vb |
|---|---:|---:|---:|
| B2 | 1058 | 35,9 % | 27,0 % [24,4 ; 29,6] |
| B1 | 1250 | 66,9 % | 28,7 % [25,8 ; 31,4] |
| A1 | 1110 | 51,7 % | 34,9 % [32,3 ; 37,5] |

Pente 0,153 pts/draw. Brut 31,0 pts → ajusté 7,8 pts ; B1/B2 à 1,7 pt : bruit compositionnel ici, résiduel A1 IC recouvrant. Test 9/9.
