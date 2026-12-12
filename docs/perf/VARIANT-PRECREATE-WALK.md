# Variante precreate-walk — liste étendue en marche + filet asynchrone

Base `76ae9448` (= `c36ba73b`, branche `perf/precreate-walk`) :
pré-chauffage au chargement de la liste **étendue** des états de pipeline
observés en marche, combiné au filet asynchrone. Un seul fichier de code :
`runtime/src/gpu/wgpu_backend.cpp` (vs base : +676 l. avec `poll_wait.h`,
aucun `lv2/`).

## Antécédent

`PIPELINE-TIMING.md` (`94ff3931`, corpus `SPIKE-MARGIN` `aaeb0550` : 9
journaux Xbox, marche `ly-→fin` 572 s) : il reste dans la fenêtre mesurée
**23 dumps de shader et 68 sauts `created` (+72 pipelines, 6–11 par
fichier)**, avec **8 hashes communs à 8/9 fichiers** → une liste statique
est possible, mais un préchauffage limité au boot ne suffit pas ; il faut
aussi le filet asynchrone. Le levier `precreate` seul (`762dea7c`) ne
couvre que les clés du plan disque déjà vues au run précédent avec
mots persistés ; le levier `asyncpipe` seul (`2c1f9777`, borné) déporte
la création hors du draw mais laisse les rafales payer le repli.

## Liste embarquée (générée, versionnée — ne pas éditer à la main)

`static const Device::PipeKey kPrecreateWalkList[]` (105 clés complètes) :

- **Paires listées (40)** : paires `(vp,fp)` vues en marche (`t ≥`
  dernière ligne `vpad file: ly-`, lignes `final bind occ`) dans ≥8/9
  fichiers (33 paires), union paires `SLOWCREATE pipeline` vues dans
  ≥8/9 fichiers (14 paires, log plafonné 16/fichier au boot) → 40 paires.
- **États complets (105 clés / 36 paires)** : pour chaque paire listée,
  toutes les `PipeKey` distinctes (champ à champ) du plan local
  `perf-units-mirror2/shader_cache/wgpu-pipeplan.bin`
  (md5 `7efa4e22eeb3bfd642b0de6849a26bc2`, 156 enregistrements de 96 o).
  4 paires en marche sans état local (`1123da4b/f2884791`,
  `9063f7fe/c95ffdfa`, `97b8c6b8/88f36af8`, `9e362530/c95ffdfa`) restent
  on-demand/async : un état inventé changerait le rendu.
- Les hashes `shader dumped` en marche (6 en 9/9 fichiers, 1 en 7/9)
  sont des FNV-1a des **mots** SPIR-V (`module_from_spirv`), pas des
  hashes programme : ils ne peuvent pas indexer une `PipeKey`. La liste
  est donc construite sur `(vp,fp)`, pas sur ces hashes.
- Couverture réelle : GTA BLES02219, états déjà persistés localement,
  rejouables depuis les mots SPIR-V persistés (`wgpu-words.bin`).
  Ne couvre pas : états jamais persistés, nouveaux programmes/mots,
  premier lancement sans fichier de mots (toutes les clés comptent
  « missed » et partent au filet), autres titres, variantes de format
  au-delà du passage enregistré (couleur 27 / profondeur 47 partout).

Régénération : ré-exécuter l'extraction ci-dessus (9 journaux +
`wgpu-pipeplan.bin`), ré-émettre le tableau dans le même ordre de
champs que `Device::PipeKey`, vérifier 105 lignes et le diff des paires.

## Changement

- `precreate_walk_at_load()` en fin de `init()` (device + `pipe_layout`
  présents, aucun draw en vol) : rejoue `pipeline_for` pour chaque clé
  listée dont les deux programmes ont leurs mots persistés, bornée par
  `PS3BASE_PRECREATE_WALK_BUDGET_MS` (déf. 20 000 ms ; le reste est
  « missed », créé au filet). Les deux passes tournent en synchrone
  forcé (`g_precreate_load_sync`) : le filet async ne sert que les draws
  à la demande et les créations de chargement ne gonflent ni `async` ni
  `sync`. Désactivée si `PS3BASE_PRECREATE=0` ou si
  les sondes `TRIVIAL_FS`/`WGSL_VS` remplacent un module.
- `precreate_at_load()` (plan disque, `PS3BASE_PRECREATE_BUDGET_MS`
  déf. 2 000 ms) rejouée ensuite dans le même `init()` : couvre les
  clés du plan non listées.
- Filet asynchrone inchangé (`PS3BASE_ASYNC_PIPE`, file bornée 16,
  pointeurs stables, repli synchrone : cf. `VARIANT-ASYNCPIPE-POSIX.md`)
  pour tout état non listé, sans mots, ou au-delà du budget.
- Compteurs, une ligne :
  `precreate-walk: listed=N created=N missed=N async=N sync=N`
  (émise à la fin de la passe de chargement, puis toutes les 900
  frontières de trame via `pipeplan_tick`). `listed` = clés embarquées
  examinées (105) ; `created` = clés listées présentes après la passe ;
  `missed` = listées laissées on-demand (sans mots / budget) ;
  `listed = created + missed` en fin de passe ; `async`/`sync` =
  créations hors passe (récoltées async / replis synchrones, file pleine
  ou `PS3BASE_ASYNC_PIPE=0`).

## Critère de session (aucun run ici)

- Images ≥50 ms par minute en baisse et p99 en baisse vs référence
  (`76ae9448` / witness-1950, même séquence).
- **0 `SLOWCREATE` bloquant en marche** : les créations restantes passent
  par `ASYNCPIPE launched`/`done` (off RSX) ; un `SLOWCREATE pipeline`
  en régime stable signale un repli sync (`sync` croissant en parallèle).
- Compteurs : `listed=105`, `created` proche de 105 au 2e lancement
  (mots persistés), `missed` ≈ 0, `async` croissant sur les états non
  listés, `sync` ≈ 0 en régime stable.
- Rendu : aucun changement attendu (mêmes pipelines, créés plus tôt) ;
  contrôle A/B `PS3BASE_PRECREATE=0` + `PS3BASE_ASYNC_PIPE=0` =
  synchrone historique.

## Risques

- Premier lancement sans mots persistés : la liste ne sert à rien
  (`missed=105`), le filet async/sync absorbe — mesuré au run suivant.
- Budget de chargement (20 s déf.) trop court pour 105 créations lentes
  (~139 ms méd. ⇒ ~15 s) : les clés au-delà sont comptées « missed »,
  jamais perdues.
- `wgpuDeviceCreateRenderPipelineAsync` peut s'exécuter sur le thread
  appelant (cf. `VARIANT-ASYNCPIPE-POSIX.md`) : si `async` croît mais
  p99 inchangé, le filet ne déporte rien et il faudra un worker maison.

## Paquet (NAS)

Bac neuf Harbor `gta-precreate-walk-0023` (`sbx_aacgjcp6nu`, xlarge,
192.168.101.18), dossier `build-fresh` neuf, toolchain posix explicite
(`cmake/toolchain-posix.cmake` build-local : `x86_64-w64-mingw32-gcc-posix`
/ `g++-posix`, GCC 14-posix, « Thread model: posix »), `RelWithDebInfo`,
`PS3BASE_BUILD_ID=precreate-walk-0030`, `PS3BASE_EXPORT_GATE=OFF`,
`ninja -j8 ps3base_uwp`, `x86_64-w64-mingw32-strip --strip-all`. Le bac
neuf n'avait ni mingw ni cmake : installés par `apt-get` (Debian 13,
`g++-mingw-w64-x86-64-posix 14.2.0-19+27+b1`, ninja 1.12.1, cmake
3.31.6). Code poussé sur GitHub (`f7dd97e4` sur `perf/precreate-walk`)
puis cloné par `git clone` dans le bac ; `out-gta/` et `wgpu-native/`
transférés bac→bac par lien signé (`sandbox_repo_serve`, md5 relus :
toolchain `8374f61c…`, preflight `e9bdaaf1…` initial puis version
corrigée `569792f3` md5 `feec3a5c…` récupérée par `git fetch`). Aucun
run, aucune console.

`_candidates/gta/precreate-walk-0030.dll` + `.json`, md5
`b571bc273bf19d933bf2c3afc8bc0619`, taille 63 608 832 o, `.text` brute
`0x39e30c0` (objdump) / `0x39e3200` (preflight, arrondi section) ;
witness-1950 : 63 578 112 o, `.text 0x39dedc0` ; **+30 720 o** de
taille, `.text` +0x4440 (`0x39e3200 − 0x39dedc0`) — la liste (105 clés)
et la passe, patch seul. Préflight `dll-preflight.py --profile gta`
**OK** dans le bac (version corrigée `569792f3`) : 12 DLL dont
KERNEL32=77, `libwinpthread-1.dll` présente, `wgpu_native` 52,
6 exports dont `ps3base_uwp_main`, build-id `precreate-walk-0030`
(19 car.) lu à l'ancre exacte (chaîne adjacente à 'unversioned'/'id %s'),
delta PE 0, GCC 14-posix présent, étiquette win32 résiduelle tolérée (artefact). Dépôt NAS par
`smbclient` **depuis le bac**
(`_candidates/gta/precreate-walk-0030.dll/.json`), relecture en flux :
md5 identiques (`b571bc27…` dll, `e8a46197…` json), re-préflight OK
sur le fichier relu.
