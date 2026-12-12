# pollless-1927 (`9487ca86` sur `76ae9448`) — mécanisme du +6,6 % ?

**Changement.** 9 `wgpuDevicePoll(false)` après créations module/pipeline
(cache-miss) + poll de tête de `draw()` (`!ring`) neutralisés
(`poll_after_create`, défaut) ; `poll_boundary()` ajouté en fin de chunk
(submit) et fin de trame. Kill-switch `PS3BASE_POLL_CHUNK=0`.
Readback/map/init inchangés.

**Logs 20:52 (BA, walk t+5…62 s).** A (`c36ba73b`) : 196 slowframes
(gap méd. 69,9 ms, 194/196 < 100 ms, draw méd. 37,5 ms) contre B : 28
(60,6 ms). `record` méd. 22,3 → 17,4 ms ; `bind` 3,50 → 3,50 ms,
`vertices` ~inchangés ; `fifo busy` fin de manche 91 → 78 % ;
`vblanks/flip` 2,65 → 2,38. Compteurs `poll=0` des deux côtés
(counters off) : aucun gain de poll comptabilisable.

**Artefact probable.** (1) Fenêtres divergentes : draws/frame
1291 → 1088 (−16 %, `comparable=false`) ; normalisé, `record`/draw
ne gagne que ~6 %. (2) A anormale : A antérieures (`c36ba73b`) 40 et
115 slowframes, `record`/draw 14,6/14,5 µs contre A 16,4 µs et B
15,5 µs ici — B n'améliore pas le coût unitaire historique.
(3) En walk, créations ≈ 0 (2 `shader dumped` A et B) : les polls
supprimés n'existent qu'en cache-miss, ils ne peuvent expliquer
−5 ms/trame en régime établi ; `poll_boundary` en rajoute un par
chunk. Gain = charge moindre + A lente ; effet poll au mieux
transitoire (rafales de création/spawn).

**Confirmation (ABA + témoin A/A, 2 sessions).** `frames.bin` apparié,
même trajet : draws/frame ±10 %, fps ≥ +2 % (IC excluant 0),
`record`/draw en baisse, histogramme gap ≥50 ms → 0, A1 ≈ A2 ±2 %.
Sans cela : non adopté.
