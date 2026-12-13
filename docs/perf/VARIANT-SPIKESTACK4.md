# VARIANT-SPIKESTACK4 — pile pipecache-disk + mirror-lite + frustumcull (build only, aucun run)

Branche `perf/spikestack4` depuis `76ae9448` (= `c36ba73b`), HEAD `52a2de76` :
empilement cherry-pick de trois leviers prouvés/construits séparément, plus la
ligne de pile `stack4:`. Aucun run, aucune console pour cette variante.

## Composition (ordre, commits source → commits pile)

| Leviers | Source | Pile (`perf/spikestack4`) | Kill-switch |
|---|---|---|---|
| `pipecache-disk` (−1,83 ms) | `13279135` | `f9b5c89c` | `PS3BASE_PIPE_CACHE_DISK=0` |
| `mirror-lite` + hist portable (−4,5 ms, `_STAGEU` inclus) | `bdc566d7` (= `9221d290` fiche) | `2bfb7802` | `PS3BASE_MIRROR_LITE=0` (+ lots `_BGKEY/_BE/_STAGEU/_PROBES/_DUMMY/_CLOCKS/_MISC/_COUNTERS`) |
| `frustumcull` cull exact | `96284a9c` | `231ad911` | `PS3BASE_FRUSTUMCULL=0` + sentinelle retirée |
| sentinelle `frustumcull_on` | `3e1c98c0` | `e7dec060` | retirer `LocalState\frustumcull_on` |
| ligne `stack4:` | — | `273e181e` | — |
| fix lien `fcull_on_for_stack` | — | `52a2de76` | — |

Base `76ae9448` exacte quand les trois kills sont à 0 et la sentinelle retirée :
`pipecache_disk_enabled()` faux = aucune écriture ni pré-création ;
`ml_lite_cached()` faux = chaque lot retombe sur le chemin historique ;
`fcull_enabled()` faux = une branche prédite, aucun compteur, aucune lecture
dans `rsx::draw()`. L'histogramme portable est inerte sans sentinelle
`LocalState\sessionframes` (1 branche/hook).

## Conflits vérifiés (relecture du code, pas d'hypothèse)

- **`frustumcull` × `draw()` de mirror-lite** : le cull vit dans
  `gpu::rsx::draw()` (`rsx_renderer.cpp:3928`, après décodage `vdata[]`),
  **avant** l'appel `wgpu::draw(win)` (`:4831`) qui est le chemin mirror-lite
  (`wgpu_backend.cpp:4922`, `_STAGEU`/`_BGKEY`/`_BE`…). Un rejet fait
  `return skip(__LINE__)` dans le renderer : il court-circuite donc tout le
  mirror (pipeline/bind/record/draw) du draw rejeté. Un seul chemin `draw()`
  par couche, aucune duplication, mêmes gardes d'état : les gardes
  `fcull_state_ok()` (zpass/query en file, zcull, clip user, depth clamp,
  cible ≠ RT principal ou masque partiel) sont évaluées sur le même état
  RSX que le reste de `draw()`, jamais de cull si l'état bloque
  (`skipped_state`) ou si le VP n'est pas affine connu (`vp_nonaffine`,
  slot position issu du microcode VP `pos_slot`, jamais supposé 0).
- **Histogramme portable** : présent dans `bdc566d7` **et** `96284a9c`
  (même patch, fichiers identiques vus au diff). Au cherry-pick de
  `96284a9c`, les deux seules zones de conflit étaient les commentaires du
  `StageuTimer` de `stageu_flush()` et du submit de `present_frame()` —
  résolues en gardant une seule copie : vérifié après coup,
  `StageuTimer` ×1 définition, `submit_begin()` ×1 dans `wgpu_backend.cpp`.
  `frametimeline.h/.cpp`, hooks `rsx_renderer`/`lv2/rsx`, sentinelle
  `sessionframes` dans `uwp_entry` : une seule fois.
- **`poll_wait.h`** : ajouté par les deux branches (add/add) — même contenu
  fonctionnel, gardé celui de pipecache (provenance documentée en tête).
- **`_STAGEU` × `stageu-lite`** : déjà inclus dans mirror-lite (audit
  `7c9c2143`) — pas de second cherry-pick, pas de double emploi ; le gain
  `_STAGEU` est dans les −4,5 ms prouvés, pas en plus.
- **Ligne `stack4:`** (`273e181e`, patron `stack3:` de `fa23c7b5`) :
  `pipeplan_tick()`, 1/900 frontières, facteurs effectifs relus à la
  publication (`pipecache_disk_enabled()`, `ml_lite_cached()`,
  `gpu::rsx::fcull_on_for_stack()` — même cache statique que
  `fcull_enabled()`, défini dans le scope `gpu::rsx`, fix `52a2de76`) +
  cumuls pipecache/mirror. La ligne `frustumcull:` par fenêtre de 60 presents
  reste celle du renderer (`fcull_dump_and_reset()`), inchangée.

## Artefact déposé (vérifié sur le NAS)

`_candidates/gta/spikestack4-0714.dll` sur `//192.168.100.100/xbox-dev`
(63 641 088 o, md5 `4d77c528be5009f549afc9408c9b894b`) +
`spikestack4-0714.json` (md5 `391001b058072b4ffb01bac363f5a565`).
Build-id `spikestack4-0714`, `PS3BASE_BUILD_ID=spikestack4-0714`.

**Correction (13/12, après relecture NAS négative)** : le premier « dépôt »
était un `curl` vers le lien signé Harbor `sandbox_repo_serve` — il a écrit
une copie **locale** noext, jamais le NAS ; la relecture annoncée « flux
NAS = bac » relisait en fait le même lien Harbor. Corrigé : bac
`sbx_bx3hujycrc` repris, DLL vérifiée encore présente (mêmes md5/taille),
auth SMB récupérée du bac témoin par lien signé, dépôt réel par
`smbclient put` depuis le bac vers `xbox-dev/_candidates/gta/`, puis
**relecture effective depuis le NAS** (`smbclient get … /dev/stdout | md5sum`
= `4d77c528…` / `391001b0…`, taille 63 641 088 o) et
`xbox-nas-verify.py spikestack4-0714` → **ARMABLE** (SF+ GOWA+ ARM+).
Processus corrigé : un dépôt n'est livré qu'après md5+taille relus **sur le
NAS** (jamais depuis le lien Harbor ni une copie locale).

Bac neuf `gta-spikestack4-0714` (`sbx_bx3hujycrc`, xlarge, template
`ps3-native`, toolchain POSIX installée dans le bac : cmake 3.31.6, ninja
1.12.1, gcc/g++ 14-posix). Code amené par `git clone` direct GitHub `origin`
public `perf/spikestack4` @`52a2de76` (branche poussée sur `origin` — aucun
bundle/archive > 50 Mo sur noext). Recette corrigée POSIX :
`cmake/toolchain-posix.cmake` explicite (md5 `8374f61c…`), `out-gta` + wgpu
repris du bac témoin `gta-timeres-hist-0205` via liens signés
`sandbox_repo_serve`/`sandbox_fetch` (wgpu `f4c6a94c…` vérifié),
`poll_wait.h` versionné par le commit pipecache (pas de copie build-local),
cibles explicites `PS3BASE_GENERATED_DIR=out-gta/ppu`,
`GOWA_SPU_GENERATED_DIR=out-gta/spu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/gen/spu`, cible unique `ps3base_uwp`,
`RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip.

Préflight `--profile gta` : `VERDICT: OK` (12 DLL importées == référence,
`KERNEL32=77`, `WINMM=1`, `libwinpthread-1=11`, exports 6/6,
`wgpu_native=51`, build-id exact à l'ancre, delta PE = 0). Chaînes binaires
requises (ASCII) : `pipecache:` ×11, `mirrorlite:` ×1,
`frustumcull:` ×2, `stack4:` ×1, `PS3BASE_MIRROR_LITE` ×9,
`PS3BASE_FRUSTUMCULL` ×2, `sessionframes` ×3 (+1 UTF-16LE),
`GOWA_FRAMES_HIST` ×3 (+1 UTF-16LE), `frustumcull_on` ×1 UTF-16LE
(0 ASCII : littéral large), `spikestack4-0714` ×1.

## Critère de preuve (session, à venir — ne pas lancer ici)

- `% ≥3 vb` et `% ≥4 vb` (poolés par bras, IC95 Newcombe) à **charge appariée
  ±10 %** (`xbox-vb-dist.py --match-draws 10`) ou ajustée @1000
  (`xbox-load-adjusted.py`), jamais brut ; cohérence
  `|%(A1)−%(A2)| > 5 pts` → session instable, verdict invalide.
- `Δ draw ms` (`xbox-record-delta.py` ; mécanisme attendu ≈ −6,3 ms
  pipecache+mirror seul, IC90 excluant 0) et `Δ µs/draw`.
- **Pixel identique obligatoire** puisque `frustumcull` doit être invisible :
  captures t0/t30/t60 par bras + `xbox-capture-diff.py`, aucune différence
  tolérée ; `DEVICE_LOST` = 0 sur les 4 manches ; restauration `c36ba73b`
  prouvée. Jalon = `% ≥3 vb ≤ 5 %` apparié/ajusté, `n ≥ 300`/bras, fenêtre
  exploitable, **deux sessions consécutives** (`docs/perf/JALON-CRITERIA.md`).
- Armement à vérifier dans les logs avant tout verdict : ligne `stack4:`
  facteurs effectifs conformes à la manche (1/1/1 en pile pleine, frustum
  selon sentinelle), ligne `frustumcull: sentinel=… mode=ON|OFF` au boot,
  `frustumcull: tested>0` par fenêtre quand ON, `sessionframes armed`.

## Avertissement — ne pas lancer avant la manche ON de frustumcull

**Ne pas lancer cette pile comme preuve tant que la manche ON isolée de
`frustumcull` (build `frustumcull-sentinel-0555`, md5
`2833144e6ba611cd5991b4d891470203`) n'a pas donné
`skipped/tested ≥ 10 %`.** En dessous, le levier ne vaut pas son coût de test
(`us/tested` ≈ 0,2 µs/sommet indexé, balayage complet ~8 µs à vcount 86) et
son gain net (~0–1 ms à 10 %) ne change pas le verdict de pile ; au-dessus,
la preuve pixel 200 images ON vs OFF `diff=0` (sentinelle présence
`frustumcull_on`, même DLL) reste la condition d'activation par défaut —
rien ne passe à ON par défaut dans ce build. Le jalon exige encore
2,7–9,3 ms après les −6,3 ms prouvés ; `frustumcull` est le levier décisif
mais seulement s'il dépasse le seuil.
