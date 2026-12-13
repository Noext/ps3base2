# Mesure canonique — cadence de soumission xbox

**Méthode.** Lignes `wgpu: submit(frame): enter` de `ps3base.log` ; horodatage = premier flottant de la ligne (`I 12.345 [tid] …`). Fenêtre = `ts ≥ t_max − 180 s` (log plus court : tout). Intervalles en ms. fps = (n−1)/(t_last−t_first). p50/p95/p99 interpolés. %≤33,4 = part des intervalles ≤33,4 ms. ≥50/min et ≥60/min = intervalles ≥seuil ÷ durée de la fenêtre en minutes. max = plus grand intervalle.

**Pourquoi pas forge.** `histogram_ms.le_33_4` et `game_submitted_frames` comptent des images *soumises* à wgpu, pas *présentées* : un submit peut être remplacé ou jamais présenté ; plusieurs submits peuvent nourrir une image. Un histogramme cumulé ne donne ni intervalles, ni p50/p95/p99, ni débit/minute (aucune durée), et il flatte la cadence.

**Tableau.** 29 des 60 runs forge xbox/gta des 12 dernières heures ont un `ps3base.log` (31 sans journal). n = intervalles de la fenêtre. `*` = écart >10 % avec le superviseur : `223`, `≥60/min` 26,3 mesuré contre 10 annoncé, non reproductible. `188` (n=2) et `232` (n=27) : journaux tronqués, non exploitables.

| run | build-id | gta_walk | n | fps | p50 | p95 | p99 | ≤33,4 % | ≥50/min | ≥60/min | max |
|---:|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 133 | `witness-1950` | non | 6886 | 55.1 | 18.3 | 32.6 | 35.1 | 96.9 | 5.3 | 3.8 | 1630.6 |
| 138 | `frames-hist-vb2-0838` | non | 4091 | 32.4 | 20.2 | 56.2 | 97.9 | 72.0 | 166.1 | 67.4 | 2529.4 |
| 139 | `mirror-vb2-0902` | non | 3966 | 31.4 | 20.3 | 48.8 | 116.0 | 66.0 | 82.2 | 40.4 | 2564.9 |
| 140 | `mirrorwin-0816` | non | 3516 | 27.8 | 32.9 | 51.5 | 164.6 | 54.6 | 96.3 | 48.9 | 2548.4 |
| 141 | `mirrorpipepre-0822` | non | 3506 | 27.1 | 33.6 | 54.2 | 168.6 | 49.4 | 114.8 | 54.8 | 2632.9 |
| 150 | `texmemo2-hist-0322` | non | 3370 | 26.6 | 33.9 | 46.9 | 130.1 | 46.9 | 56.9 | 37.5 | 2523.1 |
| 177 | `mirror-vb2-0902` | oui | 3848 | 21.4 | 46.2 | 54.2 | 62.7 | 0.0 | 225.7 | 18.7 | 146.3 |
| 178 | `mirror-vb2-0902` | oui | 4542 | 25.2 | 39.0 | 46.8 | 59.8 | 8.2 | 34.3 | 15.3 | 529.1 |
| 179 | `mirror-vb2-0902` | oui | 4234 | 23.5 | 42.0 | 50.3 | 62.3 | 2.7 | 79.4 | 16.3 | 192.2 |
| 183 | `mirror-vb2-0902` | oui | 4240 | 23.6 | 42.0 | 48.8 | 62.3 | 1.1 | 49.0 | 16.3 | 109.3 |
| 188 | `mirror-vb2-0902` | oui | 2 | 0.7 | 1345.5 | 1345.5 | 1345.5 | 0.0 | 44.6 | 44.6 | 1345.5 |
| 189 | `frames-hist-vb2-0838` | oui | 4243 | 23.6 | 42.0 | 48.5 | 57.8 | 1.2 | 39.7 | 12.3 | 119.4 |
| 194 | `runframes-1215` | oui | 4348 | 24.2 | 41.2 | 47.0 | 52.7 | 1.8 | 24.0 | 9.3 | 115.2 |
| 196 | `frames-hist-vb2-0838` | oui | 4246 | 23.6 | 41.6 | 50.4 | 59.9 | 3.0 | 81.7 | 14.3 | 771.1 |
| 198 | `runframes-1310` | oui | 4119 | 22.9 | 43.7 | 49.7 | 56.6 | 1.3 | 56.0 | 11.0 | 108.8 |
| 210 | `methodprof-1325` | oui | 4340 | 24.1 | 41.0 | 49.3 | 61.4 | 3.2 | 54.7 | 16.3 | 121.2 |
| 211 | `pipewarm-1320` | oui | 4257 | 23.6 | 41.9 | 48.2 | 60.8 | 0.6 | 37.3 | 15.3 | 164.9 |
| 214 | `stallprobe2-1530` | oui | 4096 | 22.8 | 43.4 | 50.0 | 61.1 | 1.0 | 70.3 | 15.3 | 728.1 |
| 218 | `stallprobe2b-170` | oui | 4113 | 22.8 | 43.4 | 50.2 | 58.1 | 0.3 | 73.7 | 13.0 | 104.7 |
| 223 * | `fps30-1740` | oui | 4042 | 22.5 | 43.0 | 54.6 | 70.9 | 0.3 | 232.0 | 26.3 | 185.7 |
| 225 | `lwmux-wake1-1800` | oui | 4217 | 23.4 | 42.4 | 49.2 | 54.9 | 0.9 | 47.0 | 11.0 | 112.4 |
| 232 | `storefast-1810` | oui | 27 | 10.9 | 33.0 | 229.0 | 1136.5 | 65.4 | 50.3 | 50.3 | 1417.6 |
| 234 | `ppuprof-1900` | oui | 3807 | 21.1 | 47.0 | 56.2 | 62.9 | 0.1 | 359.1 | 24.3 | 115.8 |
| 239 | `schedfix-1930` | oui | 4003 | 22.2 | 43.6 | 63.5 | 76.5 | 2.6 | 215.4 | 99.7 | 118.7 |
| 241 | `ppuprof-1901` | oui | 3863 | 21.5 | 46.2 | 53.2 | 62.6 | 0.3 | 210.0 | 15.7 | 132.2 |
| 245 | `opt3-2100` | oui | 4392 | 24.4 | 40.7 | 46.1 | 52.4 | 0.5 | 19.0 | 9.3 | 125.4 |
| 247 | `ppuprof-1902` | oui | 3892 | 21.6 | 45.7 | 53.5 | 60.5 | 0.1 | 213.0 | 14.3 | 327.7 |
| 259 | `opt3b-2200` | oui | 4549 | 25.3 | 39.2 | 45.3 | 55.9 | 2.7 | 22.3 | 11.3 | 114.6 |
| 266 | `storefast2-2045` | oui | 3562 | 19.8 | 49.9 | 58.5 | 70.2 | 0.0 | 587.7 | 41.0 | 129.2 |

**Rejouer.** `python3 scripts/xbox-submit-intervals.py <ps3base.log> --window 180 [--json]`
