# VERDICT-JOURNAL — journal des verdicts (13 déc., aucun run)

Règle de lecture : un levier n'est `prouvé` que si Δgap apparié IC95<0 **et** Δ≥3 vb<0, sur une session valide ; tout le reste est `estimé` ou `clos`. Une ligne par levier ; chiffre retenu = apparié/ajusté des sources, 0 ms compté quand non prouvé.

| Levier | État | Chiffre retenu | Justification |
|---|---|---|---|
| `pipecache` | à refaire | 0 ms compté ; Δgap app. −0,25 [−1,27 ; +0,79] | poolé-nul |
| `mirror-lite` | à refaire | draw −4,4 ; gap −1,95 ms ; ≥3 vb corrigé ≈ −6,5 pts | biais-ordre |
| `finishgate` | clos-négatif | +4,06 ms gap | gap-positif |
| `nopace` | clos-neutre | 0 ms (ajusté +0,2 pt) | ajusté-nul |
| `unifone` | clos-neutre | 0 ms (Δdraw −0,03, IC ∋ 0) | Δ-nul |
| `counterbatch` | clos-neutre | 0 ms (Δdraw IC ∋ 0) | IC-inclut-0 |
| `pollless` | clos-négatif | 0 ms compté (invalide) | sans-frames.bin |
| `vslots2` | clos-négatif | +4,18 ms gap (BA) | BA-défavorable |
| `gridanchor` | fermé par analyse | 0 ms | grille-précise |
| `fifospin` | fermé par analyse | 0 ms | code-mort |
| `bundles` | fermé par analyse | 0 ms | offsets-ring |
| `replay` (command buffers) | fermé par analyse | 0 ms | stabilité-0 |
| `statememo` | fermé par analyse | 0 ms | saved=0 |
| `pipememo` | fermé par analyse | 0 ms | base-élaguée |
| `spikestack2` | à refaire | 0 ms compté (B seul) | A-abortée |
| `drawbatch-0329` | corrompu | 0 ms compté (crash) | crash |
| `ringmap-0455` | corrompu | 0 ms (non lancé) | re-map-impossible |
| `stageu-lite` | en attente | espéré 1–2 µs/draw | non-mesuré |
| `frustumcull` | en attente | espéré 0–2 ms | pixel-à-prouver |
| `drawgroups-fix` | en attente | 0 ms direct | sonde-seule |
| `ringmap-fix` | en attente | inconnu | à-livrer |
| `drawbatch-fix` | en attente | inconnu | à-valider |
| `lodcull` | en attente | 0 ms compté | étude-seule |
| `smallcull` | en attente | 0 ms compté | gel-décision |

Cumul prouvé : 0 ms. Seul estimé conservé : `mirror-lite` (draw −4,4 ms, gap −1,95 ms), non compté tant qu'une session propre n'a pas retranché le biais d'ordre (≥3 vb corrigé ≈ −6,5 pts, `MIRROR-ROBUSTNESS`) ; sa session ABBA était invalidée (`MIRROR-LITE-FINAL`). `pipecache` : mal mesuré, pas nul prouvé — session décisive ≤16 min (`PIPECACHE-VERDICT2`). Voie coût-seule close : ratio gap/draw 0,46, jalon 11,6 ms de gap ≈ 25 ms de draw requis (`GAP-VS-DRAW`). Prochaines mesures : session propre `mirror-lite`, session décisive `pipecache`, `stageu-lite`, puis campagne pixel `frustumcull`.
