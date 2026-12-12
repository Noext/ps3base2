# XBOX-SPIKES (A/B, 12/12)

Logs A (98 `slowframe`, 74 `phases`), B (131, 72) ; lecture seule.
`wait=gap−draw`. `present`/`fence`/`copies`/`pipelines` (`slowframe`) : 0/229,
jamais cause. `record` = `phases:` ±3 s, absente pendant les gels.

**Primaire exclusif** : (b) wait 145 (A 64, B 81), (a) explosion
`draw` ≥100 ms 30 (13/17), (a) régime mixte 54 (21/33). Chevauchements :
(c) shader 57 (≥3 `shader dumped`/gap ; `created` 3→46/45 puis 76/77
vers 47–51 s, mais `pipeline` ≤0,02 ms : coût en `record`/`draw`) ;
(d) upload 24 (≥10 ou ≥0,5 MB ; `tex` max 12,7/11,3 ms, marqueur) ;
(e) monde 28, 42,8–54 s (`texture images` 3→388/407 live ; aucun
`file:` corrélé, `CdStream` créé ~2,7 s).

Fenêtres : boot <27 s : 9 ; menu 27–42,8 s : 53, (b) à `draw` 0,4 ms,
`draws` 1–7 ; monde : 28 ; pré-marche : 6 ; marche `ly-` (A 88,11 s,
B 86,64 s) : 133 gaps 50–247 ms (`draw` régime ~22 ms + attente).
`cross` vpad 3,6/12,6/25,1/37,3 s sans spike propre. `appels/trame`
A seul (`wtex` 703, `texcrea` 139) :
instrumentation, uploads égaux. A≈B : mêmes archétypes/instants ±1 s
(gel 2,2–2,3 s à 36,6 s, `draws` 130 ; explosion 43–51 s ; régime
~22 ms). B plus dense (131 vs 98), `record` fenêtre plus haut
(123,06 vs 67,25 ms), sans cause nouvelle.

| # | Manche L | t (s) | gap/draw/wait (ms) | uploads (MB) | record ±3 s | Classe | Preuve |
|---|---|---|---|---|---|---|---|
|1|B L11307|46,69|2564,7/2561,9/2,8|13 (1,9)|123,06 @50,91 (+4,2, hors fenêtre)|a+e, c×13, d|L11307 ; phases L11927|
|2|B L10034|36,75|2300,1/4,8/2295,3|0 (0,0)|0,45 @38,62|b menu|L10034 ; L10344|
|3|A L11789|36,57|2238,8/6,3/2232,5|0 (0,0)|0,54 @37,30|b menu|L11789 ; L11989|
|4|A L12981|45,28|2128,3/2117,2/11,1|30 (0,4)|52,25 @45,50|a+e, c×12|L12981 ; L13012|
|5|A L13340|47,84|1723,1/1655,0/68,1|238 (5,6)|52,25 @45,50 (−2,3)|a+e, c×16, d, tex 12,7|L13340|
|6|A L13559|49,53|1698,8/1693,8/5,0|66 (2,5)|67,25 @50,94|a+e, c×20, d|L13559 ; L14489|
|7|B L11804|50,36|1619,4/1614,6/4,8|63 (1,1)|123,06 @50,91|a+e, c×14, d|L11804 ; L11927|
|8|B L664|4,03|1266,0/11,4/1254,6|0 (0,0)|10,40 @6,30 (+2,3)|b boot|L664 ; stall 11,3 ms L663|
|9|B L11131|44,12|1252,0/1249,1/2,9|27 (0,4)|2,41 @41,54 (−2,6)|a+e, c×10|L11131|
|10|A L659|3,78|1234,1/20,4/1213,7|0 (0,0)|9,21 @5,95 (+2,2)|b boot|L659 ; stall 16,2 ms L658|
|11|A L12840|43,15|1084,5/1004,5/80,0|1 (0,1)|52,25 @45,50 (+2,3)|a+e, c×4|L12840|
|12|B L11641|48,74|1010,6/1005,2/5,4|230 (4,9)|123,06 @50,91 (+2,2)|a+e, c×9, d, tex 11,3|L11641|
|13|B L8702|28,08|824,7/0,5/824,2|0 (0,0)|1,33 @28,59|b menu|L8702 ; L8825|
|14|A L10213|28,22|780,1/0,4/779,7|0 (0,0)|0,49 @29,15|b menu|L10213 ; L10483|
|15|A L22148|79,06|728,1/720,5/7,6|0 (0,0)|15,65 @77,89|a régime|L22148 ; created 87 L22149|
|16|B L10961|42,87|583,8/513,0/70,8|1 (0,1)|2,41 @41,54 (−1,3)|a+e, début monde|L10961|
|17|B L10390|39,27|517,9/0,4/517,5|0 (0,0)|0,45 @38,62|b menu|L10390 ; L10344|
|18|A L2263|5,66|509,5/321,3/188,2|2 (1,3)|9,21 @5,95|a boot, c×6, d|L2263 ; L2393|
|19|A L12181|39,06|473,9/0,4/473,5|0 (0,0)|2,04 @39,91|b menu|L12181 ; L12307|
|20|B L11839|50,74|388,6/384,7/3,9|4 (0,0)|123,06 @50,91|a+e, c×15|L11839 ; L11927|

`copies`/`pipelines` : 0/229 et 0/20 ci-dessus.
