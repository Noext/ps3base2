# VARIANT-SPIKESTACK5 — pile pipecache-disk + mirror-lite + frustumcull gardé (build only, aucun run)

Branche `perf/spikestack5` depuis `perf/spikestack4` (`de36557c`), HEAD `fd92f8f6` :
même pile que `spikestack4-0714` (`4d77c528be5009f549afc9408c9b894b`), sauf que le
`frustumcull` **ancien** (`96284a9c`, sans les gardes) est remplacé par la version
**gardée** `perf/frustumcull-guards` (`74341685dc4152106e337a3716bcb62d`,
cherry-pick `1f0ebfc3` → `4b0ebbab`, zéro conflit). Aucun run, aucune console
pour cette variante.

## Composition (ordre, commits source → commits pile)

| Leviers | Source | Pile (`perf/spikestack5`) | Kill-switch |
|---|---|---|---|
| `pipecache-disk` (−1,83 ms) | `13279135` | `f9b5c89c` (hérité stack4) | `PS3BASE_PIPE_CACHE_DISK=0` |
| `mirror-lite` + hist portable (−4,5 ms, `_STAGEU` inclus) | `bdc566d7` (= `9221d290` fiche) | `2bfb7802` (hérité stack4) | `PS3BASE_MIRROR_LITE=0` (+ lots `_BGKEY/_BE/_STAGEU/_PROBES/_DUMMY/_CLOCKS/_MISC/_COUNTERS`) |
| `frustumcull` **gardé** (viewport/flot/MV/topo + `why`) | `1f0ebfc3` sur `perf/frustumcull-guards` | `231ad911` (ancien) **remplacé par** `4b0ebbab` (cherry-pick `1f0ebfc3`) | `PS3BASE_FRUSTUMCULL=0` + sentinelle retirée |
| sentinelle `frustumcull_on` | `3e1c98c0` | `e7dec060` (hérité stack4, inchangée) | retirer `LocalState\frustumcull_on` |
| ligne `stack5:` (ex-`stack4:` renommée) | — | `273e181e` renommée dans `fd92f8f6` | — |
| fix lien `fcull_on_for_stack` (scope `gpu::rsx`) | — | `52a2de76` (hérité stack4, inchangé) | — |
| renommage `stack4:`→`stack5:` | — | `fd92f8f6` | — |

Base `76ae9448` exacte quand les trois kills sont à 0 et la sentinelle retirée :
`pipecache_disk_enabled()` faux = aucune écriture ni pré-création ;
`ml_lite_cached()` faux = chaque lot retombe sur le chemin historique ;
`fcull_enabled()` faux = une branche prédite, aucun compteur, aucune lecture
dans `rsx::draw()`. L'histogramme portable est inerte sans sentinelle
`LocalState\sessionframes` (1 branche/hook).

## Ce qui change vs `spikestack4` (et rien d'autre)

1. **Viewport** (`fcull_state_ok()`, `rsx_renderer.cpp:3370`) : garde exacte de
   l'audit `FRUSTUM-GUARDS-AUDIT.md` avant le retour OK — `sx,sy,sz > 0`
   (`RF(0x0A30/34/38)`), couverture complète `[ox-sx, sx+ox] ⊇ [0,clip_w]`,
   `[oy-sy, sy+oy] ⊇ [0,clip_h]`, `oz-sz <= 0 && sz+oz >= 1` (Z dans `[0,1]`,
   `RF(0x0A20/24/28)`). Dans `spikestack4`, le viewport n'était **jamais lu** :
   un draw visible après transform (échelle négative/partielle/décentrée)
   pouvait disparaître à tort.
2. **VP à flot** (`finish_pos()`, `vp_decompiler.cpp:240`) :
   `if (has_flow_) pos_bad_ = true;` en première ligne — une écriture `o[0]`
   en branche/boucle dont la lane resterait à `(0,0,0,1)` invalidationne la
   provenance (`pos_slot=-1`), jamais de cull. `finish_pos()` est appelé
   après l'émission complète : le GLSL émis est inchangé (OFF strict).
   Dans `spikestack4`, un VP à flot était accepté comme inconditionnel.
3. **Motion vectors** : `mv::enabled()` (env `GOWA_MV_DEBUG` ou DLSS-G/NR actif)
   rejette le cull — la passe vélocité n'est pas court-circuitée.
4. **Primitives non-triangles** : `topology_class(topo) != 2` (points/lignes)
   rejette le cull avant le test VP (`rsx_renderer.cpp:3958`).
5. **`skipped_state` granulaire** : `fcull_state_ok()` retourne un code
   `0..10` (`FCULL_OK`, puis par garde : zpass, queries, zcull, clip, bounds,
   target, mask, viewport, mv, topo). `FrustumCull` gagne `why[11]` et
   `vpwhy[3]` (sous-cas de `vp_nonaffine` : 0 slot hors plage, 1 slot sans
   données, 2 stride ≠ 16). `fcull_dump_and_reset()` journalise :

   ```
   frustumcull: tested=.. skipped=.. skipped_state=.. vp_nonaffine=.. us=.. planes=x+:.. x-:.. y+:.. y-:.. z+:.. z-:.. why=zpass:.. queries:.. zcull:.. clip:.. bounds:.. target:.. mask:.. viewport:.. mv:.. topo:.. vpwhy=range:.. nodata:.. stride:..
   ```

   On sait désormais *pourquoi* un draw n'est pas culé (garde bloquante
   dominante lisible dans `why`, sous-cas VP dans `vpwhy`). Dans
   `spikestack4`, `skipped_state` était un seul compteur muet.

**Inchangé vs stack4 (vérifié par diff)** : pile pipecache+mirror, sentinelle
`frustumcull_on` (présence = ON, relue au boot dans `uwp_entry` après
`sessionframes`, pose `PS3BASE_FRUSTUMCULL=1` avant `ps3base_main` ; le
renderer garde son env seul via le même cache statique `fcull_enabled()`),
histogramme portable présent une seule fois (`StageuTimer` ×1 définition,
`submit_begin()` ×1 dans `wgpu_backend.cpp`), `poll_wait.h` de pipecache,
`_STAGEU` déjà inclus dans mirror-lite (pas de double emploi). Seul renommage
fonctionnel visible : la ligne `stack4:` devient `stack5:` (`fd92f8f6`,
fonction `stack5_log_counters()`/`stack5_tick()`, même cadence 1/900 via
`pipeplan_tick()`, mêmes facteurs effectifs et cumuls).

## Point du cull gardé (relecture du code, pas d'hypothèse)

- **`frustumcull` × `draw()` de mirror-lite** : le cull vit dans
  `gpu::rsx::draw()` (`bool draw()`, `rsx_renderer.cpp:3455`) ; le bloc gardé
  démarre à `:3953` (`if (fcull_enabled()) { const uint32_t fwhy =
  fcull_state_ok(colors); … }`), après décodage `vdata[]`, **avant** l'appel
  `wgpu::draw(win)` (`:4867`) qui est le chemin mirror-lite
  (`wgpu_backend.cpp`, `_STAGEU`/`_BGKEY`/`_BE`…). Un rejet fait
  `return skip(__LINE__)` dans le renderer : il court-circuite donc tout le
  mirror (pipeline/bind/record/draw) du draw rejeté. Un seul chemin `draw()`
  par couche, aucune duplication, mêmes gardes d'état : les gardes
  `fcull_state_ok()` (zpass/query en file, zcull, clip user, depth clamp,
  cible ≠ RT principal ou masque partiel, **viewport**, **mv**, + garde
  **topo** dans `draw()`) sont évaluées sur le même état RSX que le reste de
  `draw()`, jamais de cull si l'état bloque (`skipped_state` + `why[...]`) ou
  si le VP n'est pas affine connu (`vp_nonaffine` + `vpwhy[...]`, slot
  position issu du microcode VP `pos_slot`, jamais supposé 0).
- **`why=`/`vpwhy=` journalisés** : oui — `fcull_dump_and_reset()`
  (`rsx_renderer.cpp:3388`), format `:3391` ci-dessus, appelé toutes les
  60 presents quand ON (`:6018`, `if (fcull_enabled()) fcull_dump_and_reset();`
  dans `present()`). OFF : aucun compteur, aucune ligne.
- **Ligne `stack5:`** (`fd92f8f6`, ex-`stack4:` de `273e181e`, patron de
  `stack3:`) : `pipeplan_tick()`, 1/900 frontières, facteurs effectifs relus à
  la publication (`pipecache_disk_enabled()`, `ml_lite_cached()`,
  `gpu::rsx::fcull_on_for_stack()` — même cache statique que
  `fcull_enabled()`, défini dans le scope `gpu::rsx`, fix `52a2de76`) +
  cumuls pipecache/mirror. La ligne `frustumcull:` par fenêtre de 60 presents
  reste celle du renderer (`fcull_dump_and_reset()`), inchangée dans son
  patron, enrichie de `why=`/`vpwhy=`.

## OFF strictement historique

Sans `PS3BASE_FRUSTUMCULL=1` et sans sentinelle `frustumcull_on` :
`fcull_enabled()` faux ⇒ branche prédite seule dans `draw()`, aucun compteur,
aucune lecture d'état ; `vp_decompiler` n'émet aucun GLSL différent
(`finish_pos()` ne touche que `pos_slot_`/`pos_matrix_`, lus uniquement dans
le bloc ON). Kill-switch complet : `PS3BASE_PIPE_CACHE_DISK=0` +
`PS3BASE_MIRROR_LITE=0` + `PS3BASE_FRUSTUMCULL=0` + sentinelle `frustumcull_on`
retirée = `76ae9448` exact pour le rendu (même affirmation que stack4,
héritée et revérifiée au diff).

## Artefact déposé

`_candidates/gta/spikestack5-0750.dll` (63 642 112 o, md5
`c55e3e94dce0c0160d4dd33c438b8d17`, sha256
`374ecae6c12dfc74bb1272ebce85c89c19ec86e81baf904bf33692b0b3fc43cd`,
relu en flux NAS = bac) + `spikestack5-0750.json` (5 571 o, md5
`07ce22d25b1a1c02b72133202f301521`, relu en flux NAS = local).
Build-id `spikestack5-0750`, `PS3BASE_BUILD_ID=spikestack5-0750`.

Bac neuf `gta-spikestack5-0750` (`sbx_wqp3jov4kw`, xlarge, template
`ps3-native`, toolchain POSIX installée dans le bac : cmake 3.31.6, ninja
1.12.1, gcc/g++ 14-posix). Code amené par `git clone` direct GitHub `origin`
public `perf/spikestack5` @`fd92f8f6` (branche poussée sur `origin` — aucun
bundle/archive > 50 Mo sur noext). Recette corrigée POSIX :
`cmake/toolchain-posix.cmake` explicite (md5 `8374f61c…`), `out-gta` + wgpu
repris du bac témoin `gta-spikestack4-0714` via liens signés
`sandbox_repo_serve`/`sandbox_fetch` (archives `52a00fa9…`/`49529c48…`,
`libwgpu_native.dll.a` `a456e069…` vérifié des deux côtés),
`poll_wait.h` versionné par le commit pipecache (pas de copie build-local),
cibles explicites `PS3BASE_GENERATED_DIR=out-gta/ppu`,
`GOWA_SPU_GENERATED_DIR=out-gta/spu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/gen/spu`, cible unique `ps3base_uwp`,
`RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip.
Build `[315/316]` rc=0 en ~11 min. Dépôt DLL bac→NAS en flux
(`sandbox_repo_serve` + `curl | smbclient put`), md5 relu en flux NAS = bac.
`xbox-hist-verify.py smb:_candidates/gta/spikestack5-0750.dll
--counters stack5:,mirrorlite:,frustumcull:,why=zpass,frustumcull_on,…`
→ `ARMABLE`.

Préflight `--profile gta` : `VERDICT: OK` (12 DLL importées == référence,
`KERNEL32=77`, `WINMM=1`, `libwinpthread-1=11`, exports 6/6,
`wgpu_native=51`, build-id exact à l'ancre, delta PE = 0). Chaînes binaires
requises (ASCII) : `stack5:` ×1 (`stack4:` ×0), `mirrorlite:` ×1,
`frustumcull:` ×2, `why=zpass` ×1, `vpwhy=` ×1, `sentinel=` ×1,
`pipecache:` ×11, `PS3BASE_MIRROR_LITE` ×9, `PS3BASE_FRUSTUMCULL` ×2,
`PS3BASE_PIPE_CACHE_DISK` ×3, `sessionframes` ×3 (+1 UTF-16LE),
`GOWA_FRAMES_HIST` ×3 (+1 UTF-16LE), `sessionframes armed` ×2,
`frustumcull_on` ×1 UTF-16LE (0 ASCII : littéral large),
`spikestack5-0750` ×1.

## Critère de preuve (session, à venir — ne pas lancer ici)

Piloté par le superviseur, **Δgap apparié ±10 %** et **Δ≥3 vb / Δ≥4 vb** :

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
- Armement à vérifier dans les logs avant tout verdict : ligne `stack5:`
  facteurs effectifs conformes à la manche (1/1/1 en pile pleine, frustum
  selon sentinelle), ligne `frustumcull: sentinel=… mode=ON|OFF` au boot,
  `frustumcull: tested>0` par fenêtre quand ON (avec `why=`/`vpwhy=`
  lisibles), `sessionframes armed`.

## Avertissement — ne pas lancer avant la manche ON `frustumcull-guards`

**Ne pas lancer cette pile comme preuve tant que la manche ON isolée de
`frustumcull-guards` (build `frustumcull-guards-0723`, md5
`74341685dc4152106e337a3716bcb62d`) n'a pas donné
`skipped/tested ≥ 10 %`.** C'est le build gardé isolé qui doit d'abord prouver
que le hors-frustum réel dépasse le seuil ; en dessous, le levier ne vaut pas
son coût de test (`us/tested` ≈ 0,2 µs/sommet indexé, balayage complet ~8 µs à
vcount 86) et son gain net (~0–1 ms à 10 %) ne change pas le verdict de pile ;
au-dessus, la preuve pixel 200 images ON vs OFF `diff=0` (sentinelle présence
`frustumcull_on`, même DLL — ici la `-0750` pile incluse) reste la condition
d'activation par défaut — rien ne passe à ON par défaut dans ce build. Le
jalon exige encore 2,7–9,3 ms après les −6,3 ms prouvés ; `frustumcull` est le
levier décisif mais seulement s'il dépasse le seuil. **Interdiction rappelée :
ne jamais lancer l'ancienne `frustumcull-sentinel-0555` (md5 `2833144e…`) ni
`spikestack4-0714` en manche ON** — viewport jamais lu, VP à flot accepté,
`skipped_state` muet : un draw visible peut disparaître.
