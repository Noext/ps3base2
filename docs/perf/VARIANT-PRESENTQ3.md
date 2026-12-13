# VARIANT-PRESENTQ3 — file de présentations profonde (BufferCount 3, Present1(1) inchangé) (BUILD only, aucun run)

Branche `perf/presentq3` (poussée depuis le worktree
`perf/presentmode-hist`), commit `cd7d99db` empilé sur `b18d2183`
(fiche hist) / `d1860322` (hist-portable sentinelle `sessionframes`)
sur `d785c146`+`b2c2b742` (levier presentmode) sur base `76ae9448`
(= `c36ba73b`). Seul jugeable de la stall présentation :
`PRESENT-STALL.md` (médiane `flip_wait` 39,1 ms, wait-dominant, 61 %
des frames lentes exactes).

## Mécanisme

Un seul levier : `PS3BASE_PRESENT_IMAGES=3` (BufferCount 2 → 3),
`Present1(1)` **inchangé** (Fifo, ordre et vblank préservés, ni drop
ni tear). Défaut = `2` = historique exact `76ae9448`.

- Coquille vivante (`panel_dx.cpp`) : `BufferCount = g_pm_buffers`
  (borné [2,4], défaut 2) à la création ; `Present1(g_pm_sync)` avec
  `g_pm_sync=1` par défaut. Correctif `cd7d99db` : le défaut non posé
  de `PS3BASE_PRESENT_MODE` passe Immediate → **Fifo** (`0`/`fifo` =
  historique ; `immediate` explicite seul donne SyncInterval 0).
  Sans ce correctif, `=3` n'aurait mesuré qu'un Immediate déjà
  déviant de l'historique — le critère « seul BufferCount varie »
  serait faux.
- Presenter Vulkan (`presenter.cpp`) : `minImageCount` suit le même
  `PS3BASE_PRESENT_IMAGES` borné [2,4] (défaut `min+1` = 2 = cap
  historique) ; mode Fifo inchangé.
- Backend wgpu (`wgpu_backend.cpp`, inerte sur console — surface
  jamais créée) : même défaut Fifo, Immediate seulement explicite ;
  `desiredMaximumFrameLatency` bornée [2,4] suit l'env.

Kill-switch : `PS3BASE_PRESENT_IMAGES=2` (défaut) = `76ae9448` exact
(BufferCount 2, `Present1(1)`, `minImageCount` historique). Retour
arrière sans rebuild.

## Sonde `presentq:` (ajout `cd7d99db`, par fenêtre, 1×/s)

Ligne par fenêtre portant `images=` et les trois attentes mesurées
aux vrais points d'attente (pas de doublon d'instrumentation
incohérent avec l'existant) :

```
presentq: images=%u present_wait_us p50=%.0f p95=%.0f max=%.0f acquire_wait_us p50=%.0f flip_wait_us p50=%.0f n=%llu
```

- `present_wait_us` p50/p95/max : ring 600 existant autour de
  `Present1` (coquille) et de `wgpuSurfacePresent` (wgpu) — réutilisé
  tel quel, plus la ligne `presentq:` coquille (même fenêtre,
  `images=g_pm_buffers`, acquire/flip = 0 honnête côté coquille).
- `acquire_wait_us` p50 : `presenter.cpp acquire()` autour de
  `vkAcquireNextImageKHR(..., UINT64_MAX, ...)` (dernier mesuré,
  publié par `gpu::presentq_acquire_us()`), armé seulement quand
  l'histogramme est armé.
- `flip_wait_us` p50 : segment `flip_req→flip_done` de la ligne
  frametimeline (le 39,1 ms de `PRESENT-STALL.md`), dans la fenêtre
  `presentq_note()` du thread FIFO.
- `images=` : BufferCount demandé (coquille) / `desiredMaximum-
  FrameLatency` (wgpu) / nombre d'images relu au swapchain
  (presenter). Le dernier non-zéro gagne (côté coquille dépasse
  toujours 0).

**Condition de réfutation inscrite** (à lire en session avant tout
verdict) : si `present_wait_us` p50 ≈ 0 en mode 2 (`images=2`), la
file n'est jamais pleine et l'hypothèse « file profonde » est morte —
`presentq3` n'a rien à gagner, ne pas insister. Inversement
`present_wait_us` p50 ≫ 0 en mode 2 et en baisse en mode 3 =
mécanisme confirmé.

Histogramme portable conservé intact (`d1860322`) : sentinelle
`LocalState\sessionframes` → `GOWA_FRAMES_HIST=1`, `sessionframes
armed` dans `ps3base.log`, `frames.bin` GFRM1 + CSV/summary. Sans
sentinelle : hooks no-op, 0 `now_ns()` de plus (les waits presenter
sont gardés par `frametimeline::armed()`).

## Critères de jugement (session console, aucun run ici)

Protocole : A/B apparié même machine/même minute, bras
`PS3BASE_PRESENT_IMAGES=2` (témoin historique) contre `=3`, sentinelle
`sessionframes` posée des deux côtés, captures t0/t30/t60 sans tear.

Primaire (histogramme par image, `frames.bin`) :

- Δgap apparié **±10 % (IC95 < 0)** : le gap médian (ou la métrique
  appariée retenue par le protocole `--probe frames-hist`) baisse
  d'au moins 10 % avec IC95 strictement négatif ;
- **Δ≥3 vb < 0** : la part des gaps ≥ 3 vblanks (≈ 50 ms) baisse ;
- **Δ≥4 vb ≤ +0,5 pt** : la part ≥ 4 vblanks ne regresse pas de plus
  de 0,5 point.

Secondaire (jamais seul juge) :

- `flip_wait_us` p50 (sonde `presentq:`) en baisse en mode 3 ;
- `acquire_wait_us` p50 inchangé ou en baisse (pas de transfert du
  blocage Present → Acquire : si `flip_wait` baisse mais
  `acquire_wait` monte d'autant, la file a juste déplacé l'attente).

Captures **obligatoires** t0/t30/t60 **sans tear** : Fifo/`Present1(1)`
doit préserver le vblank ; tout tearing visible = rejet, même si les
gaps baissent.

Risque connu, accepté par construction : **+≤1 frame de latence
d'affichage** (image présente une vblank plus loin dans une file plus
profonde). C'est le prix du levier ; il est borné par construction
(BufferCount 3, pas d'accumulation).

## Build livré (bac neuf POSIX, recette corrigée)

Bac Harbor **neuf** `gta-presentq3-0744` (`sbx_lwubtcd6h7`, défaut,
4 cœurs quota), arbre `/workspace/src` cloné **par `git`** depuis
`origin/perf/presentq3` (`cd7d99db`, jamais de bundle) ; `out-gta`
transféré par lien signé Harbor (9,9 Mo, md5
`9de3229f0ae7ebd6b2888a879898760b` relu) ; wgpu-native v29.0.1.1
téléchargé par le bac depuis GitHub (sha256 archive
`d471e361…` = digest publié, `libwgpu_native.dll.a` md5
`8888b82e…`). Toolchain POSIX build-locale non commitée (md5
`8374f61cf2478746facd2f32c396f67d`, GCC 14-posix) + `poll_wait.h`
build-local (md5 `d213cbd5ed18a964b744462d52d482e3`), écrits
directement dans le bac. Recette DLL : `RelWithDebInfo`,
`PS3BASE_BUILD_UWP_DLL=ON`, `PS3BASE_EXPORT_GATE=OFF`,
`PS3BASE_BUILD_ID=presentq3-0744`, `PS3BASE_UWP_PROFILE=gta`,
`PS3BASE_UWP_TITLE_ID=BLES02219`, `PS3BASE_GENERATED_DIR=out-gta/ppu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/gen/spu`,
`GOWA_SPU_GENERATED_DIR=out-gta/spu`, `WGPU_DIR=/workspace/wgpu`,
cible `ps3base_uwp` seule, `-j8`, `x86_64-w64-mingw32-strip
--strip-all`. Coquille reconstruite (levier vivant touché) :
`GROVE_BUILD_ID=presentq3-0744 tools/xbox/build-shell.sh` (clang 19
`--driver-mode=cl`, lld-link, xwin 0.10.0 splat dans le bac + symlinks
de casse `winrt/` pour `Windows.Foundation.Collections.h` etc.).

Artefacts déposés en flux `_candidates/gta/` (md5 relus en flux
NAS = bac = JSON, tailles > 1 Mo = DLL réelle) :

- `presentq3-0744.dll` md5 `21e49c33afd1dd0a1719910e85f28a19`,
  63 597 568 o, sha256
  `3a33b4e1f2e91b2cbb69eb30788611cb7b447b75d3fa0b1dffdb40acf34d517e` ;
- `Grove-presentq3-0744.exe` md5 `ea03ff850ba27d30c6f1fc90549e647c`,
  296 960 o, sha256
  `867e8939915ac226b7455d5007fafa4e2b66acb52b6cc12c0f8f76e7263f198c`.

Préflight `dll-preflight.py --profile gta` **OK** sur la DLL
strippée : 12 DLL == référence, `KERNEL32=77`, `libwinpthread-1=11`,
`wgpu_native=51`, 6 exports, delta PE = 0, build-id `presentq3-0744`
lu à l'ancre exacte. Chaînes binaires revérifiées (DLL + EXE) :
`PS3BASE_PRESENT_IMAGES`, `presentq:`, `sessionframes`,
`GOWA_FRAMES_HIST`, `sessionframes armed`, `presentq3-0744`.

Distinction : `Grove-presentmode-0012.exe` (`fa0ce0c4…`) ne porte ni
le défaut Fifo ni la ligne `presentq:` coquille ; `presentmode-hist-
0157.dll` (`1bc80a05…`) ne porte pas la sonde `presentq:` DLL. Le
couple livrable est le nouveau des deux côtés. Déploiement EXE
soumis à `GROVE-EXE-REF.md` (gta-unif seulement, sauvegarde +
restauration prouvées, cf. `PRESENTMODE-DEPLOY.md`).

Aucun run, aucune console.
