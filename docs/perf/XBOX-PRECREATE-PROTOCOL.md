# Xbox — A/B pré-création des pipelines vs `c36ba73b` (protocole prêt, non exécuté)

**Statut : protocole + script de session prêts, AUCUNE session console
lancée, DLL B non encore scellée.** Travaux en amont :
`XBOX-SHADER-SPIKES.md` (famille 1), `XBOX-BINDLAYOUT-PROTOCOL.md` (modèle),
branche `perf/precreate` (`b5ec04d4`, parent `76ae9448`).

Question : la pré-création *au chargement* (plan `PPK2` + mots SPIR-V
persistés `PPW1`, `precreate_at_load` avant le 1er draw) supprime-t-elle, sur
Xbox/D3D12 elle-même, les compilations synchrones du thread RSX qui causent
les spikes de marche — contre la référence `c36ba73b` ?

Faits validés en amont (à ne pas redériver en session,
`XBOX-SHADER-SPIKES.md`) :

- **Coût actuel** : `SLOWCREATE pipeline` médiane 139/144 ms, max 696/741 ms ;
  59/61 (A) et 59/62 (B) dumps à ±1,5 s d'un `slowframe draw≥100 ms` ;
  rafale 42–54 s : 45/42 dumps, +81/+79 pipelines créés, draws 1,0–2,6 s.
- **Cause racine Xbox vierge** : `pipeplan: 0 keys loaded`, 0 écriture — sur
  Windows, `std::rename` refuse d'écraser `wgpu-pipeplan.bin` existant et
  `shader_cache/` pouvait ne pas exister au 1er pipeline : plan gelé à la
  1re écriture, silencieusement. Le levier corrige ces deux points
  (`std::filesystem::rename` + création du dossier, échecs journalisés) en plus
  de la pré-création proprement dite.
- **Levier** (`perf/precreate` `b5ec04d4`, diff = `wgpu_backend.cpp` seul,
  282+/9−) : persistance des mots SPIR-V par hash de programme
  (`shader_cache/wgpu-words.bin`, append 1×/programme), égalité `PipeKey`
  champ-à-champ (padding non spécifié : clang y laisse des octets poubelle,
  556/624 records doublons mesurés), puis `precreate_at_load()` en fin
  d'`init()` : chaque clé complète du plan (les deux programmes ont leurs
  mots) est créée hors chemin de draw, avec formats/blend/depth/inputs de la
  clé elle-même ; clé incomplète ⇒ fallback on-demand inchangé.
  Kill-switch : `PS3BASE_PRECREATE=0`.

**Une seule variable** : B est construit **depuis `76ae9448` + uniquement ce
levier**. Pas de `base76` (`0db9c388`), pas de `vtxcache`, pas de bindlayout.
Tout écart autre que `wgpu_backend.cpp` invalide la comparaison (vérifié au
scellement, §0).

### Provenance (vérifiée en lecture seule le 12/12)

| objet | valeur vérifiée |
|---|---|
| `76ae9448` | « base qui marche : 5afa2221 + fichiers gpu du retrait du drain (= c36ba73b) » |
| `c36ba73b` | identique à `76ae9448` (même arbre) ; DLL de référence `/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll`, md5 `c36ba73beeb2ce327c031a3249c4a6ff`, 69 076 418 o |
| `perf/precreate` | `b5ec04d4`, parent `76ae9448` ; `git diff --stat` = `runtime/src/gpu/wgpu_backend.cpp` seul (282+/9−) |
| `XBOX-PRECREATE.md` | **absent** (vérifié : aucun fichier de ce nom dans `perf-precreate` ni `perf-final`) — ce protocole le remplace pour la session |
| DLL B | **à sceller** : build depuis `76ae9448`+levier seul, profil `gta`/`BLES02219`, bac `unif-uwp-xl`, sondes OFF ; artefact `/root/Dev/ps3/artifacts/xbox/ps3base_uwp-precreate-<build-id>.dll` + `B_MD5`/`B_SIZE`/`EXPECT_B_ID` à passer au script (§0) |

### Règle de transfert — plus aucun dépôt intermédiaire sur noext

Identique au protocole bindlayout : bac → bac par liens signés +
`sandbox_fetch` ; bac → VM Windows par lien + `curl.exe` ; bac → partage
Xbox : `curl -fsL <lien> | smbclient -A /root/.config/xbox-smb-rw.auth
//192.168.100.100/xbox-dev -D gta-unif -c "put /dev/stdin ps3base_uwp.dll"`,
puis md5 relu par `smbclient -Tc - | tar -xOf - | md5sum` (aucune copie
locale) ; aucun fichier > 50 Mo dans `/tmp` ; artefacts dans
`/root/Dev/ps3/artifacts`.

## 0. Scellement de B (à faire avant toute session, hors console)

```sh
WT=/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/perf-precreate   # perf/precreate b5ec04d4
git -C "$WT" log --oneline -2          # b5ec04d4 puis 76ae9448 (parent = base seule)
git -C "$WT" diff 76ae9448..HEAD --stat# wgpu_backend.cpp SEUL attendu
# build UWP gta/BLES02219 (mêmes flags que bindlayout-clean-1435), sondes OFF,
# puis sceller sous /root/Dev/ps3/artifacts/xbox/ps3base_uwp-precreate-<id>.dll
# et relever : md5sum (B_MD5), stat -c %s (B_SIZE),
#   grep -a -c '<build-id>' <dll> = 1, dll-preflight.py = OK.
```

Le script refuse un `B_MD5` vide en lien signé et signale toute source B
hors motif `ps3base_uwp-precreate-*.dll` — jamais de fallback silencieux sur
`bindlayout-clean-1435` (autre levier = variable mélangée).

## 1. Constantes de session (reprises des protocoles validés)

| objet | valeur |
|---|---|
| verrou | `/root/Dev/ps3/console.lock` (`flock -n`, fd 9, ligne `agent ISO pid=…`) |
| portail | `https://192.168.100.6:11443` (CSRF cookie + en-tête) |
| paquet | `local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe`, AUMID `local.privategrove.unif_6w2t429x7kbpe!App` |
| partage | `//192.168.100.100/xbox-dev`, dossier `gta-unif`, DLL `ps3base_uwp.dll` |
| auth SMB | `/root/.config/xbox-smb-rw.auth` passé directement à `smbclient -A` (jamais affiché) |
| référence A | `/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll`, md5 `c36ba73bee…`, 69 076 418 o (= `76ae9448`) |
| candidate B | `precreate-<build-id>` depuis `76ae9448` + levier seul ; md5/taille relevés au scellement (§0), passés en `B_MD5=`/`B_SIZE=`/`EXPECT_B_ID=` |
| nav / marche | `loop… cross@` jusqu'à `draws > 1 000 000` ET `flips > 2 000` ; marche `ly-@0.20:62`, 60 s (`t0/t30/t60`) |
| budget | ABBA : 4 200 s (4 manches, même prise de verrou) ; AB/BA : 2 400 s |
| fenêtre | dernière injection `ly- … for 62`, fit `t_inj+5,20 → t_inj+62,20` (même fenêtre que `xbox-metrics.py`) |

Interdits (inchangés) : `local.privatelego.*`, `local.privategrove.shell`
(étalon, aucun lancement). N'arrêter que le PFN `unif` ci-dessus ; refuser
si un `Grove.exe` d'un autre paquet tourne. **Chunk par défaut (400), ne
rien poser** — bras apparié A/B, comme bindlayout.

## 2. Séquence de session — script final (à exécuter seulement après autorisation)

Une session console, manches appariées dans la **même prise de verrou**
(règle projet : A/B dans la même minute autant que possible), orchestrée par :

```
/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/perf-final/scripts/xbox-precreate-ab-session.sh
```
(copie durable : `/root/Dev/ps3/xbox-proof/scripts/xbox-precreate-ab-session.sh`)

### Ordre — ABBA par défaut, objectif 2 sessions

| ordre | manches | quand |
|---|---|---|
| `ABBA` (défaut) | A1 B1 B2 A2 | encadre la dérive thermique/session ; 1 session de 4 manches |
| `AB` / `BA` | A B / B A | session courte (2 manches) si le temps manque |

Objectif : **2 sessions consécutives** (ex. ABBA puis BA, ou AB puis AB)
avant de conclure. Le script numérote chaque manche (`A1/B1/B2/A2`) pour
garder les preuves séparées ; la comparaison porte sur les moyennes A vs B
des deux sessions. Si le verrou est repris entre deux manches, refaire la
paire dans la même séance et ne comparer que les paires de la même séance.

```sh
# pré-contrôles seuls (fichiers, md5, outils), AUCUN contact console/SMB :
xbox-precreate-ab-session.sh --dry-run
# session réelle (après autorisation §9 et scellement §0) :
B_MD5=<md5> B_SIZE=<octets> EXPECT_B_ID=precreate-<id> \
  xbox-precreate-ab-session.sh [--tag <suffixe>] [--order ABBA|AB|BA] [lien-signe-B|dll-locale-B]
```

Options principales : `B_DLL`/`B_SRC` (lien signé ou DLL locale durable,
défaut premier `ps3base_uwp-precreate-*.dll`), `ORDER=`, `NAV_SECONDS=300`,
`BUDGET=` (4200 en ABBA, 2400 sinon), `WALK_SCHED='ly-@0.20:62'`,
`OUT=/root/Dev/ps3/xbox-proof/precreate-session[-tag]`,
`METRICS_PY=`, `BASE=`/`PFN=`/`AUMID=`/`SMB_AUTH=` (voir `--help`).

Codes retour : `0` session ok + verdict adopte/neutre/rejete ;
`1` abort (restauration tentée par le trap) ; `2` pré-contrôle refusé
(rien touché) ; `3` restauration `c36ba73b` **non prouvée** (alarme) ;
`4` verdict invalide/indéterminé (build-id identiques inclus).

### Garde-fous automatiques (chaque manche)

1. **Porte d'entrée** : md5 du partage relu en flux — possession `c36ba73b…`
   exigée avant la 1re manche (sinon refus, restauration manuelle §3 d'abord).
2. **Verrou** `flock -n` fd 9 + CSRF portail ; refus si `Grove.exe` étranger ;
   arrêt du seul `unif` s'il traîne.
3. **PURGE du cache avant chaque manche** (§6, le piège central) :
   suppression de `shader_cache/wgpu-pipeplan.bin`, `wgpu-pipeplan.tmp`,
   `wgpu-words.bin` (et tentatives sur les emplacements racine LocalState),
   **puis preuve par relecture** (GET doit échouer/vide ; preuve dans
   `purge.log` de la manche). Purge non prouvée ⇒ manche refusée : mieux vaut
   ne pas mesurer qu'hériter du plan/mots de la manche précédente.
4. **Déploiement** de la DLL de la manche (lien signé + pipe, ou fichier
   local durable — jamais `/tmp`) ; md5 relu en flux, ≠ attendu ⇒ abort +
   restauration ; `fps_overlay=3` + `vpad.txt` `ly-@0.20:62` déposés **et
   relus** ; **aucune** sentinelle de sonde (`probe_gpu`, `ledger`,
   `critpath`) — DLL prod ; chunk : ne rien poser (défaut 400).
5. **Lancement + nav** `cross@` jusqu'au monde (`draws>1M` ET `flips>2000`)
   avec build-id vérifié (A=`unversioned`, B=`precreate-*` ou tout sauf
   `unversioned` si `EXPECT_B_ID` non fixé — autre valeur = manche invalide).
6. **Marche 60 s**, captures `t0/t30/t60.png`, `ps3base.log` récupéré
   (requis) — `frameprof.csv`/`critpath.bin` présents = manche contaminée,
   abort. Extraction compteurs §4 écrite dans `precreate-extract.txt`.
7. **Rollback A après chaque manche** : restauration `c36ba73b` prouvée par
   md5 relu en flux après **chaque** manche et en trap `EXIT`
   (INT/TERM/HUP rejoue arrêt + restauration + verrou ; non prouvée ⇒ code 3).

## 3. Sauvegarde / restauration `c36ba73b` (obligatoire, même en échec)

Procédure identique au protocole bindlayout §3 (auth
`/root/.config/xbox-smb-rw.auth`, `put` + md5 relu par flux tar, 3 essais,
preuve = `c36ba73beeb2ce327c031a3249c4a6ff` / 69 076 418 o). Le script la
rejoue après chaque manche et en trap `EXIT` ; échec après 3 essais :
alarme, ne plus lancer de manche, signaler au superviseur (exit 3).

## 4. Métriques et critère de succès

Fenêtre marche = **dernière** injection `ly- … for 62`, fit
`t_inj+5,20 → t_inj+62,20` (même fenêtre que `xbox-metrics.py`). Extraction
par manche dans `precreate-extract.txt` (script §2.6) ; annexe fps appariée
`metrics-paired.{json,md}` jointe mais **non décisive seule**.

**Succès de B (toutes conditions, sur chaque manche B, fenêtre marche) :**

1. **0 `shader dumped`** pendant la marche (et 0 `SLOWCREATE shader` /
   `SLOWCREATE pipeline` en marche) : plus aucune compilation sur le chemin
   de draw. Au boot/menu, les dumps déplacés sont attendus au 1er lancement ;
   au 2e lancement (B2, cache purgé mais plan/mots régénérés par B1… voir §6)
   ils doivent aussi rester 0 en marche.
2. **`pipelines (created)` plat dès le menu** : la série des compteurs
   `counters: … pipelines N (created C)` ne croît plus entre le menu et la
   fin de marche (`walk_first == walk_last` sur la fenêtre).
3. **Aucune image ≥50 ms attribuable à une compilation** : histogramme des
   intervalles flip sur la fenêtre strictement réduit vs A sur la classe
   ≥50 ms, et max frame (worst/slowframe) inférieur à celui de A.

| métrique | source | lecture |
|---|---|---|
| `shader dumped` (marche) | log, fenêtre | **0 exigé en B** ; A en a ~9–13 (>55 s) |
| `SLOWCREATE shader/pipeline` (marche) | log, fenêtre | **0 exigé en B** ; A : médiane 139–144 ms |
| `pipelines (created)` | série compteurs | **plat dès le menu en B** (A : +23/+29 en marche) |
| histogramme <33,4 / 33,4–50 / ≥50 ms | intervalles flip, fenêtre | parts % A vs B ; ≥50 en baisse en B |
| max frame | `worst` / `present gap`, fenêtre | B < A exigé pour « adopté » |
| fps / `draw` ms | `xbox-metrics.py --paired` (annexe) | informatif : le levier déplace le coût, il ne doit pas dégrader le régime |
| crashes / `DEVICE LOST` | log + processus | **0 exigé** |

- **Adopté** si B satisfait 1+2+3 sur ses manches (0 dump/0 SLOWCREATE en
  marche, `created` plat, part ≥50 ms et max frame < A), 0 crash,
  captures saines.
- **Neutre** si les compteurs sont propres mais l'histogramme/max ne
  s'améliorent pas (compilations déplacées sans gain mesuré) : garder
  `c36ba73b`, ne pas conclure.
- **Rejeté** si B a encore des dumps/SLOWCREATE en marche, si `created`
  croît en marche, si la part ≥50 ms ou le max dégrade, si crash/`DEVICE
  LOST`, capture cassée, ou build-id inattendu (manche invalide, à refaire).

## 5. Preuves à archiver (par session, sous `$OUT`)

- `session.log`, `prev-md5.txt`, `verdict.json` + `verdict.md`,
  `metrics-paired.json/md` (annexe fps) ;
- par manche (`A1|B1|B2|A2/{…}`) : `ps3base.log` (complet), `nav.log`,
  `launch.out`, `share-md5.txt` (md5 relu de la DLL déployée),
  `purge.log` (preuve de purge), `precreate-extract.txt` (compteurs §4),
  `t0/t30/t60.png`, `vpad.txt`/`fps_overlay` lus ;
- scellement B (§0) : md5/taille/build-id relevés + pré-vol
  `dll-preflight.py` ; `git -C perf-precreate diff 76ae9448..HEAD --stat`
  montrant `wgpu_backend.cpp` seul.
- Archivage : `scripts/archive-xbox-session.sh` (manifest + `RESUME`
  chiffré) vers `/root/Dev/ps3/xbox-proof/precreate-session[-tag]/` ;
  aucun fichier > 50 Mo hors artefacts durables, temporaires purgés au trap.

## 6. Pièges

- **Cache persistant entre manches (le piège central)** : `shader_cache/`
  (`<key>.spv` wgpu, `wgpu-pipeplan.bin` PPK2, `wgpu-words.bin` PPW1) et les
  dumps `shader_<hash>.spv` vivent dans LocalState de l'app packagée : ils
  survivent aux changements de DLL. Sans purge, B1 hérite du plan qu'A a
  écrit, B2 hérite de B1, et « 0 dump en marche » est gagné d'avance — A/B
  malhonnête. Le script purge **avant chaque manche** et le prouve par
  relecture (§2.3) ; purge non prouvée ⇒ manche refusée. Nuance honnête :
  les `.spv` du cache GLSL→SPIR-V wgpu et les `shader_*.spv` dumpsés ne
  sont pas énumérables par nom via l'API fichier du portail — leur absence
  se prouve dans le **log** (compteurs §4 = 0), pas dans la purge.
- **Portée DU levier (sémantique du 2e lancement)** : `precreate_at_load`
  ne peut créer que les clés dont les **mots SPIR-V sont persistés** par un
  run précédent de B. Le 1er lancement de B (cache purgé) enregistre plan +
  mots *pendant* la marche (dumps encore présents, attendus) ; le bénéfice
  se mesure au **2e lancement de B avec plan/mots présents** — donc, purge
  honnête oblige : B1 (à froid, plan construit) puis B2 (même DLL, cache
  **re-purgé puis** … non : B2 doit relancer avec le plan/mots que B1 vient
  d'écrire). Concrètement : purger avant A1, B1, A2 ; **ne pas purger entre
  B1 et B2** (B2 = second lancement, plan/mots de B1 en place, purge.log
  absent = attendu et journalisé). Le script purge par défaut avant chaque
  manche — pour ABBA, lancer B2 en sachant que sa purge le ramène à froid
  (alors B2 ≈ B1 et seul le 3e lancement prouverait le levier) : la session
  honnête est donc **B1 (froid) → B2 (chaud, sans purge)**. À défaut de
  pouvoir sauter la purge B2 dans le script, refaire B2 manuellement
  (annexe A) et le noter dans `session.log`.
- **Format cible lié différent** (`XBOX-SHADER-SPIKES.md:29`) : une clé du
  plan créée hors passe lie les formats **de la clé** ; si un draw réel vise
  d'autres formats, la clé pré-créée ne matchera pas ⇒ création on-demand
  en plus (dumps résiduels, pas un échec du levier mais un plafond). Surveiller
  les clés « skipped (no saved SPIR-V words) » du log `precreate:`.
- **Padding `PipeKey`** : l'égalité champ-à-champ fait partie du levier ;
  un plan écrit par un ancien build (padding poubelle clang) est dédupliqué
  au chargement — comparer les `keys loaded` avant/après (« duplicate-padding
  records dropped » journalisé).
- **Sondes traînantes** : `probe_gpu`/`ledger`/`critpath` coûtent cher en
  mesure ; manche contaminée si `frameprof.csv`/`critpath.bin` apparaît ou
  si `probe_gpu ARMED` est journalisé : refaire la manche, pas un neutre.
- **Confusion d'artefacts** : ne jamais juger à la taille ; seul le md5
  relu tranche. Surtout ne pas déployer `bindlayout-clean-1435` par habitude
  (autre levier) : le script le refuse hors motif `precreate-*` (avertissement
  bloquant en dry-run).

## 7. Rollback

Arrêt du seul paquet `unif` (+ preuve « aucun Grove ») ; restauration
`c36ba73b` (§3) md5 relu ; suppression des sentinelles déposées
(`fps_overlay`, `vpad.txt`) ; verrou rendu ; preuves archivées (§5).
Échec de restauration après 3 essais : **arrêt complet**, alarme
superviseur, aucune autre manche avant réparation du partage.

## 8. Phrase d'alerte (à envoyer au superviseur AVANT la session)

> Session Xbox A/B pré-création demandée : A=`c36ba73b` (=`76ae9448`, md5
> `c36ba73bee…`) puis B=`precreate` construit depuis `76ae9448` + levier seul
> (`b5ec04d4`, md5 à sceller §0) sur `gta-unif`, via
> `xbox-precreate-ab-session.sh` (ABBA par défaut, objectif 2 sessions),
> marche `ly-@0.20:62` 60 s, chunk par défaut, purge `shader_cache`/pipeplan
> prouvée avant chaque manche, restauration `c36ba73b` prouvée par md5 relu
> après chaque manche, verrou `console.lock` à prendre. Critère : B en
> marche = 0 `shader dumped`, 0 `SLOWCREATE`, `pipelines (created)` plat dès
> le menu, histogramme ≥50 ms et max frame en baisse vs A, 0 crash.
> Autorisation ? (rien déployé pour l'instant)

## 9. Autorisation

☐ **Autorisation du superviseur obtenue le : ____** (à cocher avant tout
contact console/SMB ; ce protocole seul ne vaut pas autorisation).

## Annexe A — procédure manuelle (secours, si le script est indisponible)

Modèle : `XBOX-BINDLAYOUT-PROTOCOL.md` annexe A, même enchaînement, deux
sessions consécutives (objectif 2) dans la **même prise de verrou** par
session. Pour chaque manche : verrou + CSRF ; refus si `Grove.exe` étranger ;
**purge `shader_cache/`** (plan/mots/dumps) prouvée par relecture — sauf
entre B1 et B2 (§6, second lancement : plan/mots de B1 conservés) ;
déploiement DLL + md5 relu en flux ; `fps_overlay=3`, `vpad.txt`
`ly-@0.20:62` relus ; aucune sentinelle de sonde ni de chunk ; lancement,
nav `cross@` jusqu'au monde avec build-id vérifié ; marche 60 s, captures,
`ps3base.log` ; extraction compteurs §4 ; arrêt, restauration `c36ba73b`
prouvée, « aucun Grove », verrou rendu (trap `EXIT` rejoue tout ; non
prouvée ⇒ alarme).
