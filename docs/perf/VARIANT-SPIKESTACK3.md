# Variante `spikestack3` — pile pipecache-disk + mirror-lite + stageu-lite (`spikestack3-0554`)

DLL : `//192.168.100.100/xbox-dev/_candidates/gta/spikestack3-0554.dll`
(+ `.json` 5514 o), md5 `9ccd1043548d0f8531ce74cc7c1a6e49`, sha256
`fb1cdfcaddae9f288527321b62f84023b5a3c7f10f7c827f7bc6a2b5f9a857d8`,
63 637 504 o — **relu en flux SMB** (`smbclient get … /dev/stdout`,
md5+taille) après dépôt : conforme bac (`gta-spikestack3-0652`
`/workspace/spikestack3-0554.dll`, md5 relu dans le bac) ;
`xbox-nas-verify.py` → **ARMABLE** (`SF+ GOWA+ ENV- ARM+ cpt 5/5` ;
`env.txt` absent est informatif, l'armement réel est la sentinelle).
Build-id `spikestack3-0554` lu dans la DLL. Correction : une première
livraison n'avait déposé qu'une copie locale
`/root/Dev/ps3/moteur/_candidates/gta/` (pas le partage) — redéposée
sur le partage et relue en flux le 13/12.
Branche `perf/spikestack3` depuis `76ae9448` (= `c36ba73b`), tête
`56cdec32`. Préflight `--profile gta` OK (12 DLL, `KERNEL32=77`,
`WINMM=1`, `wgpu_native=51`, `libwinpthread-1=11`, 6/6 exports,
delta PE 0). `xbox-hist-verify` → **ARMABLE** (exit 0).
Bac neuf Harbor `gta-spikestack3-0652` (`sbx_qddrh5vzqv`, xlarge r730,
Debian 13), toolchain POSIX explicite (`cmake/toolchain-posix.cmake`
md5 `8374f61c…`, GCC 14-posix), `RelWithDebInfo`,
`PS3BASE_BUILD_ID=spikestack3-0554`, `PS3BASE_EXPORT_GATE=OFF`,
`ninja -j8 ps3base_uwp`, `x86_64-w64-mingw32-strip --strip-all`.
Aucun run, aucune console.

## Pourquoi cette pile

`mirror-lite` est **confirmé** en session ABBA : `mirror` 20/19 µs/draw
en A contre 15/16 en B, soit **−4,6 µs/draw ≈ −4,5 ms/image** (taux
post-init B 10,1 vs A poolé 14,7/réf 14,3). `pipecache-disk` est prouvé
(**−1,83 ms**, max 581→180). `stageu-lite` vaut **1–2 µs/draw**
(~1–2 ms). Cumul attendu **≈ −7,3 à −8,3 ms/image** contre 9–16 ms
requis pour le jalon (≤5 % de `≥3 vb`) : c'est la **seule candidate qui
peut franchir le jalon** à image identique.

## Levriers et conflits (ordre d'application depuis `76ae9448`)

| # | Levier | Commit source | Kill-switch |
|---|---|---|---|
| 1 | `pipecache-disk` | `13279135` → `feda5adc` | `PS3BASE_PIPE_CACHE_DISK=0` |
| 2 | `mirror-lite` + hist portable | `bdc566d7` → `356ce7b8` | `PS3BASE_MIRROR_LITE=0` (+ lots `_BGKEY`/`_BE`/`_STAGEU`/…) |
| 3 | `stageu-lite` (greffe) | `1a7e9b80` → `fa23c7b5` + fix `56cdec32` | `PS3BASE_STAGEU_LITE=0` |
| 4 | compteur `stack3:` | `fa23c7b5` | n/a (lecture seule) |

**Double emploi tranché** : `mirror-lite` (`bdc566d7`) porte déjà le lot
`_STAGEU` à l'identique de `stageu-lite` (`1a7e9b80`) — `StageU` manuel
sans zero-fill + `stageu_write` double voie + bindings à taille exacte
(`e732ac37`) + clé `BgKey` incluant les 4 tailles uniformes. Le
cherry-pick du mécanisme `stageu-lite` aurait donc doublé le code : **il
n'est pas appliqué**. Greffe limitée à ce que `stageu-lite` ajoute
réellement : le kill-switch indépendant `PS3BASE_STAGEU_LITE=0`
(AND-é au lot dans `ml_stageu_cached()`, `sul_lite_cached()`) et les
compteurs `stageulite:` (`writes`/`bytes`/`zero_fill_saved`,
fenêtre 5000 draws). Fix `56cdec32` : suppression de la déclaration
ambiguë `sul_emit_window` (même défaut que `4c1a7160`).

**Conflit dur résolu** : un seul, d'includes (`<filesystem>` du
pipecache vs `<climits>` de mirror-lite) — les deux gardés. Aucun autre
conflit (`git cherry-pick` propre par ailleurs).

**Histogramme portable** : déjà apporté par `bdc566d7` (sentinelle
`LocalState\sessionframes` seule, `GOWA_FRAMES_HIST` canonique +
`GOWA_FRAMETIMELINE` historique, timer `StageuTimer` dans
`stageu_flush` double voie, `submit_begin()`/`submit_end()` autour du
submit final, sorties GFRM1/csv inchangées) — rien à rajouter.

**Ligne `stack3:`** toutes les 900 frontières (`stack3_tick()` via
`pipeplan_tick`, même cadence que `pipecache:`) :

```
stack3: pipecache=1 mirror=1 stageu=1 loaded=N created=N missed=N hits=N writes=N bytes=N zero_fill_saved=N undef=N
```

Facteurs effectifs relus à la publication (`pipecache_disk_enabled()`,
`ml_lite_cached()`, `sul_lite_cached()`) ; `stack3_tick()` compte ses
propres frontières — si `PS3BASE_PIPE_CACHE_DISK=0`, `pipecache:` sort
tôt mais `stack3:` continue (facteur `pipecache=0`, cumuls figés).

## Critère de session (vs `frames-hist-2332`)

Protocole `--probe frames-hist` : **A** = `frames-hist-2332`
(md5 `fbb1c43f067fded4ce823aa051a0584a`, bras A officiel, sonde seule)
vs **B** = `spikestack3-0554`, ABBA détaché (`BUDGET=960`), fenêtre
`ly-@0.20:25`, route identique, sentinelle `sessionframes` seule.

- **`% ≥3 vb` et `% ≥4 vb` ajustés @1000** (poolés par bras, IC95
  Newcombe ; amélioration si IC95 < 0) — jamais bruts ; cohérence
  `|%(A1)−%(A2)| > 5 pts` → session instable, verdict invalide.
- **`Δ draw ms`** (`xbox-record-delta.py` ; mécanisme `Δdraw ≤ −1 ms`,
  IC90 excluant 0) et **`Δ µs/draw`** (`xbox-ms-per-draw.py`, avg seul,
  jamais p50).
- **Pixel obligatoire** : captures t0/t30/t60 par bras +
  `xbox-capture-diff.py`, aucune différence tolérée ;
  `DEVICE_LOST`=0 sur les 4 manches. `undef=0` exigé (bindings exacts).
- **Compteurs B** : `stack3: pipecache=1 mirror=1 stageu=1` ;
  `mirrorlite:` avg en baisse vs A ; `stageulite:` writes/bytes > 0 ;
  `pipecache:` `loaded>0` au 2e lancement, `hits` croissant.
- Invalideurs : sans `frames.bin`/`hist_source=log-averaged` → manche
  invalide ; régimes (draws/image tardif ≥20 s) différents → invalide.

Commande (dry-run d'abord, ne pas lancer ici) :

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=9ccd1043548d0f8531ce74cc7c1a6e49 B_SIZE=63637504 EXPECT_B_ID=spikestack3-0554 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag spikestack3 ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/spikestack3-0554.dll' spikestack3-0554
```

## Contre-épreuves sans rebuild (même session, un levier à la fois)

`PS3BASE_PIPE_CACHE_DISK=0`, `PS3BASE_MIRROR_LITE=0`,
`PS3BASE_STAGEU_LITE=0` (= historique exact `76ae9448` pour ce levier ;
pour stageu, `mirror-lite` reste actif sauf `_STAGEU` coupé). Arrêt :
Δ ≤ seuil A/A, p99 ↑, compteur nul, `DEVICE LOST` ⇒ rollback levier
par levier.

## Build / dépôt (reproductible)

Recette corrigée : bac neuf, `apt install
g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix
binutils-mingw-w64-x86-64 cmake ninja-build smbclient git curl` ;
`out-gta` + wgpu repris du bac témoin `gta-stageu-lite-0615` par liens
signés `sandbox_repo_serve`/`sandbox_fetch` (flux, `.tgz` <11 Mo,
md5 vérifiés) ; code amené par `git push` direct sur GitHub
(`perf/spikestack3`, tête `fa23c7b5` puis fix `56cdec32` fetché dans
le bac) puis cloné directement (HTTPS public, aucun bundle) ;
`cmake/toolchain-posix.cmake` build-local md5 `8374f61c…` ;
`poll_wait.h` de la branche (créé par `13279135`, aucun artefact
build-local à copier) ; cibles explicites
`PS3BASE_GENERATED_DIR=out-gta/ppu`,
`GOWA_SPU_GENERATED_DIR=out-gta/spu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/gen/spu`,
`WGPU_DIR=third_party/wgpu-native` (md5 `f4c6a94c…`/`a456e069…`
vérifiés), cible unique `ps3base_uwp`, `RelWithDebInfo`,
`PS3BASE_EXPORT_GATE=OFF`, `PS3BASE_BUILD_UWP_DLL=ON`, `-j8`, strip.
Dépôt NAS : `smbclient put` dans le bac vers
`//192.168.100.100/xbox-dev/_candidates/gta/spikestack3-0554.dll/.json`
(auth `-A` xbox-smb-rw, supprimée après usage) ; md5+taille relus en
flux SMB depuis le partage = bac (`9ccd1043…`, 63 637 504 o) ;
`xbox-nas-verify.py spikestack3-0554` → ARMABLE. Aucun fichier
>50 Mo sur `noext`, aucun serveur HTTP local, aucun run.
