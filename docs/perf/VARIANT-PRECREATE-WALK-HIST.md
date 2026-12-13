# Variante precreate-walk-hist — pré-création étendue + sonde histogramme portable

Base `f7dd97e4` (`perf/precreate-walk`, sur `76ae9448` = `c36ba73b`) :
le levier `precreate-walk` (`VARIANT-PRECREATE-WALK.md`) **inchangé**,
plus le patch histogramme portable (`HIST-PORTABLE.md`, `hist-portable.patch`,
sentinelle `sessionframes` seule) appliqué tel quel — mesure seule,
levier inchangé. Un seul commit : `86ce8c90` (branche
`perf/precreate-walk-hist`, 8 fichiers, +538/-1 ; `wgpu_backend.cpp` :
3 hunks — `#include "runtime/frametimeline.h"`, `StageuTimer` dans
`stageu_flush()`, `submit_begin()`/`submit_end(...)` autour du
`wgpuQueueSubmit` final en gardant `ring_note_submit()` ; résolution
identique à `46dd3131`/`dc857a18`).

## Antécédent

- `PRECREATE-WALK-SESSION.md` (`7f7f1cb3`) : paquet B `precreate-walk-0030`
  relu en flux sur le NAS — **aucune** chaîne `sessionframes` /
  `GOWA_FRAMES_HIST` / `frametimeline` / `frames.bin` dans la DLL scellée
  `f7dd97e4` : B ne portait pas la sonde. Conséquence : `--probe frames-hist`
  y est injugeable (`sessionframes armed` absent ⇒ manche refusée, exit 4) ;
  l'histogramme log-averaged y est interdit comme preuve. Cette variante
  règle ce premier bloqueur : la sonde est portée par B, vérifiée en flux
  (§ Paquet déposé) — **et armée par les scripts** (voir § Session).
- Sémantique compteurs conservée (`f7dd97e4`, `wgpu_backend.cpp:1720`) :
  `precreate-walk: listed=N created=N missed=N async=N sync=N` —
  `listed=105` (clés embarquées examinées), `created` = listées présentes
  après la passe de chargement, `missed` = listées laissées on-demand
  (sans mots / budget), `listed = created + missed` en fin de passe ;
  les deux passes tournent en synchrone forcé (`g_precreate_load_sync`) :
  elles ne gonflent ni `async` ni `sync` (créations hors passe seulement).
  Budget passe walk `PS3BASE_PRECREATE_WALK_BUDGET_MS` (défaut 20 000 ms) ;
  kill-switches `PS3BASE_PRECREATE=0`, `PS3BASE_ASYNC_PIPE=0`.
- Sonde (`HIST-PORTABLE.md`) : désarmée = 1 branche/hook, 0 `now_ns()`,
  0 allocation, 0 `env.txt` lu en 1er ; armée = `steady_clock` + `fprintf`/
  `fflush` par image, tri `/600`. Sorties `frames.bin` (GFRM1),
  `frametimeline.csv`, résumé. Preuve d'armement exigée :
  `sessionframes armed` dans `LocalState\session\ps3base.log`.

## Changement (vs `f7dd97e4`)

Patch `hist-portable.patch` appliqué en excluant `wgpu_backend.cpp`
(conflit connu, `HIST-PORTABLE.md`), puis les 3 hunks `wgpu_backend.cpp`
à la main (même résolution que `46dd3131`/`dc857a18`) :

- `#include "runtime/frametimeline.h"` ;
- `StageuTimer` dans `stageu_flush()` ;
- `submit_begin()`/`submit_end(...)` autour du `wgpuQueueSubmit` final,
  en gardant `ring_note_submit()`.

`rsx_renderer.cpp`, `lv2/rsx.cpp`, `uwp_entry.cpp`, `session.cpp`,
`frametimeline.{h,cpp}` : inchangés vs `dc857a18`. Le levier
(`kPrecreateWalkList`, passe de chargement, filet async) n'est pas touché :
le diff `f7dd97e4..86ce8c90` ne contient que la sonde (+ doc
`XBOX-FRAMES-PROBE.md`, 40 l.).

## Paquet déposé (vérifié, aucun run)

| Élément | Valeur |
|---|---|
| `_candidates/gta/precreate-walk-hist-0126.dll` | 63 621 632 o, md5 `e67149844d1bb2d3d8a0410c0412d1ea` (relu en flux NAS = bac = JSON) |
| `.text` | `0x39e59c0` (objdump) ; `precreate-walk-0030` : +12 800 o taille, +0x2900 `.text` (sonde seule) |
| JSON | `build_id=precreate-walk-hist-0126`, commit `86ce8c90`, branche `perf/precreate-walk-hist`, base `f7dd97e4` sur `76ae9448` (`c36ba73b`) |
| Préflight | OK (`dll-preflight.py --profile gta`, outil `569792f3` via `git show`, pas dans `f7dd97e4`) : 12 DLL, `KERNEL32=77`, `libwinpthread-1.dll`, 6 exports dont `ps3base_uwp_main`, delta PE 0, GCC 14-posix |
| Chaînes (ASCII + UTF-16LE, flux) | `precreate-walk:` ×3 ; `sessionframes` ×3 + UTF16LE ×1 ; `GOWA_FRAMES_HIST` ×3 + UTF16LE ×1 ; `sessionframes armed` ×2 ; `precreate-walk-hist-0126` ×1 |
| Build | bac neuf `gta-precreate-walk-hist-0125` (`sbx_gmaqhifsrv`), `build-fresh` neuf, toolchain posix explicite (`x86_64-w64-mingw32-*-posix`, GCC 14-posix), `RelWithDebInfo`, `PS3BASE_BUILD_ID=precreate-walk-hist-0126`, `PS3BASE_EXPORT_GATE=OFF`, `PS3BASE_BUILD_UWP_DLL=ON`, `ninja -j8 ps3base_uwp`, `strip --strip-all` |
| Dépendances bac | code par `git clone` GitHub (`86ce8c90`) ; `out-gta/` (tgz md5 flux `9de3229f`) et `wgpu-native/` (tar md5 `e62727f0`, bac `unif-uwp-xl`) par lien signé. Dépôt NAS par `smbclient` authentifié depuis l'hôte (auth absente du bac neuf ⇒ flux bac→hôte par lien signé upload, `put /dev/stdin` ; md5 relu en flux NAS = `e67149…` = bac = JSON) |

## ⚠ Deuxième bloqueur : la purge par manche annule le levier

La purge (`xbox-fair-ab-session.sh:1283`, `purge_cache` l.930-953 :
`wgpu-pipeplan.bin`/`.tmp` + `wgpu-words.bin` supprimés et prouvés vides
**avant chaque manche**) supprime les mots persistés dont la passe a
besoin. Conséquence directe (`PRECREATE-WALK-SESSION.md` §3,
`NO-PURGE-MODE.md`) : la manche démarre sans mots ⇒ les 105 clés partent
en `missed≈105`, `created≈0` au chargement, filet async/sync — le
compteur lu ne prouve pas le levier. `created≈105` suppose des mots
persistés : **2e lancement sans purge** (amorce→mesure, modèle
warmcache l1→l2), ou `--no-purge` (cache conservé). Le verdict d'une
session purgée est donc invalide pour ce levier, même avec la sonde.

## Session prescrite (sans purge entre amorce et mesure)

Aucun run ici. Deux voies honnêtes, selon la preuve cherchée — **ne pas
inventer de flag** :

### Voie 1 (recommandée) — warmcache amorce→mesure, compteur mécanisme

`xbox-warmcache-ab-session.sh` (xbox-proof) : par bloc, purge prouvée
**avant l1 seul**, déploiement unique md5 en flux, l1 amorce (non mesurée,
écrit plan/mots), l2 chaud **sans purge ni redéploiement** (seul mesuré),
restauration `c36ba73b` prouvée. Verdict sur l2 primaires (A2 vs B2,
ordre ABBA) : `precreate: N pipelines created at load` N≥1 (ici lu comme
`precreate_at_load_n` ; la ligne walk complète `precreate-walk: listed=…`
reste dans `precreate_at_load` lue par `extract_warm`), 0 `SLOWCREATE`/
`shader dumped` en marche, `pipelines (created)` plat en marche, fps
apparié `--match-draws`, histogramme sonde si `frames.bin` présent des
deux côtés sinon repli log.

```sh
# Pré-contrôle seul (aucun contact console/SMB) — d'abord :
/root/Dev/ps3/xbox-proof/scripts/xbox-warmcache-ab-session.sh --dry-run \
  smb:_candidates/gta/precreate-walk-hist-0126.dll walkhist-0126

# Session réelle (ABBA : A1 B1 B2 A2, verdict sur A2-l2 vs B2-l2) :
B_MD5=e67149844d1bb2d3d8a0410c0412d1ea B_SIZE=63621632 \
EXPECT_B_ID=precreate-walk-hist-0126 \
WALK_SCHED='ly-@0.20:62' \
  /root/Dev/ps3/xbox-proof/scripts/xbox-warmcache-ab-session.sh \
  --order ABBA smb:_candidates/gta/precreate-walk-hist-0126.dll walkhist-0126
```

Constantes : A=`c36ba73b` fixe ; `vpad` figé identique partout
(`WALK_SCHED='ly-@0.20:62'`, fenêtre `ly-`+5,20→+62,20 s) ; budget
`ARM_BUDGET` ≤600 s/bloc. Codes : 2=pré-contrôle, 3=restauration KO,
4=verdict invalide.

**Limite honnête de cette voie** : le script warmcache ne pose **pas** la
sentinelle `sessionframes` (aucune occurrence `sessionframes` dans le
script ; il retire `frames.bin`/`frametimeline.csv` avant chaque
lancement et ne les arme pas) et A=`c36ba73b` n'a pas la sonde. La
sentinelle doit donc être déposée à la main avant l1 **et** l2 (sinon
l'histogramme retombe sur les intervalles flip du log — acceptable,
moins fin, cf. `XBOX-PRECREATE-PROTOCOL.md` §5), et la preuve
`sessionframes armed` n'est pas exigée par le script : à contrôler dans
`ps3base.log` de l2.

### Voie 2 — two-boot `--no-purge --probe`, compteur pipecache (bloquée)

`xbox-two-boot-session.sh --no-purge --probe frames-hist` pose la
sentinelle + `env.txt` avant chaque boot et exige `sessionframes armed`
par boot (sinon invalide, exit 4) — mais son verdict exige
`pipecache: loaded=N` N>0 au boot2 (l.1043-1072), compteur lu dans le log
du **pipecache disque**, absent de ce build (aucune chaîne
`pipecache: loaded=` dans le code de `f7dd97e4`/`86ce8c90`, vérifié par
grep source). En l'état, boot2 serait déclaré invalide (`INVALIDE`,
exit 4) quelle que soit la survie du cache. La voie 2 exige donc d'abord
une retouche du script (preuve `precreate-walk: created` au lieu de
`pipecache: loaded`) — hors périmètre de ce paquet. De même, la session
fair `--probe` purge avant chaque manche : `missed≈105` garanti, levier
non prouvé (§ Deuxième bloqueur).

## Ce que chaque manche prouve

- **Purge (avant l1, prouvée vide)** : départ froid reproductible — plan,
  `.tmp` et mots absents, relu vide dans `purge.log`. Sans elle, l1
  hérite d'un cache étranger et l'amorce n'a aucun sens.
- **l1 amorce (non mesurée)** : nav + marche 60 s avec la DLL B déployée —
  écrit `wgpu-words.bin` (mots SPIR-V) et le plan ; à ce stade
  `missed≈105` est attendu (aucun mot au départ). Preuve : fichiers
  présents après l1, compteur walk loggé, aucun `DEVICE LOST`.
- **l2 chaud (seule mesurée, sans purge ni redéploiement)** :
  - `listed=105` : la passe a examiné les 105 clés embarquées ;
  - `created≈105` **au chargement** (fin d'`init()`, avant le premier
    draw de marche) : les pipelines existent avant d'être demandés —
    d'où `pipelines (created)` plat dès le menu ;
  - `missed≈0`, `sync≈0` en régime stable (fenêtre marche
    `ly-`+5,20→+62,20 s) : les créations restantes partent au filet
    async borné (16), pas en bloquant le draw ;
  - **0 `SLOWCREATE` bloquant en marche** (shader et pipeline) et
    0 `shader dumped` en marche : aucune compilation payée sur le
    chemin de frame ;
  - **histogramme par image en baisse vs A** (≥50 ms et `max`/`p99.9`
    en baisse) si la sentinelle est posée et les deux côtés armés —
    verdict `MECHANISM-PROTOCOL` §2 (mécanisme d'abord, `max`/`p99.9`
    toujours, `spikes/min` secondaire, fps jamais juge).
- **Invalide si** : `created≈0`/`missed=105` en l2 (mots non persistés —
  purge entre l1/l2 ou amorce insuffisante) ; `sync`↑ en régime stable
  (le filet ne sert pas) ; `sessionframes armed` absent alors que la
  sonde était exigée ; build-id A = B ; `DEVICE LOST`/crash ;
  restauration `c36ba73b` non prouvée (exit 3, ne pas relancer).

## Ce qui n'est pas prouvé

(a) 0 création en marche — les états hors liste (4 paires sans état
local, programmes nouveaux, états <8/9 journaux) restent on-demand/async
par construction (`PRECREATE-WALK-SESSION.md` §5) ; (b) un gain
histogramme/`p99` attribuable au seul levier si l'histogramme retombe sur
le log (voie 1 sans sentinelle déposée à la main) ; (c) la couverture
d'autres titres ou d'autres formats (couleur 27 / profondeur 47 partout
dans la liste) ; (d) la stabilité sur fenêtres longues (1 session ABBA =
l2 de 60 s par bras). Le run prouvera : passe exercée (`listed=105`),
pipelines présents au chargement (`created≈105` quand les mots sont
persistés), filet async borné en régime (`sync≈0`, 0 `SLOWCREATE`
bloquant en marche), et — sentinelle posée — histogramme par image armé
des deux côtés.

## Garde-fous (rappel, inchangés)

- Aucun run sans autorisation superviseur ; console non contactée ici.
- Verrou `flock -n` fd 9, prise unique ; restauration `c36ba73b` prouvée
  (md5 relu en flux) après chaque bloc/manche + trap EXIT ; non prouvée
  ⇒ exit 3, ne pas relancer.
- Transferts en flux seuls (`smbclient`/`curl` pipes, md5 relu en flux
  avant déploiement) ; aucun fichier >50 Mo dans `/tmp`, aucun
  `http.server`, aucun bundle/archive >50 Mo sur noext. La relecture de
  préparation ci-dessus a respecté la règle (pipe SMB → md5/chaînes en
  flux ; copie de travail transitoire supprimée immédiatement).
- Kill-switches de contrôle A/B : `PS3BASE_PRECREATE=0` +
  `PS3BASE_ASYNC_PIPE=0` = synchrone historique.
