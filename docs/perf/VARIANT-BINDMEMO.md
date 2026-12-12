# bindmemo — mémo du dernier SetBindGroup par passe (`bindmemo-2142`)

DLL : `//192.168.100.100/xbox-dev/_candidates/gta/bindmemo-2142.dll`
(+ `.json`), md5 `faf1af27c9c99da6b0a2019917a33d2e`, 63 580 160 o,
`.text 0x39df400`.
Branche `perf/bindmemo`, commit `cba98c07` sur `76ae9448` (= `c36ba73b`).

**Ce qui change** (un seul changement vs `c36ba73b`) :
chaque draw refait `bind_for` (lookup texture/sampler puis
`wgpuRenderPassEncoderSetBindGroup`) même quand le même bind group est
déjà lié dans la passe courante. Ce patch garde, par index de bind
group (seul l'index 0 est émis par `bind_for` — les slots 1..3 sont
réservés, jamais écrits), le dernier `(groupe, offsets dyn[4])` posé
dans la passe, et saute uniquement le `SetBindGroup` redondant : même
groupe, même index, même passe, même génération de cache, mêmes
offsets dynamiques `dyn[4]`. Les `dyn` font partie de la clé : en
cache BG actif le ring uniforme avance à chaque draw, donc les offsets
changent d'un draw à l'autre et le saut ne s'applique que si les quatre
offsets sont ceux déjà liés — sinon on réémet, exactement comme en
base. Génération globale invalidee par `clear_bind_cache`,
`bind_cache_evict`, `drop_views_of` (éviction de texture),
`make_targets` (changement de surface) et `shutdown` (via
`clear_bind_cache`) ; compteur de passe incrémenté à chaque
`begin_pass` réel (une passe neuve n'a rien de lié, comme
`g_cur_pipeline`). Seul fichier touché :
`runtime/src/gpu/wgpu_backend.cpp` (+73/−5, aucun `lv2/`, aucun
texmemo2). Kill-switch : `PS3BASE_BIND_MEMO=0` = comportement
historique exact, sans rebuild.

**Ce qu'on doit voir sur Xbox** : `before`/bind ↓, `record` ↓, rendu
identique à `c36ba73b` ; compteurs `bindmemo: skipped … emitted …`
(cumul) dans le bloc périodique de `bind_for`, `skipped` croissant en
scène si des draws consécutifs partagent groupe + dyn. Risque clé :
groupe périmé après clear/éviction si une invalidation manquait =
mauvais bind group lié silencieusement — contrôle
`PS3BASE_BIND_MEMO=0` sans rebuild, rendu identique à `c36ba73b`.

Préflight : VERDICT OK (profil gta, delta PE 0, KERNEL32=77,
12 DLL identiques à `witness-1950` fonction par fonction, 6 exports,
build-id `bindmemo-2142` lu dans la DLL ; taille 63 580 160 o vs
witness 63 578 112 o, `.text 0x39df400` vs `0x39dedc0`).
Build bac neuf `bindmemo-build` (Debian 13, GCC 14-posix explicite,
`Thread model: posix` vérifié, alternatives mingw basculées sur
`-posix` — le défaut du bac neuf était win32), dossier
`bindmemo-build-fresh` neuf, `RelWithDebInfo`, `EXPORT_GATE=OFF`,
strip `--strip-all`. Code amené dans le bac par flux bac→bac
(bundle de base + patch, jamais de bundle/DLL sur noext) ; dépôt NAS
`_candidates/gta/bindmemo-2142.dll(.json)` par `smbclient` lancé dans
le bac (identifiant RW récupéré bac→bac, jamais affiché ni lu sur
noext) ; md5 relu en flux sur le NAS identique
(`faf1af27…` / `fba82d36…`). Aucun run.
