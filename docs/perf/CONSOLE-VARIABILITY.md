# Variabilité console — chauffe non prouvée

Lecture seule. Sources : `sessions/**`, `fair-session/` (copie de
`20261212-2312-aa2`), `verdict-*.md`, `shots/*/session.log` (59),
`console.lock`. Aucune sonde thermique : ni température, ventilo,
clocks, `uptime`, veille. Seul `device_lost=0`. `loadavg` au
verrou : 2,94 (20:52), 10,05 (22:28), 9,13 (23:12). Repos :
22:36→22:44, forge 22:54→23:10, prise 23:12 (≈1 min libre).

## Référence `c36ba73b`, même code

| Manche | Verrou | fps | % ≥50 ms | Depuis 17:56 |
|---|---|---:|---:|---:|
| 2052 A (2e) | 20:52:12 | 22,90 | n/a* | 176 min |
| 2228 témoin B (1re) | 22:28:06 | 25,26 | n/a* | 272 min |
| 2228 A (2e) | 22:28:06 | 24,59† | n/a* | 272 min |
| 2312 témoin B (1re) | 23:12:15 | 23,52 | 7,46 % | 316 min |
| 2312 A (2e) | 23:12:06 | 25,99 | 6,67 % | 316 min |

\* histogramme faux avant 23:12. † apparié 7 paires.

**Chauffe non étayée** : référence en hausse (22,90→24,59→25,99),
signe BA inversé (+4,75 % puis −9,48 %). Aucun throttling monotone.
Cause des ±10 % : inconnue sans capteur.

## Protocole

Repos ≥10 min sans `Grove.exe` ; chauffe A0 jetée ; ABBA
`--match-draws 10` sur deux sessions ; levier ≥5 % IC∌0.
**Invalidée** si repos <10 min, `draws/flip` >12 %, `DEVICE LOST`,
fenêtre >10 %, A1/A2 >5 % (bande historique 22,9–26,0).

## Sonde DLL (une ligne)

`console_probe6 uptime_s=… gpu_mhz=… cpu_mhz=… fan_pct=… temp_c=…`
au démarrage puis /60 s.
