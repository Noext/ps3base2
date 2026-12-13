# VARIANT-NOPACE-HIST — grille supprimée + histogramme portable (BUILD only, aucun run)

Branche `perf/nopace-hist` depuis `perf/nopace` (`de0ac661`, fiche
`ae114371`), commit `10569925`. C'est la **seule jugeable par image**
de la famille nopace : `nopace-2342` (DLL `b4da5549…`, 68 606 719 o)
expose déjà `nopace: presents/waits/grid_us`, mais pas la distribution
des gaps par image — sans `frames.bin` GFRM1, ni buckets vblanks ni
p99 ne sont lisibles (un histogramme `log-averaged` est interdit
comme preuve, cf. `HIST-PORTABLE.md` / `XBOX-FRAMES-PROBE.md`).

> **Discriminateur, pas candidat d'adoption.** `nopace` supprime la
> cadence 59,94 Hz (présent dès que prêt, sans grille) : ce levier
> sert à trancher la cause des stalls ≥4 vb, pas à être adopté tel
> quel. Le verdict se joue sur la disparition des ≥4 vb **par image**
> + `waits=0` + captures t0/t30/t60 (à-coups/tearing).

## Mécanisme (inchangé, `de0ac661`)

- `runtime/src/lv2/rsx.cpp`, case `0x102`, après
  `gpu::rsx::present` / handler / fallback inchangés : chemin nopace
  actif par défaut (`PS3BASE_NOPACE` absent ou ≠ `0/off/no/false`) →
  `flip_done(buffer)` immédiat, ni `sleep_until_ns(next_flip)`
  (fps-unlock) ni armement/spin `pending_flip` levé par
  `vblank_thread` (16 683 333 ns). Kill-switch `PS3BASE_NOPACE=0` =
  historique exact (les deux chemins d'origine conservés).
- Preuve de levée : toutes les 600 présentations,
  `nopace: presents=N waits=0 grid_us p50=… max=…` (canal `rsx`,
  `session/ps3base.log`). `grid_us` = temps réel entre deux
  présentations scellées (p50/max, µs).

## Ajout histogramme portable (mesure seule, `10569925`)

Patch `docs/perf/hist-portable.patch` appliqué proprement
(`git apply` sans conflit : hunks `lv2/rsx.cpp` décalés de +46 lignes
nopace, aucun hunk nopace touché — vérifié au diff, ligne
`nopace: presents/waits/grid_us` intacte).

- `frametimeline.{h,cpp}` : gaps par image, 5 buckets demi-ouverts
  `[<16,7 / [16,7,33,4) / [33,4,50) / [50,66,7) / ≥66,7 ms)`,
  p50/p95/p99/max, `frames.bin` GFRM1 + `frametimeline.csv` +
  `frametimeline-summary.txt` sous `LocalState\session\`.
- Armement : constante partagée `GOWA_FRAMES_HIST` + sentinelle vide
  `LocalState\sessionframes` seule (`uwp_entry.cpp`, 0 `env.txt`) →
  `GOWA_FRAMES_HIST=1` + `GOWA_SESSION_DIR` ; désarmé : 1
  branche/hook, 0 `now_ns()`, aucun fichier (inerte).
- Aucun rendu/attente modifié : hooks no-op désarmés ; armé,
  `steady_clock`+`fprintf`/`fflush` par image (coût de mesure connu,
  cf. `HIST-PORTABLE.md`).

## Coquille `Grove.exe` — inchangée (aucune reconstruction)

Le levier nopace vit dans la DLL (`lv2/rsx.cpp`), pas dans la
coquille (`panel_dx.cpp` non touché par `de0ac661` ni par le patch
hist). La coquille officielle `8014db23…` (295 424 o) est donc
réutilisée telle quelle ; aucun déploiement EXE, aucune procédure
`GROVE-EXE-REF.md` pour cette variante.

## Critères de jugement (session `--probe frames-hist`, aucun run ici)

Critère = **disparition des ≥4 vb par image** (`frames.bin` GFRM1,
relu en flux, `hist_source=frames.bin` exigé — jamais
`log-averaged`, verdict refusé sans `frames.bin` exploitable) :

- **Primaire** : part des images à **≥4 vblanks** (gaps ≥66,7 ms,
  buckets `[50,66,7)` + `≥66,7` ms = 3 vb et au-delà à 59,94 Hz) en
  **forte baisse / disparition** vs bras témoin (même fenêtre de
  marche). C'est le critère qui juge ce levier : si la grille est la
  cause, les ≥4 vb disparaissent ; s'ils persistent, l'hypothèse
  grille tombe.
- **Preuve de levée** : `nopace: presents=N waits=0 grid_us p50/max`
  au log B — `waits=0` exigé (grille jamais attendue) ; `grid_us`
  résiduel rapporté à titre de contrôle.
- **Secondaire** : gap moyen (p50 des gaps `frames.bin`) et
  `spikes/min` (images ≥50 ms/min) en baisse ou stables ; p99/p99.9
  et max des gaps (`frametimeline-summary.txt`) en baisse ou stables.
  Somme des 5 buckets = `hist_total` ≈ flips de la fenêtre.
- Validité : `sessionframes armed` dans
  `LocalState\session\ps3base.log`, `frames.bin` GFRM1 relu,
  `hist_total` ≈ flips. Sans `frames.bin` exploitable :
  `hist_source=log-averaged(INTERDIT comme preuve)` — verdict
  refusé, pas moyenné.

**Captures t0/t30/t60 obligatoires + verdict tearing** : nopace
présente hors grille (intervalles irréguliers) — risque d'**à-coups**
et de **tearing** documenté. Les captures t0/t30/t60 des deux
manches doivent être comparées à la référence avant tout verdict
(`xbox-capture-diff.py` : `identique`/`acceptable`/`divergent`) ;
noter explicitement l'irrégularité d'intervalles (`grid_us` p50/max
+ buckets) en plus du diff statique. Tearing/à-coups visibles aux
captures = rejet pour adoption (mais le verdict mécanisme —
grille cause ou innocente — reste lisible sur `frames.bin` +
`waits=0`). Fidélité : runtime seulement, jamais le rendu (mêmes
flips/draws ; `draws/flip` = contrôle/alerte, jamais motif
d'invalidité).

| Issue | Lecture |
|---|---|
| **Les ≥4 vb disparaissent** (`frames.bin` B vs A, `waits=0` confirmé) | **Le tick est la cause** : l'image prête attendait la grille 59,94 Hz ; sans attente, elle sort immédiatement. `STALL-TIMING` confirmé. Levier discriminateur concluant — adoption refusée quand même (cadence supprimée, tearing à juger aux captures). |
| **`nopace` actif mais ≥4 vb inchangés** (`waits=0`, `presents` comptés, buckets inchangés) | **L'hypothèse grille tombe** : les stalls ≥4 vb viennent d'ailleurs (GPU/present, submit) ; levier disculpé et retiré de la pile. |
| `nopace:` absent du log B ou `waits>0` inexpliqué | Levée non prouvée (kill-switch, build-id ≠ `nopace-hist-0124`, ou `PS3BASE_NOPACE=0`) ⇒ session invalide, pas un verdict mécanisme. |

## Build livré (bac neuf, recette corrigée POSIX)

Bac Harbor **neuf** `gta-nopace-hist-0220` (`sbx_tccvgmatcm`,
xlarge), arbre `/workspace/src` (clone GitHub `perf/nopace-hist`
`10569925` ; `out-gta` md5 `52a00fa9…` + drop wgpu md5
`f4c6a94c…` repris du bac témoin `witness-posix` / session
`presentmode-hist` par liens signés bac→bac, `poll_wait.h` md5
`d213cbd5…` build-local). Recette : toolchain posix explicite
(`cmake/toolchain-posix.cmake` md5 `8374f61c…`, GCC 14-posix),
`RelWithDebInfo`, `PS3BASE_BUILD_UWP_DLL=ON`,
`PS3BASE_EXPORT_GATE=OFF`, `PS3BASE_UWP_PROFILE=gta`,
`PS3BASE_UWP_TITLE_ID=BLES02219`,
`PS3BASE_GENERATED_DIR=out-gta/ppu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/gen/spu`,
`GOWA_SPU_GENERATED_DIR=out-gta/spu`,
`WGPU_DIR=$WGPU/third_party/wgpu-native`, cible `ps3base_uwp` seule,
`-j8`, `x86_64-w64-mingw32-strip --strip-all`,
`PS3BASE_BUILD_ID=nopace-hist-0124`.

Artefact : `_candidates/gta/nopace-hist-0124.dll` + `.json`
(dépôt `smbclient` **dans le bac** vers `_candidates/gta/` ; md5
relu en flux NAS = bac = JSON :
`eb054e79ddf74eea712e630b99ea9ea9`, 63 595 008 o). Préflight
`dll-preflight.py --profile gta` **OK** (12 DLL, `KERNEL32=77`,
`libwinpthread-1=11`, wgpu ≥40 requis (51), 6 exports, delta PE
COFF seule, build-id lu à l'ancre exacte). Chaînes binaires (relu
en flux NAS) : `nopace:` ×1 ascii, `sessionframes` ×3 ascii + ×1
utf16le, `GOWA_FRAMES_HIST` ×3 ascii + ×1 utf16le (`presentmode:`
absent, attendu).

Distinction : `nopace-2342.dll` (`b4da5549…`, sans hist) ne porte
ni `sessionframes` ni `GOWA_FRAMES_HIST` — cette fiche décrit
l'empilement `10569925`, seul jugeable en distribution par image
(`--probe frames-hist` impossible sur `nopace-2342`, cf.
`NOPACE-SESSION.md`).

Aucun run, aucune console.
