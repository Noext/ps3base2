# WTEX-CORRELATION — les uploads de textures expliquent-ils les spikes ≥50 ms ?

Analyse seule (aucun run), session `20261213-0016-pipecache-abba`, fenêtre
fair (`fair-extract.txt`, `ly-`+5,2 s..+62,2 s) : A1 119, B1 66, B2 170 spikes.

## Granularité réelle

- **`wtex` (log)** : ligne « appels/trame » tous les **5 000 draws** (~0,19 s,
  ~4–5 presents) ; valeur = **delta `c_wtex` / `dfr`** sur la fenêtre
  (`wgpuQueueWriteTexture`, émission réelle). En régime établi `dfr=1`
  (20 valeurs de `frame` en fenêtre, ~14 lignes/`frame`), donc le nombre
  imprimé ≈ delta brut de la fenêtre, **ni cumulatif, ni par seconde, ni
  par image**. Sommes fenêtre : 672 / 777 / 2505 ✔.
- **`frames.bin` (GFRM1, 80 o)** : **1 record/present** (`t`, `gap_ms`,
  `tex` ms, `draws`, `uploads`, `upload_kb`, …). Horloge `uptime` commune
  aux deux sources : corrélation par seconde `wtex`↔`uploads` = 0,92/0,95/0,95.

## Corrélations (fenêtre fair, 56 s/manche)

| Manche | r/sec `wtex`↔spikes | r/sec `kb`↔spikes | r/image `gap`↔`tex` | P(spike\|upload=0) | P(spike\|upload>0) |
|---|---:|---:|---:|---:|---:|
| A1 | −0,11 | −0,13 | 0,15 | 8,96 % (113/1261) | 9,5 % (6/63) |
| B1 | +0,06 | +0,30 | 0,33 | 4,17 % (55/1320) | 21,2 % (11/52) |
| B2 | +0,02 | +0,07 | 0,26 | 11,5 % (141/1228) | 15,2 % (29/191) |

Poolé (dé-moyenné par manche, 168 s) : r=`wtex` **+0,01**, r=`kb` +0,05.
Lag ±5 s : aucun pic cohérent (max épars, ex. −4 s en B1 sans réplique).
Lag ±1 image (`uploads[k]` vs `gap[k±1]`) : ≤0,07 partout — **ni avant,
ni après** : pas de causalité décalée détectable.

## 10 secondes aux plus gros uploads (wtex log) — spikes associés

| A1 +s (wtex, spikes) | B1 +s | B2 +s |
|---|---|---|
| +6 (156, 1) | +4 (156, 2) | +36 (377, 3) |
| +13 (45, 1) | +12 (155, 0) | +35 (309, 2) |
| +33 (45, 6) | +6 (56, 2) | +4 (299, 3) |
| +0 (41, 2) | +3 (43, 2) | +5 (150, 0) |
| +19 (34, 0) | +43 (40, 3) | +6 (138, 0) |
| +5 (33, 0) | +17 (37, 0) | +37 (85, 2) |
| +11 (32, 0) | +9 (32, 0) | +3 (82, 7) |
| +8 (30, 1) | +8 (30, 2) | +49 (79, 15) |
| +17 (30, 1) | +0 (25, 5) | +50 (59, 16) |
| +2 (29, 4) | +26 (25, 1) | +47 (55, 6) |

(+s = seconde depuis `window_start`.) La plus grosse seconde d'uploads
de B2 (377) n'a que 3 spikes ; les deux secondes à 15–16 spikes de B2
n'ont que 59–79 uploads.

## Conclusion

Non : la famille « uploads en marche » **ne porte pas** les ≥50 ms.
83–95 % des spikes surviennent sur des images à **zéro upload**
(113/119, 55/66, 141/170) ; la probabilité de spike n'augmente pas avec
les uploads (sauf signal faible B1, 11 cas, incompatible avec A1/B2).
Preuve nécessaire : déjà obtenue par image via `frames.bin` (`uploads`,
`upload_kb`, `tex`) — `framebudget`/`frametiming` n'ajoutent rien ici.
