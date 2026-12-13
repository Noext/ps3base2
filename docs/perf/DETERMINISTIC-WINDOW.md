# DETERMINISTIC-WINDOW — fenêtre courte `ly-` (analyse, aucun run)

Sources : `REGIMES` (`0bde05a6`), `frames.bin` recalculé (`draws>0`, vb
estimé `round(gap/16,667)`) ; cohorte primaire = 5 manches A md5
`fbb1c43f…`, secondaire N=16. Validation exacte (n:draws/image) :
1445:987, 1472:1004, 1440:1016, 1332:1074, 1306:1116. `t` = s depuis
`W0=t_inj+5,20` ; spread = `(max−min)/médiane`, N=5.

| Tranche | 0-5 | 5-10 | 10-15 | 15-20 | 20-25 | 25-30 | 30-35 | 35-40 | 40-45 | 45-50 | 50-55 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| draws/image (méd.) | 1138 | 1010 | 973 | 916 | 1123 | 981 | 1081 | 1058 | 1118 | 1161 | 1128 |
| spread % | 11,2 | 11,9 | **8,7** | 22,4 | 24,0 | 27,1 | 43,1 | 47,4 | 11,4 | 30,9 | 14,9 |

§1 Concordance : ±5 % partout jamais tenu (seul 10-15 s ≤10 %).
Fenêtres `[0,20)` : spread 9,1 % (N=5), 10,5 % (N=16). Divergence dès
`t=15` s, durable (20-40 s : 24-47 %, N=16 ≤72 %). Durée max : 20 s.

| Option | Charge `[0,L)` | Stabilité archive | Coût |
|---|---|---|---|
| (a) `[0,20)` `ly-@0.20:25` | 1003 (948-1040) | `s(%≥3)` 18,1→11,1 pts ; ABBA \|A1−A2\| 13,4→3,0 pts | −37 s/manche |
| (a-bis) `[0,15)` `ly-@0.20:20` | 1016 (959-1051) | `s` 10,1 pts ; ABBA \|A1−A2\| 11,1 pts (échoue) | −42 s/manche |
| (b) arrêt fixe ≤20 s | = (a) | non archivée | = (a) |
| (c) fixe `WALK_SCHED_FIXE=1` | ≈1050-1080, ≥3 vb ≈1 % | 0 manche archivée ; fenêtre flips+5,2→62,2 | gain nul sans retouche |

§2 (a) domine : seule charge vérifiée ; (c) mesure la scène de départ.
§3 Verdict : `[0,20)` n≈485/manche (468-511, min N=16 : 405) — ≥300 tenu,
≥1000 seulement poolé ABBA (≈1000/bras). `VB-THRESHOLDS` : méthode
Newcombe valide, seuils recalculés `%≥3` estimé poolé 38,3 %, IC95
≈6,1 pts (simple) / ≈4,3 pts (ABBA), MDE80 ≈8,7/≈6,2 pts : cible 5,8 pts
= ABBA poolé ; `%≥4` 2,9 % garde-fou. Estimé seul, jamais mélangé exact.
§4 Conclusion : **fenêtre `[t_inj+5,20 ; t_inj+25,20]`,
`WALK_SCHED='ly-@0.20:25'`**, lecture ABBA poolée ; extracteurs fair à
tronquer à `+25,20` (session console). Garde-fous : spread draws >10 %
ou \|A1−A2\| >5 pts ⇒ non concluant.
