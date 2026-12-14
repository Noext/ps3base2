# ABAB multi-runs

Le bruit interdit le couple unique : p50 varie de ±3,6 ms et >=50/min de 34 à
226 sur un même build. `scripts/xbox-abab.py` compare N runs par bras.

```
export FORGE_URL=http://192.168.100.184:8000
scripts/xbox-abab.py --base id1,id2,id3 --variant id4,id5,id6 [--json]
scripts/xbox-abab.py --selftest
```

Chaque run passe par `xbox-verdict.py` (log + capture) puis
`xbox-submit-intervals.py` (cadence). Sortie : moyenne, écart-type, IC 95 % (t de
Student) par bras, écart apparié variante−base avec son IC, bruit intra-bras, et
le nombre X de runs qui manquent pour l'effet visé (3 ms de p50, 5 pics/min à
>=60). `gain démontré` exige un IC excluant 0 dans le sens utile.

`--content` lit les mêmes runs dans la bande par image de `xbox-verdict.py`
(950–1150 draws/image) : p50 brut, p50 bande, % d'images gardées, ≥50/min et
≥60/min des images retenues, µs/draw des `chunk`. Le verdict porte alors sur
p50 bande et ≥60/min bande.

**13/12** : base `gta-76ae94483762` p50 41,4 ms, >=60/min 29,3 ; `stackop-2600`
p50 38,3, >=60/min 10,0 → **indéterminé** (1 run/bras, IC non calculable).
