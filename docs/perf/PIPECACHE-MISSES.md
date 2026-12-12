# PIPECACHE-MISSES — 7 créations en B2 (analyse, aucun run)

Session `20261213-0016-pipecache-abba` (`t` vs `t_inj`, marche `+5,2 s`).
Verdict : **non représentatif, aucun bug**. B1 (purgé, `loaded=0`) persiste
112 clés ; B2 relit « 112 keys on disk (0 unreadable) », `missed=0 hits=110`
jusqu'à `+38,7 s`, sans `deferred`/échec : clé/écriture/lecture saines. Ses
7 clés (113→119) sont absentes de B1 : trois dumps SPIR-V inédits (deux
absents des 4 manches ; draws/flip 960 vs 1114), quatre états tardifs de
programmes connus. Aucun doublon (compteurs monotones, hashes distincts).
`SLOWCREATE` (plafond 16+1, 40 ms) ne signale que le boot : seuls
`pipeplan`/`pipecache` comptent la marche. `precreate-walk` (105/36 ≥8/9)
couvre ~30/41 paires de B2, aucune à programme nouveau : réduction, pas 0.

| Manche | `loaded` | créées en marche* | dumps marche | `SLOWCREATE` marche |
|---|---:|---:|---:|---:|
| A1 | — | +12 (94→106) | 3 | 0/17 |
| B1 | 0 | +10 (102→112) | 3 | 0/17 |
| B2 | 112 | +7 (112→119) | 3 | 0/17 |
| A2 | — | +8 (104→112) | 3 | 0/17 |

\* `pipelines_created_walk_first→last` ; B2 : 113 `+14,8 s`, 114 `+17,9 s`,
115 `+46,8 s`, 116 `+51,2 s`, 117 `+51,4 s`, 119 `+56,0 s`.
