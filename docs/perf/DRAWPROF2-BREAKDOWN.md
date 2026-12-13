# DRAWPROF2-BREAKDOWN — 23 µs/draw, dont ~0,1 µs d'état

`drawprof2` n'expose que deux champs, `before mirror` et `mirror` : **aucune** phase
`bind/encode/hash/stage` dans ce format. Régime stable (marginal >2 M draws, quatre runs
concordants : 266, 270, 271, 76ae) : `before` **7 µs**, `mirror` **16 µs**, soit
**23 µs/draw** (~31 ms/image à 1 350 draws). Les `chunk` (400 draws) donnent 19–24 µs/draw
— 16 + ~3 de `flush/finish/submit` — p10 16, p90 51 (stalls de compilation), sans
corrélation avec l'index du chunk ni le nombre de `BEGINPASS` (+0,02). `hash` nul
(`slowframe` 0,0 ms/img) ; `stageu` non journalisé.

L'état est **déjà** mutualisé : cache bind groups 99,98 % de hits (1 470–2 608 misses par
run), `SetPipeline` gardé, `viewport`/`scissor` 2–4 changements/image, 50–53 couples
`vp/fp` distincts pour ~1 350 draws. Supprimer tout `SetBindGroup` redondant ne rendrait
que ≤0,09 µs/draw : **compressible par état ≤1 %**. Le levier image identique reste le
coût par draw : `mirror-lite` (−4,6 µs/draw ABBA, −7,7…−8,5 RADV), `winlite` (0,3–0,9 ms),
`pipepre` (0,12), `residprobes` (0,15–0,3). Plafond réaliste ≈−12 à −17 ms/img, pas 10 ms.

| Poste (mesuré) | µs/draw | ms/img @1350 |
|---|---:|---:|
| `before` programs + indices | 0,6 | 0,8 |
| `before` tex+ubo (dont bind 2,8) | 3,4 | 4,6 |
| `before` vertices (flux RSX) | 1,5 | 2,0 |
| `before` clip/cibles/query/compteurs | 1,5 | 2,0 |
| **`before` total** | **7,0** | **9,5** |
| `mirror` `bind_for` + `SetPipeline` + FFI wgpu | 0,1 | 0,1 |
| `mirror` copies ring + CPU + `DrawIndexed` | 15,9 | 21,5 |
| **`mirror` total** | **16,0** | **21,6** |
| chunk : `flush`/`endpass`/`finish`/`submit` ÷400 | 3,0 | 4,0 |
| **Total par draw** | **23,0** | **31,0** |
| état : cache bind groups | 99,98 % hits | 0,12 |
| état : `vp/fp` distincts / run | 25–29 / 26–29, 50–53 paires | ~27 draws/pipeline |
| état : identique au précédent (échant. 1/1000) | 17–38 % | — |
| état : `state sets`/image | 118–143 (vp/scissor 2–4) | pipeline 0,02 ms/img |
