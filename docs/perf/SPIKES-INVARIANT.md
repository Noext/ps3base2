# SPIKES-INVARIANT — ≥60 ms : +36 ms fixes, aucune signature

**Verdict.** Aucune signature commune : shader/texmask (LR 1,2–1,8), draws,
uploads, fichiers, position. Images isolées, **coût additif ~36 ms**, ~11/min (5 runs GTA,
32 631 images, 254 pics, `t ≥ 110 s`).

- Excès médian 35–38 ms pour une base de 38–44 ms ; image suivante non raccourcie
  (40,2 vs 39,2 ms) : temps ajouté, pas déplacé. Draws et p95 identiques au témoin.
- Seuls enrichissements : PPM dump LR 31–40 (6–8 % des pics), `shader dumped` 2–4 % ;
  `fs: open` et `audio`/`spu` 0 %, uploads 0–7 %, pipelines 0.
- Positions non corrélées entre runs (r −0,61…+0,48), en % ou en index d'image ;
  pics isolés, écart 2–4 s : pas de scénario.
- 9,5–13,9/min ne départage pas « par seconde » de « par image » ; builds instrumentés :
  17–91/min, excès 14–24 ms.

**Prochaine mesure.** `stall wall %.1f guest %.1f ctxsw %d` par image : `wall − guest` ≈ 36 ms
avec ctxsw > 0 → préemption hôte ; sinon travail invité.

| run | fps | p50 ms | ≥60 ms | /min | excès p50 | draws pic/témoin | LR max (n≥3) |
|---|---:|---:|---:|---:|---:|---:|---:|
| 198 `runframes-1310` | 22,7 | 43,9 | 29 | 10,4 | +38 | 1223/1229 | 1,6 |
| 218 `stallprobe2b-170` | 23,4 | 42,4 | 54 | 11,1 | +35 | 1226/1294 | 10,2\* |
| 245 `opt3-2100` | 24,3 | 40,8 | 52 | 10,7 | +37 | 1095/1128 | 2,4 |
| 259 `opt3b-2200` | 26,1 | 38,0 | 51 | 10,5 | +36 | 1154/1110 | 3,6 |
| `ppureg2-266` | 25,1 | 39,2 | 68 | 13,9 | +36 | 1076/1103 | 1,8 |

Draws : `slowframe` seul (8–16 pics/run). LR max à n≥3 ; \* 3 cas sur 54 : bruit (`final bind` ≈ 1 ligne/850 draws).
