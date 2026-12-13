# VARIANT-MIRRORWIN — pile mirror-lite + winlite (build only, aucun run)

Branche `perf/mirrorwin` depuis `76ae9448` (= `c36ba73b`, la base qui
boot). Un seul changement d'objectif : empiler les deux leviers du même
bloc mirror par deux postes distincts, avec leurs deux kill-switches.

## Composition (ordre, commits source → commits pile)

| Leviers | Source | Pile (`perf/mirrorwin`) | Kill-switch |
|---|---|---|---|
| `mirror-lite` + hist portable (draw −4,29 ms, gap −1,95 ms prouvés) | `bdc566d7` (= fiche `9221d290`) | `332aa558` | `PS3BASE_MIRROR_LITE=0` (+ lots `_BGKEY/_BE/_STAGEU/_PROBES/_DUMMY/_CLOCKS/_MISC/_COUNTERS`) |
| `winlite` (0,3–0,9 ms de draw estimés, risque pixel réel) | `823564c5` (fiche `9882e2a3`) | `2bab93f8` | `PS3BASE_WINLITE=0` |
| ligne `mirrorwin:` | — | `30f2ff69` | — |
| fix lien `winlite_on_for_stack` | — | `0a531f9e` | — |

`PS3BASE_MIRROR_LITE=0` + `PS3BASE_WINLITE=0` = `76ae9448` exact : côté
mirror-lite, chaque lot retombe sur le chemin historique
(`ml_*_cached()` faux) ; côté winlite, `memset` de `DrawInputs`, deux
`texture_regs()` par unité à données, parcours `layout.regions` par
draw. L'histogramme portable est inerte sans sentinelle
`LocalState\sessionframes` (1 branche/hook).

## Chevauchement vérifié en code (pas d'hypothèse)

- **Aucun symbole commun.** Les deux cherry-picks s'appliquent sans
  conflit textuel (`merge-tree` propre sur `76ae9448`) et, relu dans le
  code fusionné : les symboles `ml_*`/`ML_*` vivent uniquement dans
  `wgpu_backend.cpp` (clé BG hachée, `_STAGEU`, sondes gatées) ; les
  symboles `wl_*`/`winlite_on` vivent uniquement dans
  `rsx_renderer.cpp` (prologue texture) et `texture_decode.{h,cpp}`
  (mip précalculés). `mir_tex_offset/main`, remplis jamais lus, ont été
  supprimés par winlite (`2bab93f8`) : plus aucune référence.
- **`texture_offset/main` à l'identique dans les deux modes winlite.**
  Le prologue winlite remplit le relevé unique `wl_tr[]` pour chaque
  unité `fp->textures`, y compris sans données hôte (`ht` absent) ; le
  bloc sampler et le bloc `texture_offset/main` consomment ce relevé,
  et les unités sans `ht` (ignorées par le bloc sampler) reçoivent
  offset/main depuis `wl_tr[]` — exactement la correction du magenta
  0.8.207/0.8.246 préservée. Le raccourci `_DUMMY` de mirror-lite
  (`texture_offset==0` ⇒ dummy + dsampler) lit donc les mêmes valeurs
  avec winlite ON, OFF ou mirror-lite coupé : aucune divergence.
- **Mémoire du `memset`.** `DrawInputs` a des défauts membres (nuls,
  coût nul) sauf `bytes_per_texel=4`, `sampler.levels=1`, `write_mask=0xF`
  et `mapping={0,1,2,3}`. Hors masque `fp->textures`, le backend ne lit
  que `texture_offset` (rempli), `texture_mask` (rempli) et les vues
  dummy ; les unités à données assignent tous les champs lus
  (`pixels/width/height/bytes_per_texel/vk_format/bytes/content_hash/
  mapping/sampler.*/mips[]`). `sampler.levels` et `write_mask` ne sont
  lus que pour les unités remplies — donc ON (défauts) ≡ OFF (`memset`
  puis mêmes assignations). Voir la fiche winlite `9882e2a3`.
- **`StageuTimer` ×1.** `stageu_flush()` (double voie vector + lite)
  porte un seul timer, présent une seule fois dans `wgpu_backend.cpp`
  (définition + usage) ; `submit_begin()/submit_end()` ×1 dans
  `present_frame()`. L'histogramme portable vit une seule fois : celle
  de `bdc566d7` (constantes `kEnvHist`/`kEnvHistAlt`, summary 5 buckets
  demi-ouverts, `GOWA_FRAMES_HIST` canonique posé par la sentinelle).
  La chaîne hist de winlite (`a405aad4`/`e8674b5b`/`fc7b6ffa`/`1125d708`)
  n'est pas reprise : même contenu fonctionnel, déjà présent.
- **Ligne `mirrorwin:`** (`30f2ff69`, patron `stack4:` de spikestack4) :
  `pipeplan_tick()`, 1/900 frontières, facteurs effectifs relus à la
  publication (`ml_lite_cached()`, `gpu::rsx::winlite_on_for_stack()` —
  même cache statique que le prologue winlite, `rsx.h`) + cumuls
  `candidates/hash_hits/hash_miss/memo_hits/undef`. La preuve du levier
  winlite reste sa ligne `winlite:` (renderer, par 1200 draws).
- **Premier build** : `undefined reference to
  gpu::rsx::winlite_on_for_stack()` — définition placée par erreur dans
  le namespace anonyme du renderer (lien interne). Corrigé en
  `0a531f9e` (définition en `gpu::rsx` à côté de `reg()`, patron
  `fcull_on_for_stack`), rebuild incrémental vert.

## Artefact déposé

`_candidates/gta/mirrorwin-0816.dll` (63 612 928 o, md5
`d5edb8732c834d89cd95e23a1dc72a93`, relu en flux NAS = bac) +
`mirrorwin-0816.json`. Build-id `mirrorwin-0816`,
`PS3BASE_BUILD_ID=mirrorwin-0816`. Bac neuf `gta-mirrorwin-0816`
(`sbx_4nx3gthnle`, xlarge, template `ps3-native`, toolchain POSIX
installée dans le bac : cmake 3.31.6, ninja 1.12.1, gcc/g++ 14-posix).
Code amené par `git clone` direct GitHub `origin` public
`perf/mirrorwin` @`30f2ff69` (branche poussée sur `origin` — aucun
bundle/archive > 50 Mo sur noext), recette corrigée POSIX :
`cmake/toolchain-posix.cmake` explicite (md5 `8374f61c…`), `out-gta` +
wgpu repris du bac témoin `gta-spikestack5-0750` via liens signés
`sandbox_repo_serve`/`sandbox_fetch` (wgpu `f4c6a94c…` vérifié),
`poll_wait.h` build-local (md5 `1287b293…`, même provenance que le
témoin), cibles explicites `PS3BASE_GENERATED_DIR=out-gta/ppu`,
`GOWA_SPU_GENERATED_DIR=out-gta/spu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/gen/spu`, cible unique
`ps3base_uwp`, `RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip.

Préflight `--profile gta` : `VERDICT: OK` (12 DLL importées ==
référence, `KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`,
build-id exact à l'ancre, delta PE = 0). Chaînes binaires requises
(ASCII) : `mirrorwin:` ×1, `winlite:` ×1, `reg_reads` ×1,
`mirrorlite:` ×1, `PS3BASE_WINLITE` ×1, `PS3BASE_MIRROR_LITE` ×9,
`sessionframes` ×3 (+1 UTF-16LE), `GOWA_FRAMES_HIST` ×3 (+1 UTF-16LE),
`sessionframes armed` ×2, `mirrorwin-0816` ×1.
`xbox-hist-verify --counters 'mirrorwin:,winlite:,PS3BASE_WINLITE,PS3BASE_MIRROR_LITE'`
sur la DLL NAS : **ARMABLE** (exit 0).

## Critère de preuve (session, à venir — ne pas lancer ici)

- **Δgap apparié ±10 %** (`xbox-vb-dist.py --match-draws 10` ou
  `xbox-load-adjusted.py` @1000, jamais brut) + **Δ≥3 vb < 0** et
  **Δ≥4 vb non dégradé** (IC95 Newcombe) ; cohérence
  `|%(A1)−%(A2)| > 5 pts` → session instable, verdict invalide.
- **Pixel identique obligatoire**, avec contre-épreuve
  `PS3BASE_WINLITE=0` sur ce même build (captures t0/t30/t60 +
  `xbox-capture-diff.py`, `diff=0` exigé) : le motif a déjà magentaïsé
  en 0.8.207 — tout écart pixel = rejet immédiat, quel que soit le gain,
  retour à `PS3BASE_WINLITE=0`.
- **Abandon si `reg_reads/units` ne baisse pas** : la ligne `winlite:`
  doit passer de ~2,0 (OFF) à ~1,0 (ON) ; sinon le levier ne s'exerce
  pas et le verdict tombe sans analyse Δ.
- `DEVICE_LOST` = 0 sur toutes les manches ; restauration `c36ba73b`
  prouvée après chaque manche.
- Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
  `hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, fenêtre
  effective divergente > 10 %, build-id mismatch, `mirrorwin:` absent
  ou facteurs ≠ attendus pour la manche.

## Kill-switches / repli

`PS3BASE_MIRROR_LITE=0` seul = winlite seul sur `76ae9448` ;
`PS3BASE_WINLITE=0` seul = mirror-lite seul (le levier prouvé) ;
les deux à 0 = `76ae9448` exact (histogramme inerte sans sentinelle).
