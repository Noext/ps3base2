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

## Mesures du 13/12 (après-midi) — relevé brut

Méthode : **une mesure qui ne s'arme pas n'est pas un résultat ; vérifier la ligne de boot et le compteur avant d'interpréter.**

| Levier | Statut | Chiffre mesuré |
|---|---|---|
| `lwmux-wake1-1800` | clos — aucun gain | p50 42,7 ms ; 23,3 img/s ; 58 images >50 ms/min ; `wake_one=27223`/400 s (~68/s, 2 attendeurs) : pas de tempête de réveils |
| trace `lwmutex` (`ppuprof-1900`) | hors de cause | 2 476 attentes >200 µs sur 480 s, `MainThread` 1 361 ; 886 ms cumulées = 0,18 % du run |
| `schedfix-1930` | clos — dégrade | fps 23,1 ; p50 40,2 ; p95 60,8 ; 11,9 % d'images ≥50 ms contre ~3,3 % en base |
| `storefast-1810` | clos — gel | `flips=1`, monde jamais atteint ; `mark_line` non atomique (deux propriétaires du marquage) ; remplacé par `storefast2-2045` (CAS, audit « sûr ») |
| `fps30-1740` | clos — inerte | porte `PS3BASE_GAME_HOOKS` fermée (`hooks.cpp:1428`), `install_patches()` jamais appelé : ni ligne de log ni effet |
| `ppuprof-1900/1901` | clos — mauvaise cible | sampler armé sur `main_thread` (thread d'init) au lieu de `MainThread` ; aucune ligne `samples=` ; `-1902` refuse `main_thread` |
| `opt3-2100` | en file | `-O3`, gain attendu 3–8 % (non mesuré) |
| `ppuprof-1902` | en file | profil corrigé ; attendu `samples= >10000`, `top=` non vide |

Aucun de ces runs n'ajoute de ms prouvée : piste mutex fermée par la mesure (0,18 % du run, même avec 1 361 attentes sur `MainThread`), réveil de l'élu sans effet, épinglage des threads et limiteur 30 fps écartés (dégradation / inerte), `storefast-1810` invalide par un gel. Il ne reste en attente que `opt3-2100` (coût CPU, 3–8 % espérés) et `ppuprof-1902` (profil, pas un levier).

Cumul prouvé sur la **cadence** : 0 ms de gap. La famille mirror/pipe est **close au verdict à l'œil (13/12, Maxime, juge final)** : `mirror-vb2-0902`, `mirrorwin-0816`, `mirrorpipepre-0822` joués sans différence visible (`FAMILY-MIRROR-CLOSED`) ; `mirror-lite`, `pipecache`, `stageu-lite`, `winlite`, `pipepre`, `mirrormap`, `spikestack*`, `stack-pdb` retirés des candidats, plus aucune soumission. Le Δdraw −4,4 ms reste un fait de coût, sans valeur cadence. Voie coût-seule close pour le jalon : ratio gap/draw 0,46, 11,6 ms de gap ≈ 25 ms de draw requis (`GAP-VS-DRAW`). Reste en attente : campagne pixel `frustumcull`. Prochaine mesure : `usleepprobe2` (la durée des `sys_timer_usleep` est-elle honorée), avant toute action sur les sommeils — `STALLPROBE2-RESULT` ne prouve que la coïncidence.
