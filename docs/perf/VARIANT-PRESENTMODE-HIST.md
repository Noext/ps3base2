# VARIANT-PRESENTMODE-HIST — mode de présentation + histogramme portable (BUILD only, aucun run)

Branche `perf/presentmode-hist` depuis `perf/presentmode` (`66cd04f7`),
commit `d1860322` (empilement hist-portable `76ae9448..` sur le levier
presentmode `d785c146` + fix cast `b2c2b742`). C'est la **seule jugeable
par image** de la famille (b) : `presentmode-0012` (DLL `fb2680f6…`, EXE
`fa0ce0c4…`) expose déjà `presentmode: requested/got/images` et
`present_wait_us p50/p95/max`, mais pas la distribution des gaps par
image — sans `frames.bin` GFRM1, ni `hist_*` ni p99 ne sont lisibles (un
histogramme `log-averaged` est interdit comme preuve, cf.
`VARIANT-FRAMES-HIST.md`).

## Mécanisme (inchangé, `d785c146`/`b2c2b742`)

- Coquille (`panel_dx.cpp`, levier vivant sur console) :
  `PS3BASE_PRESENT_MODE` (`0`/`fifo` = SyncInterval 1 historique,
  défaut/autre = Immediate SyncInterval 0), `PS3BASE_PRESENT_IMAGES`
  (BufferCount borné [2,4], défaut 2), log `presentmode:` une fois,
  attente `Present1` chronométrée, ring 600, log `present_wait_us
  p50/p95/max` 1×/s. Kill-switch `PS3BASE_PRESENT_MODE=0` = historique
  exact.
- Backend wgpu (`wgpu_backend.cpp`, inerte sur console — `preinit`
  désactivé, surface jamais créée) : même sélection Immediate >
  Mailbox > Fifo, `desiredMaximumFrameLatency` bornée [2,4], mêmes logs
  `presentmode:`/`present_wait_us` autour de `wgpuSurfacePresent`.

## Ajout histogramme portable (mesure seule, `d1860322`)

Patch `docs/perf/hist-portable.patch` appliqué proprement (`git apply`
sans conflit sur `wgpu_backend.cpp` : le hunk submit encadre le
`wgpuQueueSubmit` du cadre, la ligne candidate `ring_note_submit();`
est conservée ; les logs `presentmode:`/`present_wait_us` des deux
chemins sont intacts, vérifiés au diff).

- `frametimeline.{h,cpp}` : gaps par image, 5 buckets demi-ouverts
  `[<16,7 / [16,7,33,4) / [33,4,50) / [50,66,7) / ≥66,7 ms)`, p50/p95/p99/
  max, `frames.bin` GFRM1 + `frametimeline.csv` +
  `frametimeline-summary.txt` sous `LocalState\session\`.
- Armement : sentinelle vide `LocalState\sessionframes` seule
  (`uwp_entry.cpp`) → `GOWA_FRAMES_HIST=1` + `GOWA_SESSION_DIR` ;
  désarmé : 1 branche/hook, 0 `now_ns()`, aucun fichier.
- Aucun rendu/attente modifié : hooks no-op désarmés ; armé,
  `steady_clock`+`fprintf` par image (coût de mesure connu, cf.
  `HIST-PORTABLE.md`).

## Coquille `Grove.exe` — réutilisée sans reconstruction

`panel_dx.cpp` est inchangé entre `66cd04f7` et `d1860322` (le patch
hist ne touche pas le chemin coquille). La coquille livrée
`_candidates/gta/Grove-presentmode-0012.exe` (md5
`fa0ce0c4def14dcd971fc8a228b050e7`, 296 960 o, build-id
`presentmode-0012`, chaînes `presentmode:`/`present_wait_us`/
`PS3BASE_PRESENT_*` revérifiées) est donc **réutilisée telle quelle** :
aucune reconstruction xwin n'est nécessaire pour cette variante.

Le couple à déployer reste donc : `presentmode-hist-<HHMM>.dll`
(nouvelle DLL ci-dessous) **+** `Grove-presentmode-0012.exe` (inchangée).
Tester la nouvelle DLL avec l'ancienne coquille `8014db23…` ne mesure
que le chemin wgpu (inerte) — le levier coquille exige l'EXE candidate.

Déploiement EXE soumis à la procédure `GROVE-EXE-REF.md` : **gta-unif
seulement** (`local.privategrove.unif`), sauvegarde hors partage
prouvée (md5 relu = `8014db23…`), dépôt en flux, restauration prouvée
dans la même session, marqueur `GROVE-DIRTY.txt` si échec ; paquets
`local.privategrove.shell` (GTA 0.8.282) et `lego-unif` intouchables.
Procédure manuelle détaillée : `PRESENTMODE-DEPLOY.md` (`e1414e3c`).

## Critères de jugement (session `--probe frames-hist`, aucun run ici)

Primaire (mécanisme) :

- `present_wait_us` **p95 et max en baisse** vs bras témoin (même
  fenêtre de marche) : Immediate/Mailbox doit réduire l'attente au
  flip vs Fifo (p50 stable attendu, p95/max ↓) ;
- nombre d'images à **3 vblanks en baisse** : `hist_50_66_7` (gaps
  [50,0 ; 66,7) ms) en baisse — 3 vblanks ≈ 50,05 ms à 59,94 Hz.

Secondaire (totaux, jamais seul juge) :

- `spikes/min` (images ≥ 50 ms/min) en baisse ou stable ;
- p99.9 / max des gaps en baisse ou stable (`gap_ms … max=` du
  `frametimeline-summary.txt` ; somme des 5 buckets = `hist_total` =
  flips de la fenêtre, pas ≈ flips/60).

Validité : `sessionframes armed` dans `LocalState\session\ps3base.log`,
`frames.bin` GFRM1 relu (`hist_source=frames.bin`), `hist_total` ≈
flips de la fenêtre. Sans `frames.bin` exploitable :
`hist_source=log-averaged(INTERDIT comme preuve)` — verdict refusé, pas
moyenné.

Captures **obligatoires** t0/t30/t60 **+ verdict tearing** : Immediate
(SyncInterval 0) peut déchirer l'image (le commentaire historique
`panel_dx.cpp` rappelle pourquoi SyncInterval 0 avait été abandonné).
Tearing visible aux captures = rejet du défaut Immediate (repli
`PS3BASE_PRESENT_MODE=fifo` ou `0`), même si `present_wait_us` baisse.

## Build livré (bac neuf, recette corrigée POSIX)

Bac Harbor **neuf** `gta-presentmode-hist-0143` (`sbx_q3iywqhjhq`,
xlarge), arbre `/workspace/src` (snapshot témoin `76ae9448` + patch
`76ae9448..d1860322` appliqué par `git am` ; `out-gta` md5
`52a00fa9…` + drop wgpu md5 `49529c48…` repris du bac témoin
`witness-posix` par liens signés bac→bac). Recette : toolchain posix
explicite (`cmake/toolchain-posix.cmake` md5 `8374f61c…`, GCC 14-posix,
`poll_wait.h` md5 `d213cbd5…` build-locaux), `RelWithDebInfo`,
`PS3BASE_BUILD_UWP_DLL=ON`, `PS3BASE_EXPORT_GATE=OFF`,
`PS3BASE_UWP_PROFILE=gta`, `PS3BASE_UWP_TITLE_ID=BLES02219`,
`PS3BASE_GENERATED_DIR=out-gta/ppu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/gen/spu`,
`GOWA_SPU_GENERATED_DIR=out-gta/spu`,
`WGPU_DIR=$WGPU/third_party/wgpu-native`, cible `ps3base_uwp` seule,
`-j8`, `x86_64-w64-mingw32-strip --strip-all`,
`PS3BASE_BUILD_ID=presentmode-hist-0157`.

Artefact : `_candidates/gta/presentmode-hist-0157.dll` + `.json`
(md5/taille relus en flux NAS = bac, voir JSON). Préflight
`dll-preflight.py --profile gta` **OK** (12 DLL, `KERNEL32=77`,
`libwinpthread-1=11`, wgpu ≥40 requis, 6 exports, delta PE COFF seule,
build-id lu à l'ancre exacte). Chaînes binaires (relu en flux) :
`presentmode:`, `present_wait_us`, `sessionframes`, `GOWA_FRAMES_HIST`.

Distinction : `presentmode-0012.dll` (`fb2680f6…`, sans hist) ne porte
ni `sessionframes` ni `GOWA_FRAMES_HIST` — cette fiche décrit
l'empilement `d1860322`, seul jugeable en p99/p99.9 par image.

Aucun run, aucune console.
