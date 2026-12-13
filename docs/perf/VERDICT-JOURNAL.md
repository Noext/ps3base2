# VERDICT-JOURNAL — journal des verdicts (13 déc., aucun run)

Règle de lecture : un levier n'est `prouvé` (sur la cadence) que si Δgap apparié IC95<0 **et** Δ≥3 vb<0, sur une session valide ; tout le reste est `estimé` ou `clos`. Une ligne par levier ; chiffre retenu = apparié/ajusté des sources, 0 ms de gap compté quand la cadence n'est pas prouvée. Deux affirmations distinctes : (a) le Δdraw (coût par draw) peut être prouvé indépendamment ; (b) la cadence (Δgap/≥3 vb) doit l'être à part. Méthode : **un levier peut être prouvé sur le coût et non prouvé sur la cadence ; les deux ne se confondent pas**.

| Levier | État | Chiffre retenu | Justification |
|---|---|---|---|
| `pipecache` | à refaire | 0 ms compté ; Δgap app. −0,25 [−1,27 ; +0,79] | poolé-nul |
| `mirror-lite` | coût prouvé, cadence non prouvée (session propre requise) | (a) Δdraw **−4,4 ms [−5,2 ; −3,5] prouvé** ; (b) ≥3 vb borné ≈ −6 pts (non prouvé, −13,7 brut apparié), Δgap app. −1,5 à −2,6 ms | Δdraw solide (jamais inversé, tient au retrait) ; biais d'ordre A2 sur ≥3 vb |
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

Cumul prouvé sur la **cadence** : 0 ms de gap — aucun levier ne satisfait encore la règle (Δgap app. IC95<0 **et** Δ≥3 vb<0) sur une session propre. Sur le **coût**, `mirror-lite` est prouvé : Δdraw −4,4 ms [−5,2 ; −3,5] (`MIRROR-ROBUSTNESS`), Δgap apparié toujours négatif (−1,5 à −2,6 ms par manche), ≥3 vb borné à ≈ −6 pts (le −13,7 apparié brut est entaché du biais d'ordre A2 et n'est pas acquis) ; session ABBA invalidée pour la cadence (`MIRROR-LITE-FINAL`), session propre requise avant tout comptage. `pipecache` : mal mesuré, pas nul prouvé — session décisive ≤16 min (`PIPECACHE-VERDICT2`). Voie coût-seule close pour le jalon : ratio gap/draw 0,46, 11,6 ms de gap ≈ 25 ms de draw requis (`GAP-VS-DRAW`). Prochaines mesures : session propre `mirror-lite`, session décisive `pipecache`, `stageu-lite`, puis campagne pixel `frustumcull`.
