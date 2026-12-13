# Variante warmwalk-hist — préchauffe explicite + histogramme par image

- **Base** : `e7f4fa6e` (`perf/warmwalk`, build `warmwalk-0032`, sur `76ae9448` = `c36ba73b`)
- **Branche** : `perf/warmwalk-hist`, commits `76a481d2` (patch) + `b6ef406a` (patch versionné)
- **Build-id** : `warmwalk-hist-0115`
- **DLL** : `_candidates/gta/warmwalk-hist-0115.dll`, 63 597 056 o,
  md5 `dd30cf5db06833dec4aa91491c720f13` (JSON `de6e8234a8efb0238a1feaa684e89d3e`) — relu en flux conforme

## Le changement

Identique à `warmwalk-0032` (`e217c832…`) : phase de préchauffe explicite à
l'entrée dans le monde — balayage caméra déterministe (120 presents) +
forçage des pipelines du plan et des textures du registre, kill-switch
`PS3BASE_WARM_WALK=0` — **plus** le patch histogramme portable
(`docs/perf/hist-portable.patch`) : frametimeline par image, armée par la
sentinelle `LocalState\sessionframes` seule (`GOWA_FRAMES_HIST`, 0 `env.txt`),
inerte désarmée (1 branche/hook). Compteurs `warmwalk:` inchangés :
`frames/pipes/uploads/ms/t_done` (log final `warmwalk: frames=…`).

## Critère (fenêtre `[t_inj+5,20 ; t_inj+62,20]`, vs bras A `frames-hist-2332`)

- **spikes/min** (images ≥50 ms/min) en baisse, **max** en baisse,
  **p99 / p99.9** en baisse (p99.9 calculé sur `frametimeline.csv`/`frames.bin`
  de la fenêtre, le summary ne donne que p50/p90/p95/p99/max) ;
- **Δgap** moyen vs `frames-hist-2332` (`fbb1c43f…`) négatif attendu.
- Session `--probe frames-hist` ABBA exigée (bras A officiel + sonde) ;
  `hist_total` = flips de fenêtre sinon histogramme invalide.

## Preuve « hors mesure » et contrôle en session

La ligne `warmwalk: frames=… t_done=…` (horodatée par `logging::write`) doit
précéder `t_inj` (dernière ligne `vpad file: ly-` du log vpad) : les seuils
de déclenchement (`draws>1M` ET `flips>2000`, dans `present()`) et le budget
de 120 presents s'épuisent avant l'injection `ly-` par construction.
**Contrôle** : après chaque manche, comparer les horodatages dans
`ps3base.log` — `warmwalk: frames=` < dernière `vpad file: ly-` (= `t_inj`) ;
si la ligne est absente ou postérieure, manche invalide pour l'hypothèse
« préchauffe hors fenêtre ». Vérifier aussi `position/cap au t_inj`
comparables au témoin (le trajet figé commence par `ly-`, pas par `rx`).

## Risques

- **Temps de chargement** : la phase dure `ms=` du log (120 frames de
  balayage + créations forcées + drain borné 5 s) — prix explicite payé avant
  la mesure, à lire dans le log.
- **Pic VRAM** : toutes les textures référencées et les pipelines du plan
  connus résident dès la préchauffe ; surveiller `DEVICE LOST`.
- Balayage `RX` transitoire avant `t_inj` (excursion fermée, retour neutre
  après budget épuisé).

## Ce que ça ne prouvera pas

**La rafale est déplacée, pas supprimée.** `PIPELINE-TIMING` mesure les
créations pendant la rafale des 20 premières secondes (139 ms médiane /
754 ms max) : warmwalk les paie avant `t_inj` au lieu de les éliminer. Un
gain spikes/p99 en fenêtre ne prouve ni un total moindre, ni une cause
racine traitée — seulement que la fenêtre de marche hérite moins de
créations/uploads. Le coût total (chargement + préchauffe) et le pic VRAM
restent hors critère.

## Build (bac neuf du point de vue source, recette POSIX corrigée)

Bac `warmwalk-0024` (`sbx_u3xk7sxyrm`, limite Harbor 40/40 atteinte : clone
frais `warmwalk-hist-src@b6ef406a` + dossier `build-fresh` neuf plutôt qu'un
nouveau bac), GCC 14-posix explicite (`x86_64-w64-mingw32-g++-posix` via
`toolchain-posix.cmake` bac-only md5 `8374f61c…`), `RelWithDebInfo`,
`PS3BASE_EXPORT_GATE=OFF`, `PS3BASE_BUILD_ID=warmwalk-hist-0115`,
`PS3BASE_BUILD_UWP_DLL=ON`, profil `gta`/`BLES02219`, `ninja -j6`
(318 cibles), strip `x86_64-w64-mingw32-strip --strip-all`.
Bac-only : `poll_wait.h` (md5 `d213cbd5…`). `out-gta` et
`third_party/wgpu-native` repris des builds prouvés (`spu_registry.cpp` md5
`ce0d697d…`). Code vers le bac par bundle incrémental 38 Ko en flux
(`sandbox_repo_serve` upload) puis `git fetch` ; aucun bundle/archive
>50 Mo sur noext (ordre superviseur 01:19, `wh.bundle` 113 Mo supprimé).

## Contrôles avant livraison

- `git diff --stat perf/warmwalk..perf/warmwalk-hist` : 9 fichiers
  (+1853/−1, patch versionné inclus) ; hors patch : 8 fichiers +538/−1.
- Préflight (`dll-preflight.py --profile gta`) : **VERDICT OK** — 12 DLL dont
  `KERNEL32`=77, `libwinpthread-1.dll` présente, `wgpu_native` 51, 6 exports
  dont `ps3base_uwp_main`, build-id `warmwalk-hist-0115` lu à l'ancre exacte,
  delta PE 0, GCC 14-posix.
- Chaînes binaire strippée : `warmwalk:` ×2 ASCII (dont `warmwalk: frames=`),
  `sessionframes` ASCII ×3 + UTF-16LE ×1, `GOWA_FRAMES_HIST` ASCII ×3 +
  UTF-16LE ×1, `frametimeline` ×6.
- Taille 63 597 056 o, `.text 0x39e2a00` (`warmwalk-0032` : 63 584 256 o /
  `.text 0x39e0200`, soit +12 800 o).
- Dépôt NAS en flux (`smbclient -A` + lien `sandbox_repo_serve`, aucun fichier
  >50 Mo durable sur noext) : md5 relu en flux identique (DLL `dd30cf5d…`,
  JSON `de6e8234…`).

Aucun run console.
