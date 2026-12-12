# SLOW-FRAME-SIGNATURE — lentes = frames chargées, pas vides

Analyse seule (aucun run), copies `frames.bin`, session
`20261213-0016-pipecache-abba`, fenêtre fair A1/B1/B2.
`<d12f6I` 80 o (`rsx_renderer.cpp:6008`) : 19 champs —
`t,gap,draw,tex,vertices,indices,bind,record,copy,complete,
present,fence,gpu,draws,skipped,uploads,upload_kb,pipelines,
copies`. `copy/skipped/pipelines/copies/gpu` ≡ 0 : inutilisables.

## Lentes vs rapides (médianes)

| bras | draws lente/rapide | tex | lentes > méd. rapide | spike Q1→Q4 draws | upload=0 |
|---|---:|---:|---:|---:|---:|
| A1 (119/1324) | 1229 / 1030 | 0,28/0,27 | 91 % | 1,1 % → 23,6 % | 113/119 |
| B1 (66/1372) | 1197 / 1071 | 0,29/0,27 | 65 % | 2,6 % → 10,3 % | 55/66 |
| B2 (170/1419) | 1116 / 944 | 0,28/0,26 | 92 % | 1,4 % → 33,7 % | 141/170 |
| poolé (355/4115) | 1168 / 1017 | 0,28/0,26 | 81 % | 1,8 % → 21,7 % | 309/355 |

z `draws` +1,15/+0,54/+1,10 (poolé +0,80) ; ρ `gap`~`draws`
+0,30/+0,60/+0,55. `tex` suit `draws` (r +0,24) ; à draws fixés,
écart résiduel ≤0,015 ms. `uploads` : médiane 0 partout.

## `gap = draw + résiduel` (médianes ms)

| bras | lente | rapide |
|---|---|---|
| A1 | 61,3 = 37,4 + 30,2 | 40,4 = 25,2 + 14,9 |
| B1 | 54,3 = 28,6 + 24,1 | 40,2 = 25,1 + 14,9 |
| B2 | 55,4 = 28,1 + 26,9 | 36,4 = 22,9 + 15,3 |

À bin de draws fixé, écart `draw` lente−rapide +1…+5 ms, résiduel
+11…+21 ms. `gap` poolé : p50 39,9, p90 49,1 ; ≥50 ms = 6,5 %
(50–66,7), 1,6 % (66,7–100), 0,4 % (>100).

## Réponse

**(a) charge** sur les compteurs présents, dans les 3 bras —
jamais (b). Mais (c) pour le résiduel : `frames.bin` ne sépare
ni attente flip, ni submit, ni `top1`. Manquent donc
`framebudget` : `draw_ms,top1_ms,submit_ms,wait_ms,vb`.

**Décision par image** : apparier les ≥50 ms A/B sur `total_ms`
(±5 ms), comparer dans la même image `draw_ms/wait_ms/submit_ms`.
`wait` dominant = attente ; `draw_ms/top1` = charge. Juger le
levier sur cette part appariée, pas sur spike/min global.
