# VARIANT-GRIDANCHOR-HIST — grille ancrée + histogramme portable (BUILD only, aucun run)

Variante instrumentée de `perf/gridanchor` (`a41410d6` sur `76ae9448`) :
même mécanisme de grille, **plus** le patch histogramme portable
(`fc0d1624`, sentinelle `sessionframes`). C'est la **seule jugeable en p99**
au sens du protocole mécanisme : sans `frames.bin`, les gaps par image
n'existent pas et ni `hist_*` ni p99 ne sont lisibles (un histogramme
`log-averaged` est interdit comme preuve, cf. `VARIANT-FRAMES-HIST.md`).

## Mécanisme (`runtime/src/lv2/rsx.cpp`, `a41410d6`, inchangé)

- Ancre `t0 + k·P` avec `P = 16 683 333 ns` tronqué par `time_scale` à chaque
  itération (tick vblank 59,94 Hz) et `P = 1e9/target/time_scale` au limiteur
  fps-unlock du flip (`case 0x102`, actif sur Xbox via `GOWA_FPS_UNLOCK=1`).
- Si l'échéance est déjà passée de ≥ 1 période : **pas de sommeil**,
  resynchronisation de `k` sur l'horloge (`k_resync` compté par fenêtre) —
  jamais de rattrapage en rafale.
- Sonde commune `gridanchor: err_us p50=… p95=… max=… k_resync=… n=… period_us=…`
  par fenêtre de 60 ticks (p50/p95/max sur `|err|`, `err` = réveil − échéance
  absolue, lu juste après `sleep_until_ns`).
- Kill-switch `PS3BASE_GRID_ANCHOR=0` : chemins historiques octet pour octet
  sur les deux grilles, sonde éteinte.

## Aucun saut de trame introduit (vérifié au code, `fc0d1624`)

Le mécanisme ne **change que l'échéance visée**, jamais le nombre d'images :

- Limiteur flip : chaque paquet `0x102` qui entre produit exactement un
  `present()` suivi d'un `flip_done()` (`return CELL_OK` après, chemin
  inchangé). La branche ancrée soit dort jusqu'à `deadline`, soit — échéance
  manquée — ne dort pas et avance la grille à `deadline + (missed+1)·period` ;
  dans les deux cas le flip part immédiatement après, sans boucle de
  rattrapage et sans paquet avalé. Un retard < 1 période repart de
  `deadline + period` (pas de `now + period`) : l'image suivante n'est que
  décalée, pas supprimée.
- Tick vblank : chaque itération émet toujours un tick complet
  (`vblank_tick()` + compteur + `gcm_post_vblank()` + événement), y compris
  après resync de `k` (le tick de l'échéance manquée est émis sans sommeil,
  puis `k` saute à la première échéance future — aucun tick synthétisé en
  rafale, aucun tick sauté).
- Le patch histogramme (`frametimeline`) est en mesure seule : hooks no-op
  désarmés (1 branche), aucun rendu/attente modifié.

Contre-épreuve en session : `PS3BASE_GRID_ANCHOR=0` doit reproduire le
comportement historique (mêmes flips, `err_us` absents) — divergence
d'images/flips entre les deux modes = rejet du mécanisme, pas un effet voulu.

## Critères de jugement (session `--probe frames-hist`, sentinelle seule)

Primaire (mécanisme) :

- `err_us` **p95 et max en baisse** vs bras témoin : la grille ancrée ne
  ré-ancre plus sur le retard, donc la dispersion ±3 ms/image historique
  doit se resserrer (p50 stable, p95/max ↓, `k_resync` rare et borné) ;
- nombre d'images à **3 vblanks en baisse** : `hist_50_66_7` (gaps
  [50,0 ; 66,7) ms) en baisse — 3 vblanks ≈ 50,05 ms à 59,94 Hz.

Secondaire (totaux, jamais seul juge) :

- `spikes/min` (images ≥ 50 ms/min, route identique) en baisse ou stable ;
- p99.9 / max des gaps en baisse ou stable (`gap_ms … max=` du
  `frametimeline-summary.txt`, ligne `hist_*` : somme des 5 buckets =
  `hist_total` = flips de la fenêtre).

Validité : `sessionframes armed` dans `LocalState\session\ps3base.log`,
`frames.bin` GFRM1 relu (`hist_source=frames.bin`), `hist_total` ≈ flips
de la fenêtre (pas ≈ flips/60). Scripts :
`xbox-fair-ab-session.sh --probe frames-hist` (bras A = `frames-hist-2332`
officiel, bras B = cette variante) ou verdict mécanisme par famille
(`MECHANISM-PROTOCOL.md` : compteur du mécanisme d'abord, max/p99.9 en plus).

## Build livré (bac neuf, recette témoin corrigée)

Bac Harbor **neuf** `gta-gridanchor-hist-0115` (`sbx_3u7o4ffzew`, xlarge,
POSIX), clone `git` direct de `perf/gridanchor` @`fc0d1624` (aucun
bundle/archive sur noext ; `out-gta` + `wgpu-native` repris du bac témoin
`witness-posix` par lien signé `gridanchor-inputs.tgz`). Recette témoin :
`cmake/toolchain-posix.cmake` (GCC 14-posix explicite), `RelWithDebInfo`,
`PS3BASE_BUILD_UWP_DLL=ON`, `PS3BASE_EXPORT_GATE=OFF`,
`PS3BASE_UWP_PROFILE=gta`, `PS3BASE_UWP_TITLE_ID=BLES02219`,
`GENERATED_DIR=out-gta/ppu`, `SPU_NATIVE_GEN_DIR=out-gta/spu_native`,
`GOWA_SPU_GENERATED_DIR=out-gta/spu`, `WGPU_DIR=third_party/wgpu-native`,
cible `ps3base_uwp` seule, `-j8`,
`x86_64-w64-mingw32-strip --strip-all`,
`PS3BASE_BUILD_ID=gridanchor-hist-0025`. Artefact :
`_candidates/gta/gridanchor-hist-0025.dll` (md5
`ddb5ff5672f8f013ca3564cdbafdcb28` relu en flux NAS = bac, 63 593 472 o)
+ `.json` (`fields_to_extract`). Préflight `dll-preflight.py --profile gta`
**OK** (rc 0) : 12 DLL, `KERNEL32=77`, `libwinpthread-1=11`,
`wgpu_native=51`, exports 6/6, delta PE = 0, build-id lu à l'ancre
exacte. Chaînes binaires (NAS relu en flux) : `gridanchor:` ×1 ASCII,
`sessionframes` ×3 ASCII + ×1 UTF-16LE, `GOWA_FRAMES_HIST` ×3 ASCII +
×1 UTF-16LE.

Distinction : `gridanchor-0011.dll` (`a41410d6` seul, cf.
`VARIANT-GRIDANCHOR.md`) ne porte **pas** ces chaînes — cette fiche
décrit l'empilement livré ici (`fc0d1624`), seul jugeable en p99.
