# VERDICT-JOURNAL — journal des verdicts (13 déc., aucun run)

Règle de lecture : un levier n'est `prouvé` (sur la cadence) que si Δgap apparié IC95<0 **et** Δ≥3 vb<0, sur une session valide ; tout le reste est `estimé` ou `clos`. Une ligne par levier ; chiffre retenu = apparié/ajusté des sources, 0 ms de gap compté quand la cadence n'est pas prouvée. Deux affirmations distinctes : (a) le Δdraw (coût par draw) peut être prouvé indépendamment ; (b) la cadence (Δgap/≥3 vb) doit l'être à part. Méthode : **un levier peut être prouvé sur le coût et non prouvé sur la cadence ; les deux ne se confondent pas**.

| Levier | État | Chiffre retenu | Justification |
|---|---|---|---|
| `pipecache` | **Clos — famille mirror/pipe** (`FAMILY-MIRROR-CLOSED`) | 0 ms compté ; Δgap app. −0,25 [−1,27 ; +0,79] | poolé-nul ; plus de soumission |
| `mirror-lite` | **Clos — joué, aucune différence visible** (`FAMILY-MIRROR-CLOSED`) | (a) Δdraw −4,4 ms [−5,2 ; −3,5] (coût vrai) ; (b) cadence : verdict à l'œil 13/12, représentant `mirror-vb2-0902` joué sans effet ; 0 ms compté | famille mirror/pipe close, plus aucune soumission (même si le Δdraw est bon) |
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
| `stageu-lite` | **Clos — famille mirror/pipe** (`FAMILY-MIRROR-CLOSED`) | 0 ms compté | micro-levier d'accompagnement, retiré |
| `frustumcull` | en attente | espéré 0–2 ms | pixel-à-prouver |
| `drawgroups-fix` | en attente | 0 ms direct | sonde-seule |
| `ringmap-fix` | en attente | inconnu | à-livrer |
| `drawbatch-fix` | en attente | inconnu | à-valider |
| `lodcull` | en attente | 0 ms compté | étude-seule |
| `smallcull` | en attente | 0 ms compté | gel-décision |
| `compilation de pipelines` (cause de spike) | **écartée par mesure** | 0 ms | 0 pipeline dans les spikes ; run 211 : 156/156 à `pipelines 0` (`STALLPROBE2-RESULT`) |
| `sommeils du jeu` (`sys_timer_usleep`) | **piste principale, en cours** | à mesurer | 141/240 spikes de la fenêtre monde, 8 468 ms ; durée honorée non vérifiée (`usleepprobe2`) |

Cumul prouvé sur la **cadence** : 0 ms de gap. La famille mirror/pipe est **close au verdict à l'œil (13/12, Maxime, juge final)** : `mirror-vb2-0902`, `mirrorwin-0816`, `mirrorpipepre-0822` joués sans différence visible (`FAMILY-MIRROR-CLOSED`) ; `mirror-lite`, `pipecache`, `stageu-lite`, `winlite`, `pipepre`, `mirrormap`, `spikestack*`, `stack-pdb` retirés des candidats, plus aucune soumission. Le Δdraw −4,4 ms reste un fait de coût, sans valeur cadence. Voie coût-seule close pour le jalon : ratio gap/draw 0,46, 11,6 ms de gap ≈ 25 ms de draw requis (`GAP-VS-DRAW`). Reste en attente : campagne pixel `frustumcull`. Prochaine mesure : `usleepprobe2` (la durée des `sys_timer_usleep` est-elle honorée), avant toute action sur les sommeils — `STALLPROBE2-RESULT` ne prouve que la coïncidence.
