# REGIMES — même DLL, deux trajectoires tardives (analyse, aucun run)

Sources : 5 manches A (`xbox-proof/fair-session-*/A`), md5 `fbb1c43f…`,
fenêtre marche `ly-`, vb estimé `round(gap/16,667)`. Recalcul :
`frames.bin` (GFRM1), `frametimeline.csv`, `ps3base.log`.

## Discriminant

Aucun compteur log ne sépare les groupes (tableau 2) : `SLOWCREATE`=17,
`shader dumped` 2–5, Δpipelines 5–13, `bind poll`=0, `fifo busy`
76–83 %, `chunk` 12,2–13,1 ms, `stageu_us` 4,3–4,8 ms, `fps_overlay`
identique ; `wtex/trame` plus haut en BAS. Discriminant net tardif
(≥20 s) : `draws/image` BAS 976–1019 contre HAUT 1150–1158, joint au
résiduel `gap−draw` (tableau 1). À charge égale (<1 000 draws/image),
HAUT est rare (22 images, gap 36,1 ms ≈ BAS) : écart surtout
compositionnel — zone plus lourde — plus ≈3,5 ms de résiduel.
Aucun événement log ne marque la bascule.

## Bascule pendant la session ?

Oui, progressive, jamais au boot : pré-marche ≈1 % ≥3 vb partout
(draws ≈1 050–1 080, `vpad.txt`/`env.txt` identiques). L'arrivée
0–5 s est haute partout (70–95 %) ; les BAS retombent dès 5–20 s, les
HAUT remontent dès 15–25 s et restent à 68–72 % après 20 s (tableau 3 ;
poolé tardif : BAS 18,2 %, HAUT 70,1 %). Gaps unimodaux décalés
(médiane BAS 37,2–38,7 ms < seuil 41,67 ms < HAUT 42,6–42,7 ms) :
bimodalité inter-manche, pas intra-manche.

**Déclencheur proximal trouvé, cause racine non archivée** : tenir un
`draws/image` tardif ≈1 000 (route vérifiée en manche, pas seulement
le `ly-` déclaré). Si la route est identique à l'image près, reste
l'état console — aucun capteur archivé ; sonde requise.

| Manche A (`frames-hist-2332`) | Grp | n | ≥3 vb | gap moy (méd) ms | draw moy (méd) ms | draws/img | record ms | gap−draw ms | `put_wait_us` moy |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `nopace-hist-0124` | BAS | 1445 | 24,2 % | 39,46 (38,05) | 24,14 (23,68) | 987 | 17,32 | 15,32 | 8131 |
| `unifone-hist-2332` | BAS | 1472 | 26,7 % | 38,72 (37,16) | 24,80 (24,87) | 1004 | 17,96 | 13,92 | 6642 |
| `finishgate-fix-0038` | BAS | 1440 | 24,3 % | 39,63 (38,66) | 24,91 (24,63) | 1016 | 17,84 | 14,72 | 7393 |
| `framebudget-hist-0117` | HAUT | 1332 | 57,4 % | 42,72 (42,60) | 25,25 (25,59) | 1074 | 18,13 | 17,48 | 10235 |
| `gridanchor-hist-0025` | HAUT | 1306 | 58,8 % | 43,68 (42,73) | 26,61 (26,43) | 1116 | 19,22 | 17,07 | 9518 |

| Manche | `wtex`/trame | `bgcrea`/trame | `bind create` moy µs | `fifo busy` moy % | `idle sleeps/s` moy | Δpipelines (fenêtre) | `shader dumped` (marche) | `SLOWCREATE` (session) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `nopace-hist-0124` (BAS) | 4,80 | 2,23 | 71283 | 78,9 | 191 | 5 | 2 | 17 |
| `unifone-hist-2332` (BAS) | 9,03 | 9,50 | 99973 | 82,7 | 157 | 13 | 5 | 17 |
| `finishgate-fix-0038` (BAS) | 4,97 | 2,28 | 69748 | 80,6 | 175 | 10 | 3 | 17 |
| `framebudget-hist-0117` (HAUT) | 2,31 | 1,00 | 51352 | 76,3 | 217 | 7 | 2 | 17 |
| `gridanchor-hist-0025` (HAUT) | 1,97 | 0,90 | 61204 | 78,4 | 196 | 8 | 3 | 17 |

| % ≥3 vb par tranche de 5 s (rel. fenêtre) | 0–5 | 5–10 | 10–15 | 15–20 | 20–25 | 25–30 | 30–35 | 35–40 | 40–45 | 45–50 | 50–55 | 55–57 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| `nopace-hist-0124` (BAS) | 89,4 | 20,0 | 54,8 | 37,3 | 8,0 | 14,6 | 9,8 | 17,7 | 32,5 | 5,1 | 6,7 | 3,6 |
| `unifone-hist-2332` (BAS) | 72,4 | 16,9 | 5,8 | 4,4 | 9,6 | 10,9 | 2,7 | 7,0 | 47,9 | 91,7 | 60,0 | 22,6 |
| `finishgate-fix-0038` (BAS) | 94,9 | 29,8 | 35,2 | 39,8 | 7,0 | 11,9 | 15,5 | 22,6 | 15,9 | 16,3 | 7,5 | 3,7 |
| `framebudget-hist-0117` (HAUT) | 70,8 | 14,5 | 26,2 | 25,8 | 46,7 | 59,5 | 66,4 | 69,6 | 81,7 | 92,6 | 92,7 | 68,2 |
| `gridanchor-hist-0025` (HAUT) | 93,0 | 14,2 | 21,9 | 51,3 | 76,6 | 82,1 | 78,4 | 61,2 | 48,3 | 72,9 | 72,7 | 38,8 |
