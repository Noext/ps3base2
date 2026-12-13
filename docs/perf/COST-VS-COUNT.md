# COST-VS-COUNT — coût/draw ou nombre ?

Charge fixée (950–1050), fenêtre marche, vb estimé. `mirror-lite` : banc seul.

| Manche | draws/img | draw ms | µs/draw | ≥3 vb |
|---|---:|---:|---:|---:|
| `nopace/A` | 987 | 24,1 | 24,5 | 24,2 % |
| `unifone/A` | 1004 | 24,8 | 24,7 | 26,7 % |
| `finishgate/A` | 1016 | 24,9 | 24,6 | 24,3 % |
| `aa-abba/B2` | 1028 | 25,2 | 24,5 | 35,9 % |
| `vslots2/A` | 1004 | 25,4 | 25,5 | 21,6 % |
| `fifospin/B` | 994 | 27,3 | 27,4 | 34,0 % |
| `counterbatch/B` | 979 | 26,0 | 26,6 | 44,2 % |
| `framebudget/B` | 981 | 29,6 | 29,7 | 51,5 % |
| **Poolé (11 090)** | **1007** | **25,7** | **25,5** | **33,8 %** |

`draw` bas (≤25,1 ms) : 29,9 % ; haut (≥26 ms) : 42,0 % (≈3,3 pts/ms).
`gap−draw` stable (13–16 ms) : l'écart est dans `draw`. Hors cas :
`finishgate/B` (18,3 ms, 64,9 %), attente dominante.

Nombre : 0,136–0,206 pts/draw ÷ ≈24,5 µs/draw = **5,5–8,4 pts/ms**,
contre ≈2–4 en coût : le nombre rend **2–3× plus par ms**.

**Verdict.** Les ≈33 % persistent à charge fixée — pas un artefact.
Le coût seul ne suffit pas : ≤5 % exige 9–16 ms retirés (`VB-SAVING-SIM`).
