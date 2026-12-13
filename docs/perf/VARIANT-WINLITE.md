# VARIANT-WINLITE — bloc mirror sans travail redoublé (build only, aucun run)

Branche `perf/winlite` depuis `76ae9448` (= `c36ba73b`), commit code
`823564c5` + histogramme portable `a405aad4`/`e8674b5b`/`fc7b6ffa`
(sentiment `sessionframes` seule) + `1125d708` (`GOWA_FRAMES_HIST`
canonique, patron `adf7a413`). Un seul changement logique : ne pas
refaire le travail du bloc mirror (`rsx_renderer.cpp`, `wgpu::enabled()`).

## Les trois sous-optimisations (mêmes valeurs transmises à wgpu)

- **A — relevé regs dédoublonné.** `texture_regs(tu)` est lu une fois par
  unité `fp->textures` en prologue (`wl_tr[]`), consommé par le bloc
  sampler ET par `texture_offset/main` — y compris les unités déclarées
  sans données hôte : le premier relevé remplit offset/main même quand
  `ht` est absent (le défaut 0.8.207 qui magentaïsait, dont la correction
  0.8.246 était un second relevé, est ici évité par le relevé unique).
  Les deux sondes NDC réutilisent le même relevé. Les tableaux
  `mir_tex_*` (remplis, jamais lus) sont supprimés.
- **B — mip précalculés au décodage.** `build_mip_descs()` (texture_decode)
  calcule la chaîne layer-0 sur `tex->layout` au moment du décodage
  (`bind_texture`, après `host_pixels.assign`) ; le bloc mirror copie
  `mip_descs` verbatim au lieu de re-parcourir `layout.regions` par draw.
- **C — slots hors masque non zéro-initialisés.** `DrawInputs` n'est plus
  `memset`é : défauts membres (nuls, coût nul), chaque autre champ est
  assigné sans condition plus bas, les slots hors `fp->textures` ne sont
  jamais lus par le backend (vues dummy). Le memset de 16 `Texture` +
  16 pointeurs vertex par draw disparaît.

Kill-switch `PS3BASE_WINLITE=0` = `76ae9448` exact (memset, 2 relevés par
unité à données, parcours régions par draw). Compteurs
`winlite: units/reg_reads/slots on=… draws=…` par 1200 draws mirror :
attendu `reg_reads ≈ units` en ON contre `≈ 2·unités-à-données` en OFF.

## Artefact déposé

`_candidates/gta/winline-0651.dll` (63 593 984 o, md5
`41babff2462e7059e5eb7842fde6d753`, sha256
`0ba74d744ecc4bdedbdf364b892a8c8080cad821a16278916084ea9b84c61f17`,
relu en flux bac = NAS) + `winlite-0651.json`. Build-id `winlite-0651`
(`PS3BASE_BUILD_ID=winlite-0651`).

Bac neuf `gta-winlite-0649` (`sbx_v3pdjkkgtg`, xlarge, clone `git` direct
`origin/perf/winlite` @ `1125d708` — aucun bundle/archive >50 Mo sur
noext), recette corrigée POSIX (toolchain explicite md5 `8374f61c…`,
`poll_wait.h` build-local md5 `d213cbd5…`, `out-gta` + wgpu repris en flux
signés du bac `gta-ringmap-fix-0623`, wgpu md5 `f4c6a94c…` vérifié),
cible unique `ps3base_uwp`, `RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`,
strip.

Préflight `--profile gta` : `VERDICT: OK` (12 DLL importées == référence,
`KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`, build-id exact à
l'ancre, delta PE = 0), relu local sur la DLL déposée = OK. Chaînes
binaires (compteur Python, ASCII + UTF-16LE) : `winlite:` 1 ASCII,
`reg_reads` 1, `PS3BASE_WINLITE` 1, `sessionframes` 3 ASCII + 1 UTF16LE,
`GOWA_FRAMES_HIST` 1 + 1, `sessionframes armed` 2. `xbox-hist-verify
--counters 'winlite:,PS3BASE_WINLITE'` : **ARMABLE** (exit 0).

## Ce que la session prouve

Critère levier : **Δdraw ≤ −0,3 ms (IC95 < 0)** en ABBA `frames-hist`
(même build, `PS3BASE_WINLITE=0/1`), sur les `drawprof2`
`before mirror` par draw. **Pixel identique obligatoire** : le motif a
déjà magentaïsé en 0.8.207 (relevé déplacé sans remplir les unités sans
données) — c'est le risque n°1 ; tout écart pixel = rejet quel que soit
le gain. **Abandon si gain < 0,1 ms.** Preuve mécanisme préalable :
`reg_reads/units` passe de ~2,0 (OFF) à ~1,0 (ON) dans `winlite:` ;
si le ratio ne baisse pas, le lot est inopérant et le verdict tombe sans
analyse Δ. Histogramme (bras `--probe frames-hist`) : images à 3 vblanks
(33,4–50 ms) et ≥4 vb en baisse, gap p50/p90/p95/p99/max, p99.9 sur
`frames.bin` GFRM1 + `frametimeline-summary.txt` (`hist_*` 5 buckets).

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, fenêtre
effective divergente > 10 %, build-id mismatch, `winlite:` absent ou
n=0, `DEVICE LOST`/crash (restaurer la prod), écart pixel (magenta 0.8.207
= rejet immédiat, revenir à `PS3BASE_WINLITE=0` sur ce même build).

Gain estimé à la conception : 0,3–0,9 ms/image sur ~1 074 draws
(`UNEXPLORED-RECORD.md` `cb671bef`), à trancher par la session ABBA.
