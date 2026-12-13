# Variante stack-pdb — pipecache-disk + mirror-lite + drawbatch-fix

Base `76ae9448` (= `c36ba73b`). Branche `perf/stack-pdb`, tête
`81a4ae71` (+ cette fiche). Build id `stack-pdb-0721`, DLL candidate
`_candidates/gta/stack-pdb-0721.dll`, md5
`76d20386d79659fe6357faaf2c68c666`, 63 650 304 o, sha256
`dac9c7948219ddc24e52bad10529ea8f53f75154a3ebb7a14739925d4529d5a7`.
Aucun run dans cette livraison.

> **Avertissement préalable.** `drawbatch-fix` seul (candidate md5
> `03e08663f5c976d2e0c74945a66a234a`) doit être validé sans crash
> **avant** de conclure sur cette pile : si le crash vient du
> drawbatch, cette pile crashera aussi. `drawbatch-0329` est interdit
> (crash prouvé, causes et fix dans `VARIANT-DRAWBATCH-FIX.md`).

## Pile (5 commits sur 76ae9448)

| Commit | Contenu |
|---|---|
| `e9afdc50` | pipecache-disk (`13279135`, patch-id identique au `feda5adc` de spikestack3) |
| `bbf41bc9` | mirror-lite + hist portable (code `bdc566d7` sous le docs `9221d290`) |
| `284544bd` | drawbatch base (`90f06687` de `perf/drawbatch`) + capture BGKEY-hit |
| `a92f5ee7` | drawbatch-fix (`289b95ab`) : attr-slot, garde d'émission, caps cumulatifs, barrières |
| `54b2a024` | drawbatch-fix (`327189e6`) : déclaration du flush avant `clear_bind_cache` |
| `81a4ae71` | ligne `stackpdb:` de pile |

Non pris : le greffon stageu-lite `fa23c7b5` de spikestack3 (le
`_STAGEU` de mirror-lite est déjà ce mécanisme) et toute la machinerie
`stack3:`/sul de spikestack3. L'histogramme portable n'a demandé aucun
cherry-pick supplémentaire : les blobs
frametimeline/session/uwp_entry/rsx sont identiques entre
`perf/drawbatch` et `perf/mirror-lite-hist`.

Résolutions de fusion notables (`wgpu_backend.cpp`) :

- `stageu_flush` conserve les deux voies mirror-lite
  (`g_undef_window_bytes` + tampon manuel `mbuf/msize`, écriture double
  voie) **et** le crochet drawbatch (flush de la batch avant le flush
  du ring, garde `g_db_flush_active`).
- Capture drawbatch aux **trois** sites `SetBindGroup` de `bind_for`
  (miss BGKEY, hit BGKEY, non-caché) ; le hit BGKEY manquait dans le
  drawbatch d'origine.
- `dyn_ptr` (= `dynarr` si `_BE`, sinon `dyn.data()`) utilisé au site
  de création mirror-lite.
- `clear_bind_cache` flush la batch avant **les deux** branches de
  cache.

## Risque n°1 — batching vs écritures `_STAGEU` / ordre du ring

Audit de code (pas de run) :

- À l'intake, chaque draw éligible fait copier ses octets
  vertex/index et un `ring_upload` par segment ; les offsets de repli
  sont conservés dans `DbSeg.vb/voff/ib_rec/ioff_rec`.
- L'émission coalescée re-téléverse le vertex+index concaténés via
  `db_ring_upload` → `ring_upload` (donc `_STAGEU`) et ne réutilise le
  bind group du premier segment que si tous les segments partagent le
  même `bg`+`dyn` et des blocs uniformes de taille et contenu
  identiques. Chaque draw fusionné garde donc ses propres
  buffers/offsets ; l'ordre d'émission reste l'ordre d'intake.
- `stageu_flush` émet la batch en attente avant de vider le ring ;
  `g_db_emit_active` interdit la réentrance ; barrières de flush aux
  points de changement d'état (`clear_bind_cache`, `end_pass`,
  `make_targets`, `shutdown`, `present_frame`, `read_frame`,
  `stageu_flush`).

Reste le risque résiduel habituel du batching (draw manquant ou ordre
changé) : il se juge au pixel, jamais au seul compteur.

## Kill-switches (défaut ON pour les trois)

| Env | Effet à 0 |
|---|---|
| `PS3BASE_PIPE_CACHE_DISK=0` | pas de cache disque (`pipecache=0`, aucune ligne `pipecache:`) |
| `PS3BASE_MIRROR_LITE=0` | chemin `_STAGEU` historique (`mirror=0`) |
| `PS3BASE_DRAW_BATCH=0` | intake drawbatch coupé, chemin historique exact (`drawbatch=0`) |

Attention : le nom réel du troisième est `PS3BASE_DRAW_BATCH`
(avec underscore), pas `PS3BASE_DRAWBATCH`.

## Critères de session (test séparé, aucun run ici)

Lecture dans `ps3base.log` :

- `stackpdb: pipecache=.. mirror=.. drawbatch=.. loaded=.. created=.. missed=.. hits=.. merged=.. emitted=.. refused=.. saved_calls=.. state=.. size=.. other=..`
  toutes les 900 frontières (`pipeplan_tick`) ; facteurs relus à la
  publication.
- **`merged > 0` exigé** : sinon le batching n'a jamais été exercé et
  le verdict est nul.
- **`DEVICE_LOST = 0`** sur toute la session.
- **Δ draw ms** négatif vs base `76ae9448`, et séparable par levier via
  les trois kill-switches.
- **Pixel identique obligatoire** : captures même seed/trajet
  t0/t30/t60 par bras, puis `xbox-capture-diff.py --check`. Un draw
  manquant ou un ordre changé = rejet, même si le delta est vert.

## Build / dépôt (reproductible)

Bac neuf POSIX `gta-stack-pdb-0720` (xlarge) :
`apt install g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix
binutils-mingw-w64-x86-64 cmake ninja-build smbclient git curl` ;
`out-gta` + wgpu repris du bac témoin `gta-stageu-lite-0615` par liens
signés `sandbox_repo_serve`/`sandbox_fetch` en flux (`.tgz`
10 346 433 / 4 859 201 o, md5 `e040e649`/`37a34661` identiques
source=destination ; `table.cpp` `c185a25d…`, wgpu_native `f4c6a94c…`,
libwgpu `a456e069…` vérifiés) ; code par `git push` direct
(`perf/stack-pdb` @`81a4ae71` sur dev+origin) puis clone HTTPS direct
dans le bac (aucun bundle/archive >50 Mo sur noext, aucun serveur HTTP
local) ; `cmake/toolchain-posix.cmake` build-local md5 `8374f61c…` ;
cibles explicites `PS3BASE_GENERATED_DIR=out-gta/ppu`,
`GOWA_SPU_GENERATED_DIR=out-gta/spu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/gen/spu`,
`WGPU_DIR=third_party/wgpu-native`, `PS3BASE_UWP_PROFILE=gta`,
`PS3BASE_UWP_TITLE_ID=BLES02219`, cible unique `ps3base_uwp`,
`RelWithDebInfo`, `PS3BASE_EXPORT_GATE=OFF`,
`PS3BASE_BUILD_UWP_DLL=ON`, `-j8`, strip
`x86_64-w64-mingw32-strip --strip-all`.

Préflight `dll-preflight.py --profile gta` : **VERDICT OK** — 12 DLL
== référence, `KERNEL32=77`, exports 6/6, `wgpu_native=51`, delta
PE=0, build-id `stack-pdb-0721` à l'ancre exacte. Chaînes après strip :
`stackpdb:` ×1, `merged` ×4, `PS3BASE_PIPE_CACHE_DISK` ×3,
`PS3BASE_MIRROR_LITE` ×9, `PS3BASE_DRAW_BATCH` ×1 (`PS3BASE_DRAWBATCH`
×0), `sessionframes armed` ×2, `drawbatch:` ×1, `pipecache:` ×11,
`mirrorlite:` ×1.

Dépôt NAS `_candidates/gta/stack-pdb-0721.dll/.json` en flux depuis le
lien signé `sandbox_repo_serve` ; md5 relu en flux NAS =
md5 bac = `76d20386d79659fe6357faaf2c68c666`, 63 650 304 o.
**Correction (premier dépôt) :** la livraison initiale n'avait déposé
la DLL que dans le cache local `_candidates/gta/` de la machine de
build (faux « md5 relu NAS » : c'était le md5 du bac, pas du NAS).
Cause : aucun `smbclient put` vers le partage `xbox-dev` n'avait été
exécuté. Redéposé en flux (`smbclient put` du bac `gta-stack-pdb-0720`
vers `//192.168.100.100/xbox-dev/_candidates/gta/`), puis relu
effectivement depuis le NAS : `smbclient get` → md5
`76d20386…`, taille 63 650 304 o, sha256 `dac9c794…` identiques ;
`xbox-nas-verify.py stack-pdb-0721` = **ARMABLE** (SF+ GOWA+ ARM+
cpt 5/5). Histogramme portable en place (sentinelle `sessionframes`) :
`xbox-hist-verify.py` armable sur la DLL NAS avec
`--counters 'stackpdb:'`. Aucun fichier >50 Mo sur noext, aucun
serveur HTTP local, aucun run.
