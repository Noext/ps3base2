# PRECREATE-WALK — session mécanisme (B `precreate-walk-0030`)

**Statut : préparation seule, aucun run.** Paquet relu en flux sur le NAS
(`smbclient -Tc - | tar -xOf -`), jamais copié localement durablement.

## 1. Paquet vérifié (flux, 13/12)

| Élément | Valeur relue |
|---|---|
| B `_candidates/gta/precreate-walk-0030.dll` | 63 608 832 o, md5 `b571bc273bf19d933bf2c3afc8bc0619` = JSON = commande annoncée |
| JSON | `build_id=precreate-walk-0030`, commit `f7dd97e4`, branche `perf/precreate-walk`, base `76ae9448` (= `c36ba73b`) |
| Compteur dans la DLL (ASCII, flux) | `precreate-walk: listed=%llu created=%llu missed=%llu async=%llu sync=%llu` (+ lignes `disabled by PS3BASE_PRECREATE=0` / `TRIVIAL_FS/WGSL_VS`) |
| Kill-switches présents | `PS3BASE_PRECREATE`, `PS3BASE_ASYNC_PIPE`, `PS3BASE_PRECREATE_WALK_BUDGET_MS` |
| Liste embarquée | `kPrecreateWalkList` dans `f7dd97e4:runtime/src/gpu/wgpu_backend.cpp` : **105 clés complètes, 36/40 paires `(vp,fp)`** (40 paires vues ≥8/9 journaux de marche ; états depuis le plan local `7efa4e22…`, 156 enregistrements). Présence en binaire confirmée indirectement : delta `.text` + liste (JSON préflight) ; le tableau source est versionné, jamais édité à la main |
| A `_candidates/gta/frames-hist-2332.dll` | 63 591 936 o, md5 `fbb1c43f067fded4ce823aa051a0584a` relu en flux = JSON |

Sémantique compteurs (`f7dd97e4`, `precreate_walk_at_load()`, fin d'`init()`) :
`listed` = clés examinées (105, avant filtre) ; `created` = clés listées dont
le pipeline existe après la passe de chargement ; `missed` = clés laissées
on-demand (pas de mots persistés, mismatch, ou budget dépassé) ;
`async`/`sync` = créations hors passe de chargement (filet async borné 16 /
synchrone sur le draw). Les deux passes de chargement tournent en synchrone
forcé (`g_precreate_load_sync`) : **elles ne gonflent ni `async` ni `sync`**.
Invariant fin de passe : `listed = created + missed`. Budget passe walk :
`PS3BASE_PRECREATE_WALK_BUDGET_MS`, défaut 20 000 ms.

## 2. ⚠ Bloquant probable : sonde absente de B

Recherche en flux large sur B (ASCII + UTF-16LE) : **aucune** chaîne
`sessionframes`, `GOWA_FRAMES_HIST`, `GOWA_FRAMETIMELINE`, `frametimeline`,
`frames.bin` (seule occurrence source : `rsx_renderer.cpp:5757` historique,
sans armement). Le commit scellé `f7dd97e4` ne diffère de la base que par
`runtime/src/gpu/wgpu_backend.cpp` (+ `poll_wait.h`) : **B ne porte pas la
sonde frames-hist**, contrairement à A (chaînes présentes, flux).

Conséquence `--probe frames-hist` : sources `smb:` non vérifiables au
pré-contrôle (le dry-run passe, exit 0), mais **chaque manche B échouera**
sur `sessionframes armed` absent de `LocalState\session\ps3base.log`
(script l.1406-1413 : `die`, manche refusée) — et l'histogramme
log-averaged y est interdit comme preuve (l.1420-1422). La session telle
qu'ordonnée (A override + `--probe`) **ne peut pas produire de verdict
histogramme**. Options avant lancement (décision superviseur, hors tâche) :
(a) rebuild B = `precreate-walk` + sonde portable, nouveau scellement ;
(b) session sans `--probe` (compteur mécanisme seul, repli log —
`MECHANISM-PROTOCOL` §3 : une session par mécanisme suffit).

## 3. Commande exacte + dry-run

Écrite pour le script `xbox-fair-ab-session.sh` (copies `xbox-proof/scripts/`
et `ps3base2/scripts/` identiques, md5 `dcfdaae5…` ; le dry-run ci-dessous
a tourné sur `xbox-proof/scripts/`, exit 0, **aucun contact console/SMB,
aucun verrou** — seul `turn_guard_check --dry-run` signale
`REFUS console non rendue` à titre informatif, non bloquant en dry-run).

```sh
cd /root/Dev/ps3/xbox-proof
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=b571bc273bf19d933bf2c3afc8bc0619 \
B_SIZE=63608832 \
EXPECT_B_ID=precreate-walk-0030 \
BUDGET=480 \
./scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/precreate-walk-0030.dll' precreate-walk-0030
```

Dry-run correspondant (mêmes variables + `--dry-run`) : plan accepté —
`BA (2 manches, UNE session de 480s)`, A override `smb:` md5/taille/build-id
vérifiés, B `smb:` md5/taille/build-id attendus, restauration = référence
`unversioned` `c36ba73b…`, sonde : preuve `sessionframes armed` exigée par
manche des deux côtés. **Aucun `--require-aa`** (non demandé) ; le
`aa-noise.json` existant (`fair-session/`, `biais-suspect`, Δfps −9,48 %)
serait de toute façon refusé par `--require-aa` (seuil 2 %).

Rappel d'exécution : la purge du script (`purge_cache`, avant **chaque**
manche) supprime `wgpu-pipeplan.bin`/`.tmp` + `wgpu-words.bin` avec preuve
par relecture vide. **Conséquence directe** : la manche B démarre sans mots
persistés → selon la sémantique du code, les 105 clés partent en `missed`
premier lancement (filet async/sync), `created≈0` au chargement. Le
`created≈105` attendu suppose des mots persistés (2e lancement sans purge,
modèle `xbox-warmcache-ab-session.sh` l1→l2, ou `pipecache` 2 boots).
En session fair simple, le compteur mécanisme lu sera donc
`missed≈105` + filet — ce qui ne prouve pas le levier au chargement.

## 4. Ce que la session doit montrer

Compteur à lire (manche B, `ps3base.log` de la manche, famille
`precreate-walk` — `MECHANISM-PROTOCOL` §1 / `MECHANISM-COUNTERS`) :

```
precreate-walk: listed=105 created≈105 missed≈0 async=… sync≈0
```

- `listed=105` : la passe a examiné les 105 clés embarquées.
- `created≈105` **au chargement** (fin d'`init()`, avant le premier draw de
  marche) : les pipelines existent avant d'être demandés — d'où
  `pipelines (created)` plat dès le menu.
- `sync≈0` **en régime** (fenêtre marche `ly-` +5,2→+62,2 s) : les créations
  restantes partent au filet async borné (16), pas en bloquant le draw.
- **0 `SLOWCREATE` bloquant en marche** (shader et pipeline) et
  0 `shader dumped` en marche B : aucune compilation payée sur le chemin
  de frame. (Source pipecache historique : `SLOWCREATE` plafonné 16+1 ne
  signale que le boot — seul `pipelines (created)` + compteur walk comptent
  la marche.)
- Histogramme par image (si sonde armée, cf. §2) : ≥50 ms et `max`/`p99.9`
  en baisse vs A — verdict `MECHANISM-PROTOCOL` §2 (mécanisme d'abord,
  `max`/`p99.9` toujours, `spikes/min` secondaire, fps jamais juge).

**Invalide si** : sonde non armée (`sessionframes armed` absent →
manche refusée par le script, exit 4) ; `missed=105` (aucun mot persisté —
passe inopérante en session fair purgée, cf. §3) ; `sync`↑ en régime stable
(le filet ne sert pas) ; `draws/flip` divergent **>12 %** (fenêtre non
comparable : le script n'alerte qu'à >25 % — contrôle affiché, jamais
invalide chez lui — mais la consigne session fixe la barre à 12 %,
au-delà les deux marches ne décrivent pas la même scène) ;
`created` plat absent dès le menu ; build-id A = B ; DEVICE LOST/crash.

## 5. Couverture attendue (`PIPECACHE-MISSES`) — ce qui n'est pas prouvé

`PIPECACHE-MISSES.md` (commit `dc9298a8`, branche `perf-draws`, absent de
`discovery-split-interior`) : en session pipecache `20261213-0016`, B2
(`loaded=112`, `missed=0 hits=110`) a créé **7 pipelines en marche**
(états nouveaux/tardifs, aucun bug). `precreate-walk` (105 clés / 36 paires
≥8/9) y couvre **~30/41 paires de B2, aucune à programme nouveau** :
réduction des créations en marche, pas zéro.

La session ne prouvera donc **pas** : (a) 0 création en marche — les états
hors liste (4 paires sans état local, programmes nouveaux, états ≥8/9 non
atteints) restent on-demand/async par construction ; (b) un gain
histogramme/`p99` attribuable au seul levier (B sans sonde, §2 — au mieux
compteurs + repli log) ; (c) la couverture d'autres titres ou d'autres
formats (couleur 27 / profondeur 47 partout dans la liste) ; (d) la
stabilité sur fenêtres longues (1 session BA = 2 manches de 60 s).
Elle prouvera : passe exercée (`listed=105`), pipelines présents au
chargement (`created`≈105 quand les mots sont persistés), filet async
borné en régime (`sync`≈0, 0 `SLOWCREATE` bloquant en marche).

## 6. Garde-fous (rappel, inchangés)

- **Verrou** : `flock -n` fd 9, prise unique ; intégrité append-only vérifiée
  (snapshot taille+md5+dernière ligne avant prise, alerte si préfixe réécrit,
  miroir des 5 dernières lignes dans `console-events.log` à la libération).
  Ligne `free <date> (gta <agent> pid=<pid>)` écrite à chaque libération.
- **Restauration** : `c36ba73b…` locale **prouvée** (md5 relu en flux) après
  chaque manche + trap EXIT ; non prouvée ⇒ exit 3, **ne pas relancer**.
  La restauration est toujours la référence, quel que soit le bras A
  (`A-ARM-OVERRIDE.md`).
- **Porte d'entrée** : partage = `c36ba73b` exigée avant prise ; alternance
  GTA/LEGO (garde de tour), priorité 3 LEGO > forge > GTA.
- **Budget** : `BUDGET=480` s (≤16 min, réserve ~240 s/manche) ; nav plafonnée
  `NAV_SECONDS=120`, marche 60 s (`ly-@0.20:62`), fenêtre `t_inj+5,20→+62,20 s`.
- **Transferts** : flux seuls (`smbclient`/`curl` pipes, md5 relu en flux
  avant déploiement) ; **aucun fichier >50 Mo dans `/tmp`**, aucun
  `http.server`, aucun bundle/archive >50 Mo sur noext. La relecture de
  préparation ci-dessus a respecté la règle (pipe SMB → md5/strings en flux ;
  une copie de travail transitoire a été supprimée immédiatement).
- **Aucun run sans autorisation superviseur** : ce document est une
  préparation ; commande et dry-run prêts, console non contactée.
