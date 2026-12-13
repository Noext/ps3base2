# RUNS-BASELINE — runs GTA exécutés

`/api/runs?limit=200` + `/metrics` + `/artifacts` (forge, 13/12 15:35). **72 runs `game=gta`** : 21 `gta_walk`, 44 `gta_drive`, 7 `boot_menu` ; **20** ont des métriques fps (12 walk, 7 drive, 1 boot_menu), 52 sont abort/failed/imports.

Colonnes : durée = finished−created, fenêtre = `window.duration_s`, fps = flips, P50/P95/P99 = `frame_time_ms` du log (`†` = run, sinon monde), spikes>50 par 60 s et par minute monde, freezes > 1 s. **Rien de `frametimeline.csv`.**

## `gta_walk` — référence

| date | seq | build | durée (s) | fenêtre (s) | fps moy / min | P50 | P95 | P99 | spikes>50 (60 s) | spikes/min (monde) | freezes | flips | Maxime ? | artefact |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 12/13 10:44 | 177 | `mirror-vb2-0902` | 558 | 59.0 | 22.38 / 20.21 | 44.2† | 53.6 | 65.8 | 97 | — | 6 | 1320 | inconnu | ok |
| 12/13 10:49 | 178 | `mirror-vb2-0902` | 516 | 58.5 | 25.65 / 23.79 | 39.1 | 47.1 | 61.1 | 10 | 39.1 | 6 | 1500 | inconnu | ok |
| 12/13 10:54 | 179 | `mirror-vb2-0902` | 847 | 59.7 | 22.13 / 19.52 | 42.1 | 50.3 | 63.4 | 137 | 80.2 | 6 | 1320 | inconnu | ok |
| 12/13 11:28 | 183 | `mirror-vb2-0902` | 865 | 57.7 | 23.93 / 22.66 | 39.2† | 48.6 | 78.2 | 32 | — | 6 | 1380 | inconnu | ok |
| 12/13 11:33 | 189 | `frames-hist-vb2-0838` | 308 | 58.2 | 23.70 / 22.26 | 39.3† | 48.3 | 72.6 | 27 | — | 6 | 1380 | inconnu | ok |
| 12/13 12:04 | 194 | `runframes-1215` | 320 | 59.5 | 24.21 / 23.15 | 38.4† | 46.8 | 61.7 | 10 | — | 6 | 1440 | inconnu | ok |
| 12/13 12:11 | 196 | `frames-hist-vb2-0838` | 357 | 59.4 | 21.23 / 15.81 | 38.1† | 49.6 | 71.0 | 182 | — | 6 | 1260 | inconnu | ok |
| 12/13 12:34 | 198 | `runframes-1310` | 313 | 58.6 | 22.54 / 21.42 | 43.7 | 49.7 | 58.5 | 53 | 55.2 | 6 | 1320 | inconnu | ok |
| 12/13 13:24 | 210 | `methodprof-1325` | 622 | 58.0 | 24.84 / 23.38 | 41.1 | 49.6 | 62.4 | 22 | 62.5 | 6 | 1440 | inconnu | ok |
| 12/13 13:30 | 211 | `pipewarm-1320` | 761 | 58.6 | 23.55 / 22.81 | 41.8 | 48.5 | 61.6 | 34 | 43.5 | 6 | 1380 | inconnu | ok |
| 12/13 14:05 | 214 | `stallprobe2-1530` | 320 | 59.9 | 23.05 / 22.07 | 43.4 | 50.1 | 61.8 | 52 | 70.9 | 6 | 1380 | inconnu | ok |
| 12/13 14:35 | 218 | `stallprobe2b-170` | 610 | 57.6 | 22.90 / 21.00 | 42.4 | 49.9 | 61.0 | 64 | 66.2 | 4 | 1320 | inconnu | ok |

## `gta_drive` — historique, **interdit depuis le 13/12**

| date | seq | build | durée (s) | fenêtre (s) | fps moy / min | P50 | P95 | P99 | spikes>50 (60 s) | spikes/min (monde) | freezes | flips | Maxime ? | artefact |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 12/13 04:41 | 121 | `witness-1950` | 257 | 59.1 | 59.91 / 58.20 | — | — | — | — | — | — | 3540 | inconnu | ok |
| 12/13 08:09 | 133 | `witness-1950` | 212 | 59.1 | 59.88 / 56.44 | 18.3† | 32.6 | 35.1 | 1 | — | 1 | 3540 | inconnu | ⚠ périmé |
| 12/13 08:45 | 138 | `frames-hist-vb2-0838` | 174 | 58.0 | 18.61 / 9.60 | 20.3† | 56.2 | 97.9 | 304 | — | 6 | 1080 | inconnu | ⚠ périmé |
| 12/13 08:48 | 139 | `mirror-vb2-0902` | 164 | 54.1 | 21.06 / 11.21 | 20.3† | 49.0 | 116.0 | 135 | — | 6 | 1140 | **oui** | ⚠ périmé |
| 12/13 08:54 | 140 | `mirrorwin-0816` | 167 | 58.7 | 25.54 / 19.25 | 32.9† | 52.2 | 165.4 | 138 | — | 6 | 1500 | **oui** | ⚠ périmé |
| 12/13 08:57 | 141 | `mirrorpipepre-0822` | 320 | 58.5 | 23.60 / 20.00 | 33.5† | 53.9 | 168.6 | 153 | — | 4 | 1380 | **oui** | ⚠ périmé |
| 12/13 08:59 | 150 | `texmemo2-hist-0322` | 478 | 59.3 | 26.31 / 18.49 | 33.9† | 46.9 | 130.1 | 52 | — | 6 | 1560 | inconnu | ⚠ périmé |

Hors tableau : `boot_menu` 110→116 (116 : 59,94 fps, `ENVIRONNEMENT KO`) et imports (sans métrique).

### Artefacts périmés

Six runs (133, 138, 139, 140, 141, 150) partagent le **même `frametimeline.csv`** (688 037 o, `37490bfa…`) : empreinte identique = périmé, l'API ne le signale pas. Aucune colonne n'en dépend ; 133 et 150 (59,9 / 26,3 fps) sont hors-jeu.

### Joué par Maxime ?

Aucun champ API. Seuls **139, 140, 141** sont attestés joués (`BASELINE-JOUE.md`) ; le reste `inconnu`.

### Synthèse

`gta_walk` **n = 12** : P50 médian **41,4 ms** (38,1→44,2), P95 49,6, P99 62,1 ; spikes > 50 ms médian **43** par 60 s (10→182), **62,5/min** monde ; 6 freezes > 1 s par run. `gta_drive` (n = 7) non comparable → exclu.

### Seuil `fps30-1740`

Retenu si **P50 < 36 ms** (−13 % vs 41,4 ; ≈ 27,8 fps) **et** spikes en baisse : **< 43** par 60 s et **< 62,5/min** monde, à portée « monde » identique. Sans P50 monde ou avec CSV partagé : non concluant.
