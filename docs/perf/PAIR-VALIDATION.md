# PAIR-VALIDATION — tableau variante/base

`python3 scripts/xbox-pair.py --variant <run> [--variant <run>] --base <run> [--json]`
réutilise `xbox-verdict.py` (intervalles `submit(frame): enter`, 180 dernières s,
OSD tesseract, bande rouge) et applique le critère pré-enregistré à chaque run :
`≥60/min == 0`, `≥50/min < 5`, `p50 ≤ 39 ms`, bande ≤ 500 px ; deux sessions
variante doivent tenir. `--selftest` rc 0.

Sortie du 13/12, `gta_walk`. Variante `523aa5cf` (hostprio), base `76ae9448` :

| run | p50 | ≥50/min | ≥60/min | rouge |
|---|---:|---:|---:|---:|
| V1 | 47,1 | 312,7 | 17,3 | 21 924 |
| B | 41,4 | 78,0 | 29,3 | 20 952 |
| ÉCART | +5,7 | +234,7 | −12,0 | — |

**VERDICT KO** (pics, p50 et bande sur les deux runs). `ea91273a` (audiooff) en
cours : non mesuré.
