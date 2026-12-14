# VERDICT-JOURNAL — journal des verdicts (13 déc., aucun run)

## CONTRAINTE EN TÊTE — aucun environnement ne peut être posé sur Xbox

**Fait vérifié : on ne peut pas transmettre de variable d'environnement à un run Xbox.** `uwp_entry` **pose** l'environnement (aucun héritage du lanceur), il n'y a pas de lecteur `env.txt` dans cet arbre, `settings.ini` ne transporte que les options **déclarées**, et le POST Forge n'a pas de champ `env` pour cette cible. **Chaque DLL agit donc avec ses défauts cuits ; nos kill-switch (`=0`) ne sont utilisables qu'hors console** (atelier, tests locaux).

### Effet sur la lecture des runs de la nuit

1. **Un run sans ligne `features:` est *indéterminé*.** La ligne imprime la valeur **effective** de toutes les options + un `features_hash` (build `gta-e47cb7f78263`) ; sans elle, on ne sait pas ce qui a tourné. Un Δ nul sans `features:` n'est **pas** une preuve de nullité du levier : c'est une absence de mesure. À marquer `indéterminé`, jamais `clos par mesure`.
2. **Un levier armé par variable n'a jamais été armé en console.** Tout raisonnement du type « levier ON vs ON/OFF sur la même DLL » est invalide sur Xbox : deux bras = deux binaires différents, avec le réglage **cuit**. Les entrées de ce journal qui reposent sur un kill-switch non cuit doivent être reclassées `indéterminé`.
3. **Plusieurs résultats nuls de la nuit sont probablement des artefacts, pas des verdicts.** Cas déjà constaté : le build étiqueté « cull 25 % » (`gta-86e8c6e38838`) avait `fraction=0` cuit → run **identique à la base** ; le build figé `gta-2118a1502fdd` (`skipped=275 of 1100 (25,0%)`) est le seul bras cull valable. Un build nommé d'après un levier n'est pas un bras tant que `features:` ne montre pas le levier actif.
4. **Deux builds déposés sont inerts par défaut** (`frustumcull-0515`, `frustumcull-guards-0723`) et **14 variables citées ne sont présentes dans aucun binaire** (`GOWA_AUDIOPRIO`, `BINDLESS`, `FRAMEPROBE2`, `PPUPROF`, `SLEEPPROBE`…) : tout verdict appuyé sur ces noms est à jeter. Détail et pièges : `DEFAULTS.md` ; règle de mesure : `METHODE-MESURE.md`.

**Règle opératoire qui en découle : tout réglage doit être cuit dans le build, et tout build de référence doit porter la ligne `features:`.**


## OBJECTIF-PICS — priorité fixée par le superviseur (13/12, 21 h 23)

**Objectif (nouveau, prioritaire) — sur un run `gta_walk` de 3 minutes mesurées sur la Xbox :**

| critère | cible | état au départ |
|---|---|---|
| images ≥60 ms | **zéro** | 10–11/min |
| images ≥50 ms | **< 5/min** | 20–48/min |
| max | — | 83–112 ms |
| médiane | **≤39 ms avec `-O3`** (ne pas dégrader) | 39,1 ms (`opt3b`) |
| OSD de fin de run | **bande rouge vide** | — |

Méthode de validation : **variante ET base**, intervalles `wgpu: submit(frame): enter` sur les **180 dernières secondes**, **et** capture OSD de fin de run. La médiane vers 33,3 ms vient **ensuite**.

Point de départ : les **30–82 ms « non expliqués »** des images lentes (hors draw, present, fence, sommeil).

Ce que ça change : (a) la sonde `frameprobe` doit d'abord **ne plus créer de pics** (elle a fait 90/min ≥60 ms contre 11 sans) ; (b) l'axe médiane (`encperf`, `stackop`) passe au **second plan** — les entrées de ce journal marquées `second plan` ne sont pas des cibles ; (c) un seul levier de queue à la fois, chacun répondant à une question qui change la suivante.

Règles de la période : **forge seul touche la console** ; **un build-id = un run** ; **au plus 3 runs en file** ; builds par l'atelier `ps3-build-gta` / `ps3-build-lego` (le code lifté y est figé : `ppureg` n'y passe pas) ; **rien sur `winvm` ni `harbor`** ; fidélité PS3 (aucune modification du rendu ni du comportement du jeu, rien de spécifique à un jeu dans le runtime, RPCS3 en documentation seulement) ; sous-agents sans Mistral ; rien de lourd sur noext.

**Règle de validation (rappel, inchangée pour la médiane) : un levier n'est validé que si l'OSD de fin de run est meilleur et que les pics baissent ; un écart de médiane seul ne valide rien.** Méthode de mesure : intervalles entre `wgpu: submit(frame): enter`, 180 dernières secondes.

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
| `-O3` (runtime + PPU) | **second plan (médiane) — dans la base, non validé de bout en bout** | p50 42,6 → **39,1 ms** (≈**3,5 ms**, 8 %) ; ≤33,4 ms 3 % ; ≥50 ms 21/min (base 48), ≥60 ms **11/min (base 11)** ; 25,3 img/s ; images identiques | règle de validation non tenue : la médiane baisse, mais les pics ≥60 ms sont **strictement inchangés** ; gardé dans la base car il ne coûte rien, ce n'est pas une victoire |
| `ppureg2` (GPR en variables locales) | **second plan (médiane) — mesurée, pics inchangés, non validée** | p50 42,6 → **38,7 ms** (≈**3,9 ms**) ; p95 45,0, p99 54,6 ; ≤33,4 ms 3,7 % ; ≥50 ms 48 → 22,7/min ; ≥60 ms 11 → **9,3/min (bruit)** ; 25,5 img/s ; 0 trap, monde rendu | règle non tenue : OSD meilleur, pics ≥60 ms **inchangés** ; `ppureg2` sans `-O3` atteint `opt3b` avec `-O3` ⇒ recouvrement probable, **additivité non prouvée** (`PPUREG2-RESULT`) |

## Mesures du 13/12 (après-midi) — relevé brut

Méthode : **une mesure qui ne s'arme pas n'est pas un résultat ; vérifier la ligne de boot et le compteur avant d'interpréter.**

| Levier | Statut | Chiffre mesuré |
|---|---|---|
| `lwmux-wake1-1800` | clos — aucun gain | p50 42,7 ms ; 23,3 img/s ; 58 images >50 ms/min ; `wake_one=27223`/400 s (~68/s, 2 attendeurs) : pas de tempête de réveils |
| trace `lwmutex` (`ppuprof-1900`) | hors de cause | 2 476 attentes >200 µs sur 480 s, `MainThread` 1 361 ; 886 ms cumulées = 0,18 % du run |
| `schedfix-1930` | clos — dégrade | fps 23,1 ; p50 40,2 ; p95 60,8 ; 11,9 % d'images ≥50 ms contre ~3,3 % en base |
| `storefast-1810` | clos — gel | `flips=1`, monde jamais atteint ; `mark_line` non atomique (deux propriétaires du marquage) ; remplacé par `storefast2-2045` (CAS, audit « sûr »), lui-même rejeté |
| `storefast2-2045` | **rejeté — régression médiane et pics** | run #266, monde atteint, pas de gel ; n=3 561 ; **19,8 fps** ; p50 **49,9 ms** ; p95 58,5 ; p99 70,2 ; ≤33,4 ms **0 %** ; ≥50 ms **587/min** ; ≥60 ms **41/min** ; max 129 ms (`STOREFAST2-RESULT`) |
| `storefast2-2045` — réf. base `lwmux-wake1` | référence | p50 42,6 ms ; ≥50 ms 48/min ; ≥60 ms 11/min |
| `storefast2-2045` — réf. `opt3b-2200` | référence | p50 39,1 ms ; ≥50 ms 21/min ; ≥60 ms 11/min |
| `fps30-1740` | clos — inerte | porte `PS3BASE_GAME_HOOKS` fermée (`hooks.cpp:1428`), `install_patches()` jamais appelé : ni ligne de log ni effet |
| `ppuprof-1900/1901` | clos — mauvaise cible | sampler armé sur `main_thread` (thread d'init) au lieu de `MainThread` ; aucune ligne `samples=` ; `-1902` refuse `main_thread` |
| `opt3-2100` / `opt3b-2200` | **second plan (médiane) — non validé** | `-O3` runtime + PPU, images identiques : p50 42,6 (base `lwmux-wake1`) → 39,1 ms ; 25,3 img/s ; p95 45,2, p99 54,0 ; ≤33,4 ms 3 % ; ≥50 ms 21/min, ≥60 ms 11/min — base ≥50 ms 48/min, ≥60 ms 11/min, pics ≥60 **strictement inchangés** |
| `ppureg2-2400` | **second plan (médiane) — mesurée, pics inchangés** | run #266 `run-1797186373614386284-374516`, **0 trap**, monde rendu, `device_lost=0` ; n=4 597 ; **25,5 img/s** ; p50 **38,7 ms** (base 42,6, **≈3,9 ms**), p95 45,0, p99 54,6, ≤33,4 ms 3,7 % ; ≥50 ms 22,7/min (base 48), ≥60 ms **9,3/min (base 11, bruit)** ; max 107,5 ; forge 26,03 fps / 60 s |
| `hostprio-3000` (#270) | **non interprétable** | audio-off + priorité dans le même build ; **37,5 ms ne peut pas être attribué à la priorité** ; trois points appariés ci-dessous (`AUDIOOFF-VS-HOSTPRIO`, `BUILD-CONFIG-DIFF`, `FIDELITY-NOTE`) |
| `ppuprof-1902` | en file | profil corrigé ; attendu `samples= >10000`, `top=` non vide |

### `hostprio-3000` (#270) — NON INTERPRÉTABLE : deux changements dans un build

Le build contient la priorité hôte **et** l'audio-off (patch non commité) : un run, deux changements, donc aucune attribution possible. Points appariés (intervalles `wgpu: submit(frame): enter`, 180 s) :

| build | contenu | p50 |
|---|---|---|
| `hostprio-3000` (#270) | audio-off **+** priorité hôte | **37,5 ms** |
| `gta-523aa5cf79d6` (#271) | priorité hôte **seule** | **47,1 ms** |
| priorité + `-O3` | priorité hôte + `-O3` | **40,5 ms** |
| base vanilla contemporaine | rien | **en cours de mesure** |

Lecture : l'audio coupé porte l'essentiel des 9,6 ms (37,5 contre 47,1) ; la priorité seule ne fait pas mieux que la base `lwmux-wake1` (42,4 ms). **Aucun gain de priorité n'est établi.**

Aucun de ces runs n'ajoute de levier validé. `-O3` abaisse la médiane de ≈3,5 ms (8 %), images identiques, mais laisse les pics ≥60 ms à 11/min : il est conservé dans la base parce qu'il ne coûte rien, pas comme victoire. Piste mutex fermée par la mesure (0,18 % du run, même avec 1 361 attentes sur `MainThread`), réveil de l'élu sans effet, épinglage des threads et limiteur 30 fps écartés (dégradation / inerte), `storefast-1810` invalide par un gel. `storefast2-2045` corrige le gel mais **régresse la médiane (49,9 ms contre 42,6 / 39,1) et les pics (587 et 41/min contre 48/21 et 11/11)** : **rejeté**. Conséquence : **le travail par instruction hors mémoire ne gagne que sur la médiane (`-O3` ≈3,5 ms, `ppureg2` ≈3,9 ms) sans toucher aux pics ; le chemin mémoire est clos.** `stackos-2500` et `stack3-2700` embarquent ce chemin clos : condamnées par construction, à ne jamais soumettre. `ppureg2-2400` est **mesurée** (médiane seule, pics ≥60 ms 9,3 contre 11/min, `PPUREG2-RESULT`) ; `stackop-2600` (pile `-O3` + GPR) est **prête non soumise**, seul cumul image identique encore vivant, et son intérêt est justement de trancher l'additivité ; les mesures `ppuprof-1903` et `fncount-2130` restent prêtes, hors leviers.

Cumul **validé** sur la cadence : 0 ms — aucun levier image identique ne satisfait la règle « OSD meilleur **et** pics en baisse ». `-O3` n'apporte que ≈3,5 ms de médiane, pics ≥60 ms inchangés, et il reste ≈5,7 ms pour p50 ≤ 33,4 ms. La famille mirror/pipe est **close au verdict à l'œil (13/12, Maxime, juge final)** : `mirror-vb2-0902`, `mirrorwin-0816`, `mirrorpipepre-0822` joués sans différence visible (`FAMILY-MIRROR-CLOSED`) ; `mirror-lite`, `pipecache`, `stageu-lite`, `winlite`, `pipepre`, `mirrormap`, `spikestack*`, `stack-pdb` retirés des candidats, plus aucune soumission. Le Δdraw −4,4 ms reste un fait de coût, sans valeur cadence. Voie coût-seule close pour le jalon : ratio gap/draw 0,46, 11,6 ms de gap ≈ 25 ms de draw requis (`GAP-VS-DRAW`). Reste en attente : campagne pixel `frustumcull`. Prochaine mesure, par ordre **OBJECTIF-PICS** : `frameprobe2-3200` (sonde non perturbante, la seule question qui compte : où partent les 30–82 ms hors draw/present/fence/sommeil), puis `logbuf-3100`, `encperf-3050` ; `stackop-2600` (pile `-O3` + GPR) passe au **second plan**, comme tout l'axe médiane. La question des sommeils reste ouverte (`usleepprobe2` : la durée des `sys_timer_usleep` est-elle honorée), avant toute action dessus — `STALLPROBE2-RESULT` ne prouve que la coïncidence.

**#266 — les pics ne sont pas un écart de rendu.** Sur 51 `slowframe` ≥50 ms (ligne non échantillonnée) : médiane gap **56,0 ms** avec draw 25,7, present 0,0, fence 0,0 ⇒ **30 ms hors draw/present/fence** ; pire 107,8 ms avec draw 25,6 ⇒ **82 ms**. La frame médiane du run fait 38,7 ms avec le même draw ⇒ le travail hors rendu passe de **≈13 ms à 30–82 ms**. Les pics sont un burst de travail du **thread principal**, distinct de tous les leviers testés (`-O3`, mémoire, GPR) : `frameprobe-2900` (`logic_ms`, `submit_ms`, `fence_ms`, `cpu_ms`) doit nommer lequel.
