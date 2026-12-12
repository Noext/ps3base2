# Variante asyncpipe posix bornée — création de pipelines sans bloquer le thread de rendu

Base `76ae9448` (= `c36ba73b`, branche `perf/asyncpipe`) + `698af0d8`
(création async d'origine) + `bae6f1f5` (correctif borné). Un seul
fichier de code touché : `runtime/src/gpu/wgpu_backend.cpp` (+161 l.
cumulées vs base, aucun `lv2/`). `poll_wait.h` requis par la base,
présent en build-local seulement (md5 `b729a3bf…`), hors commit.

## Antécédent

La candidate NAS `async-20261212.dll` (md5 `b188c1f6a836ceb6b7c13c938d4dc652`,
63 584 768 o, `.text` brute `0x39e0400`, code `698af0d8`) a été
contrôlée en flux NAS : posix confirmé (300× `GCC: (GNU) 14-posix`,
0× `14-win32`, `libwinpthread-1.dll` présente, `PS3BASE_ASYNC_PIPE` et
`ASYNCPIPE launched/done` présents). Mais le code `698af0d8` ne
satisfaisait pas les critères demandés :

- aucun compteur `created_async`/`created_sync`/`queue` (0 occurrence
  dans le binaire) ;
- file `std::deque<AsyncPipe>` non bornée, `erase()` déplaçant les
  objets : les pointeurs `userdata` passés à
  `wgpuDeviceCreateRenderPipelineAsync` pouvaient être invalidés avant
  le callback des créations encore en attente (rafale). Fragile.
- aucun repli synchrone « file pleine » : en attente, le draw courant
  retombait sur le dernier pipeline compatible ou était sauté.

Verdict : **rebuild posix** en bac neuf plutôt que documentation de
l'ancienne candidate. L'API `wgpuDeviceCreateRenderPipelineAsync`
v29 (`webgpu.h:6313`) reste au mieux « callback immédiat ou au
prochain `ProcessEvents`, sur le thread appelant » : aucun thread
worker dédié n'est prouvé dans wgpu-native ; le gain mesuré sera
« 139 ms de création payées hors du draw qui la déclenche », pas une
preuve de compilation hors thread.

## Paquet (NAS)

Bac neuf Harbor `asyncpipe-posix-2352` (`sbx_oivjfvfbnc`, xlarge),
dossier `build-fresh` neuf, toolchain posix explicite
(`cmake/toolchain-posix.cmake` build-local : `x86_64-w64-mingw32-gcc-posix`
/ `g++-posix`, GCC 14-posix), `RelWithDebInfo`,
`PS3BASE_BUILD_ID=asyncpipe-posix-2357`, `PS3BASE_EXPORT_GATE=OFF`,
`ninja -j8 ps3base_uwp`, `x86_64-w64-mingw32-strip --strip-all`.
Code poussé sur GitHub (`bae6f1f5` sur `perf/asyncpipe`) puis cloné
par `git fetch` dans le bac ; `out-gta/` et `wgpu-native/` transférés
bac→bac par lien signé (`md5` relus). Aucun run, aucune console.

`_candidates/gta/asyncpipe-posix-2357.dll` + `.json`, md5
`180e67621555b4d699a8c5536ad01aa7`, taille 63 585 280 o, `.text`
brute `0x39e0600` (witness-1950 : 63 578 112 o, `.text 0x39dedc0` ;
+6 168 o de taille, `.text` +2 816 o — patch seul). Préflight
`dll-preflight.py --profile gta` **OK** dans le bac : 12 DLL dont
KERNEL32=77, `libwinpthread-1.dll` présente, `wgpu_native` 52,
6 exports dont `ps3base_uwp_main`, build-id `asyncpipe-posix-2357`
(20 car.) lu à l'ancre exacte `id %s`/`unversioned`
(`extract_build_id()` corrigé), delta PE 0/COFF seule, GCC 14-posix
(300), 0× `14-win32` hors artefacts anciens (13-win32 ×67, tolérés).
Chaînes attendues : `asyncpipe: created_async` (1), `created_sync`
(1), `PS3BASE_ASYNC_PIPE` (1), `ASYNCPIPE launched`/`done` (1/1).
Dépôt NAS par `smbclient` depuis le bac, `ls` conforme
(63 585 280 o), md5 NAS relu en flux = md5 bac.

## Changement (`bae6f1f5`, +68/−20 sur `698af0d8`)

- Entrées de file allouées une fois (`std::unique_ptr<AsyncPipe>`) :
  le pointeur `userdata` passé au callback reste stable jusqu'à la
  récolte, même après `erase()` des autres entrées.
- File bornée à `kAsyncPipeMax = 16` créations en attente. File
  pleine → **repli synchrone immédiat** sur le draw courant (la
  création se paie là, jamais de draw force à sauter alors qu'une
  création sync le servirait), compté dans `created_sync`.
- Compteurs publiés par la ligne périodique
  `asyncpipe: created_async=N created_sync=N queue=N` (à la récolte
  et au lancement, plafonnée) : `created_async` = créations async
  récoltées avec succès, `created_sync` = replis synchrones
  (file pleine ou kill-switch), `queue` = créations async en attente
  à l'instant du log.
- `async_pipes_drain_at_shutdown()` : les créations encore en attente
  sont récoltées/`Release` avant le clear du cache dans `shutdown()`
  — aucun callback n'écrit dans une entrée libérée après l'arrêt.
- Kill-switch inchangé : `PS3BASE_ASYNC_PIPE=0` restaure la création
  synchrone historique.

## Critère de session (à observer en session console, aucun run ici)

- Images ≥50 ms par minute en baisse et p99 en baisse vs référence
  (`76ae9448` / witness-1950, même session, même séquence).
- **0 ligne `SLOWCREATE` bloquante en marche** : les créations de
  pipelines passent par `ASYNCPIPE launched` puis `ASYNCPIPE done`
  (off RSX) ; un `SLOWCREATE pipeline` en régime stable signale un
  repli sync (`created_sync` croissant en parallèle).
- Compteurs : `created_async` croissant, `created_sync` ≈ 0 en régime
  stable, `queue` retombe à 0 entre les rafales.
- Rendu : aucun draw sauté supplémentaire vs référence (le repli
  compatible existant ne change pas) ; contrôle A/B
  `PS3BASE_ASYNC_PIPE=0` = synchrone historique octet pour octet.

## Risques

- Repli visuellement faux tant que le pipeline n'est pas prêt (dernier
  pipeline compatible) — inchangé vs `698af0d8`.
- Callback jamais reçu = pipeline jamais caché (borné par la file :
  au plus 16 clés en attente, puis sync).
- wgpu-native exécute peut-être la création dans l'appel même ou au
  prochain `ProcessEvents` sur le thread appelant : si la session
  montre `created_async` croissant mais p99 inchangé, l'async wgpu ne
  déporte rien ici et il faudra un worker thread maison (hors scope).
