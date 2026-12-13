# HOSTPRIO-IMAGES — les 41 images ≥50 ms de `hostprio-3000` (#270)

Annexe de `HOSTPRIO-RESULT.md`. Journal `hp-270.log`, build `hostprio-3000`, run
`run-1797193292282942352-384897`. Bornes : `wgpu: submit(frame): enter`, fenêtre des 180
dernières secondes (203,45 → 383,42 s, 4 769 frames).

- **Distribution** : 50–60 ms = 25, 60–80 ms = 14, >80 ms = 2. Total 41 (13,7/min ≥50, 5,3/min ≥60).
- **Groupes** : 30 groupes, 21 images isolées, 20 images en 9 rafales de 2 à 3 (max 3).
- **Run entier** : 209 images ≥50 ms (99 / 53 / 24 / 33 en 50–60 / 60–80 / 80–120 / >120),
  dont 168 avant 190 s : chargement (shaders neufs, `fs: open`, draw 150–2 500 ms).
  Après 190 s, plus aucun shader neuf dans la fenêtre sauf à 267,3 s ; les ouvertures `.obb` y sont routinières (70 dans le run, toutes les ~3,8 s).
- **`vbl_flips`** : le journal ne donne pas de flips par image ; la colonne reprend
  `vblanks/flip` de la sonde `rsx: vblank sonde 5s` la plus proche (moyenne 2,26 sur la fenêtre,
  soit 37,7 ms par flip).
- **`draw (slowframe)`** : le champ `draw` de la ligne `slowframe` quand elle existe (elle est écrite
  après le `submit: enter`, donc elle décrit l'image qui vient de se fermer, à ±1 image près —
  c'est le cas de l'outlier, dont le `draw 167,9 ms` est sur la ligne suivante). 13 des 41
  images ont une ligne `slowframe` (present gap ≥50 ms) ; les 28 autres ne sont ≥50 ms que sur
  l'intervalle `submit: enter` — le flip est resté sous 50 ms, c'est le départ d'encodage qui a glissé.
- Aucun `stall` (compile stall) dans la fenêtre : le seul du run est à 5,39 s. `usleep` apparaît
  dans presque toutes les images mais il est échantillonné 1/500 : présence non concluante.

| # | t (s) | gap (ms) | classe | vblanks/flip (5 s) | draw (`slowframe`, ±1 image) | marqueurs dans l'image |
|---|---|---|---|---|---|---|
| 1 | 209.77 | 73.6 | 60–80 | 2.27 | — | counters |
| 2 | 209.86 | 53.5 | 50–60 | 2.27 | — | presentdiag |
| 3 | 224.35 | 79.8 | 60–80 | 2.22 | — | — |
| 4 | 224.79 | 58.6 | 50–60 | 2.22 | 25,9 ms (gap 66,6) | — |
| 5 | 224.85 | 57.5 | 50–60 | 2.22 | — | counters |
| 6 | 227.58 | 60.8 | 60–80 | 2.22 | — | — |
| 7 | 227.64 | 58.2 | 50–60 | 2.22 | 24,5 ms (gap 72,0) | counters, frametiming |
| 8 | 229.19 | 50.7 | 50–60 | 2.26 | — | file, presentdiag |
| 9 | 238.86 | 74.3 | 60–80 | 2.26 | — | counters |
| 10 | 239.87 | 56.0 | 50–60 | 2.27 | 20,8 ms (gap 58,7) | counters |
| 11 | 240.08 | 73.3 | 60–80 | 2.27 | — | counters, frametiming |
| 12 | 240.61 | 55.4 | 50–60 | 2.27 | — | — |
| 13 | 242.24 | 60.3 | 60–80 | 2.27 | — | — |
| 14 | 249.69 | 51.5 | 50–60 | 2.24 | — | — |
| 15 | 250.12 | 75.8 | 60–80 | 2.24 | — | frametiming |
| 16 | 254.08 | 54.3 | 50–60 | 2.27 | — | — |
| 17 | 258.81 | 58.5 | 50–60 | 2.27 | — | counters |
| 18 | 267.43 | 174.9 | >80 | 2.22 | — | file, shader |
| 19 | 270.31 | 57.7 | 50–60 | 2.38 | 22,1 ms (gap 51,0) | — |
| 20 | 280.33 | 60.8 | 60–80 | 2.33 | — | — |
| 21 | 280.60 | 79.8 | 60–80 | 2.33 | — | — |
| 22 | 285.80 | 64.0 | 60–80 | 2.36 | 19,8 ms (gap 60,9) | — |
| 23 | 289.93 | 60.4 | 60–80 | 2.29 | 26,8 ms (gap 53,4) | — |
| 24 | 294.74 | 54.7 | 50–60 | 2.29 | — | — |
| 25 | 300.87 | 56.7 | 50–60 | 2.22 | 20,6 ms (gap 60,1) | — |
| 26 | 304.75 | 76.4 | 60–80 | 2.17 | — | counters |
| 27 | 307.63 | 51.4 | 50–60 | 2.17 | — | counters |
| 28 | 308.53 | 78.9 | 60–80 | 2.17 | — | — |
| 29 | 315.48 | 56.6 | 50–60 | 2.22 | 21,9 ms (gap 57,4) | — |
| 30 | 321.04 | 87.9 | >80 | 2.11 | 21,0 ms (gap 98,9) | frametiming |
| 31 | 330.08 | 60.6 | 60–80 | 2.26 | 24,4 ms (gap 66,5) | — |
| 32 | 333.38 | 54.7 | 50–60 | 2.26 | — | presentdiag, statusdump |
| 33 | 338.83 | 56.8 | 50–60 | 2.22 | — | counters |
| 34 | 345.00 | 53.9 | 50–60 | 2.27 | — | — |
| 35 | 346.19 | 56.9 | 50–60 | 2.27 | — | — |
| 36 | 346.77 | 58.1 | 50–60 | 2.27 | — | — |
| 37 | 351.68 | 54.0 | 50–60 | 2.34 | — | statusdump |
| 38 | 360.61 | 54.5 | 50–60 | 2.26 | 22,3 ms (gap 56,3) | counters |
| 39 | 375.54 | 56.2 | 50–60 | 2.26 | 22,4 ms (gap 60,5) | — |
| 40 | 383.18 | 58.7 | 50–60 | 2.24 | — | counters |
| 41 | 383.23 | 55.4 | 50–60 | 2.24 | 49,7 ms (gap 58,0) | — |

## Marqueurs présents dans les images (duty cycle du journal, pas une cause)

`counters` (12), `frametiming` (4), `statusdump` (2), `presentdiag` (3), `file` (2), `shader` (1). Ces blocs
tombent dans une fenêtre de 50 ms à hauteur de leur occupation : leur présence n'est pas causale
(cf. `SPIKES-EVIDENCE`). Les 12 images avec `counters` ont le même draw que les autres.

## L'outlier à 174,9 ms (t = 267,435 s)

Ordre exact des lignes, fenêtre 267,260 → 267,435 :

```
267.260074  wgpu: submit(frame): enter        (frame précédente)
267.268191  rsx: vertex program 2431b6052348da93 start 0: ok (32 seen, 0 failures)   <- premier usage
267.268753  wgpu: shader dumped: shader_2dd6d8a1c5b08899.spv (5120 words)            <- dernier shader du run
267.326529  fs: open '/dev_bdvd/PS3_GAME/USRDIR/PS3DataMain.obb' flags 00 -> 14      <- thread BankLoader
267.434996  wgpu: submit(frame): enter
267.437891  slowframe: present gap 174.7 ms: draw 167.9 (tex 0.4, hash 0.0), draws 907,
            pipelines 0, uploads 3 (0.1 MB)
```

Lecture : arrivée d'un **programme de vertex jamais vu** (compilé, `.spv` écrit) et ouverture du
`.obb` par `BankLoader` — début de streaming d'une zone, pas un coût de rendu. Le `.obb` est ouvert
70 fois dans le run (toutes les ~3,8 s) : c'est le **shader neuf** qui date la classe froide, pas
l'ouverture. Aucun autre pic >80 ms après 190 s sauf celui-ci et 321,0 s (87,9 ms, sans marqueur).

## Threads `hostprio:` — 24 lignes, 24 threads, 0 refus

| type | threads | lignes |
|---|---|---|
| hôte moteur | `host`, `audio`, `vblank`, `fifo`, `shader` ×2 | 6 |
| invité (PPU) | `main_thread`, `term`, `_gcm_intr_thread`, `gcm callbacks`, `file`, `TrophyThread`, `CdStream`, `textdb`, `RenderQueue`, `MainThread`, `Movie`, `Bink Snd`, `Bink IO`, `BankLoader`, `audiops3`, `StreamThread`, `auto_load`, `settings_load` | 18 |

Toutes les lignes sont `place: hostprio: tid <n> '<nom>' prio 0 -> 2` ; aucune variante, aucun
`SetThreadPriority` refusé, aucun `spu`, aucun `window`. Ces deux threads **n'existent pas** dans ce
run : rendu headless (`gpu: Vulkan loader not available, running headless`, pas de présenteur donc
pas de thread fenêtre) et `GOWA_SPU_PARK=0`. Rien ne « manque » au sens d'un oubli : le runtime n'a
créé que 24 threads.

## Capture `shot-9.png` (offset 270 s)

`GET /api/runs/run-1797193292282942352-384897/artifacts` → id 3052, 933 954 o, PNG 1920×1080.

**OCR : oui.** `tesseract 5.3.4` (leptonica 1.82) est installé, avec `python3` + PIL pour le
prétraitement. La police OSD est un pixel-font proportionnel : tesseract seul est bruité mais
lisible après inversion + seuil + agrandissement 4×.

| ligne OSD (y) | sortie tesseract | lecture |
|---|---|---|
| 1 (12–42) | `FFS 25 39nS` | `FPS 25` / `39.45` ms |
| 2 (48–78) | `AIM 35 Ally 39 AH 11 =AS` | `MIN 35 AVG 39 MAX 114.5` |
| 7 (264–294) | `5LDW5C 34/189755 WDR5T M141 10012U5` | `SLOWSC 34/… WORST 114.5` |

Recoupement : 1000 / 39,45 = 25,35 fps ≈ le `25` de la ligne 1 ; `MAX 114.5` est cohérent avec le
`worst 114.5` de la ligne 7 et avec la ligne finale du journal (`rsx: flip 10201 … worst 49.7 ms`
couvre une autre fenêtre).

**Bande rouge : présente, donc critère non satisfait.** Ce que l'on peut vérifier sans OCR :
bande pleine de 1 889 × 30 px (x 12–1901, y 336–365), couleur moyenne RGB (101, 41, 39), texte
sombre incrusté d'environ 10 px que tesseract ne lit pas (psm 6/7/13, agrandissement 6×, unsharp :
sortie inexploitable). Sous la bande, 13 traits rouges fins (2–3 px de large, 42–59 px de haut)
entre x 30 et x 764, aucun sur la moitié droite.

## `ppureg2-266` côte à côte

| mesure (180 s) | `hostprio-3000` | `ppureg2-266` |
|---|---|---|
| p50 / p95 / p99 | 37,5 / 42,7 / 48,4 | 38,7 / 45,0 / 54,7 |
| ≥50 / ≥60 / ≥80 (min) | 13,7 / 5,3 / 0,7 | 22,7 / 9,3 / 2,7 |
| 50–60 / 60–80 / >80 | 25 / 14 / 2 | 40 / 20 / 8 |
| `vblanks/flip` moyen | 2,26 (2,11–2,38) | 2,35 (2,21–2,63) |
| images ≥60 avec marqueur de charge | 1 sur 16 (l'outlier) | 0 sur 28 |
| plus longue rafale ≥50 | 3 | 10 (226,0–230,3 s) |

Même population (draw 20–27 ms, present/fence 0, sans marqueur), même forme de groupes ; l'écart de
queue est une **densité** (1,7×) portée par toute la distribution, pas par un type d'image. Cohérent
avec une cadence déjà plus haute chez `ppureg2` (2,35 vblanks/flip = 39,2 ms contre 37,7 ms), donc
moins de marge avant la vblank suivante. `vblanks/flip` étant une moyenne sur 5 s, il ne permet pas
d'attribuer image par image.
