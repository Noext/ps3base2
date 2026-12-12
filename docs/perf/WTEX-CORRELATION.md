# WTEX-CORRELATION — les uploads expliquent-ils les spikes ≥50 ms ?

Analyse seule (aucun run), session `20261213-0016-pipecache-abba`,
fenêtre fair : A1 119, B1 66, B2 170 spikes.

## Granularité

- **`wtex`** : ligne tous les 5 000 draws (~0,19 s) ; valeur = delta
  `c_wtex`/`dfr` de la fenêtre (`QueueWriteTexture`). En régime `dfr=1` :
  delta brut de la fenêtre, ni cumulatif, ni par seconde/image.
  Sommes fenêtre : 672/777/2505 ✔.
- **`frames.bin`** : 1 record/present (`t`, `gap`, `tex`, `draws`,
  `uploads`, `upload_kb`). Même horloge `uptime` : r/seconde
  `wtex`↔`uploads` = 0,92/0,95/0,95.

## Corrélations (56 s/manche)

| Manche | r/sec `wtex`↔spikes | r/sec `kb`↔spikes | r/image `gap`↔`tex` | P(spike\|up=0) | P(spike\|up>0) |
|---|---:|---:|---:|---:|---:|
| A1 | −0,11 | −0,13 | 0,15 | 9,0 % | 9,5 % |
| B1 | +0,06 | +0,30 | 0,33 | 4,2 % | 21,2 % |
| B2 | +0,02 | +0,07 | 0,26 | 11,5 % | 15,2 % |

Poolé : r=`wtex` +0,01. Lag ±5 s : aucun pic cohérent. Lag ±1 image :
≤0,07 — ni avant, ni après.

## 10 secondes aux plus gros uploads (wtex, spikes)

| A1 +s | B1 +s | B2 +s |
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

(+s depuis `window_start`.) Plus grosse seconde B2 (377) : 3 spikes ;
secondes à 15–16 spikes : 59–79 uploads seulement.

## Conclusion

Non : **83–95 % des spikes ont zéro upload** (113/119, 55/66, 141/170).
La preuve par image existe déjà (`frames.bin: uploads/upload_kb/tex`) ;
`framebudget`/`frametiming` n'ajoutent rien.
