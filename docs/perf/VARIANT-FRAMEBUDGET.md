# Variante sonde — framebudget (`perf/framebudget`)

Base `76ae9448` (= `c36ba73b`) seule. **Sonde mesure seule : aucun levier,
aucun changement de comportement ni de rendu. Aucun run.**

Motivation : `slowdraw` (par draw) et `vblanksync` (attente par flip)
existent, mais aucune ligne ne relie les deux **par frame**. Cette sonde
journalise, pour chaque frame, la composition exacte qui explique le
franchissement de la falaise de 26,5 ms.

## Ligne par frame

Émise en sortie de `wgpu::present_frame()` (une ligne par frame présentée) :

```
framebudget: f=… draws=… draw_ms=… top1_ms=… top5_ms=… submit_ms=… wait_ms=… vb=… total_ms=…
```

| champ | unité | sens |
|---|---|---|
| `f` | — | compteur de frames de la sonde (0, 1, 2…), ordre d'émission |
| `draws` | — | draws comptés dans l'intervalle (draws dont le coût est dans `draw_ms`) |
| `draw_ms` | ms (3 déc.) | somme des durées CPU `wgpu::draw()` de la frame (2 lectures `steady_clock` par draw, même horloge que slowdraw) |
| `top1_ms` | ms | plus gros draw de la frame |
| `top5_ms` | ms | somme des 5 plus gros draws de la frame |
| `submit_ms` | ms | durée du `wgpuQueueSubmit` final de `present_frame` (0 si aucun encodeur/submit) |
| `wait_ms` | ms | résidu = `total − draw − submit`, borné ≥ 0 : temps hors draw/submit dans l'intervalle present→present, dont l'attente du tick vblank/flip (thread FIFO bloqué sur `pending_flip`) |
| `vb` | ticks | delta du compteur vblank `lv2::rsx_vblank_seq()` depuis le present précédent |
| `total_ms` | ms | intervalle present→present |

Lecture directe imposée par le cahier des charges : « cette frame a
dépassé parce que N draws totalisent X ms, dont un draw de Y ms »
(`draws=N`, `draw_ms=X`, `top1_ms=Y`, dans `total_ms`).

## Résumé par fenêtre de 60 frames

```
framebudget-win: frames=60 over265=… over334=… over50=… over265_part draw=…% wait=…% submit=…% (moyennes sur les frames >26,5 ms)
```

Seuils en µs exacts sur `total_ms` : `>26500`, `>33400`, `>50000`.
Les parts sont les **moyennes sur les frames > 26,5 ms de la fenêtre**
(agrégats `Σdraw / Σtotal`, `Σwait / Σtotal`, submit = reste) ; à 0 frame
en dépassement elles valent `0,0 %`.

## Implémentation (2 fichiers)

- `runtime/src/gpu/wgpu_backend.cpp` (+110) :
  - `FrameBudgetDrawGuard` RAII en tête de `wgpu::draw(const DrawInputs&)`
    (couvre les `return` précoces, comme slowdraw) : 2 lectures
    `steady_clock` par draw, accumulation `draws`/`draw_ms`/`top1`/`top5`
    de la fenêtre courante.
  - `FrameBudgetPresentGuard` RAII en tête de `present_frame()` :
    mesure l'intervalle present→present, lit et remet à zéro les
    accumulateurs de draws, calcule `wait_ms`/`vb`, journalise la ligne
    et le résumé de fenêtre. Le submit final est chronométré sur place
    (`note_submit`) au seul point appelé.
  - Déclaration `lv2::rsx_vblank_seq()`.
- `runtime/src/lv2/rsx.cpp` (+8) : compteur atomique neuf
  `RsxState::vb_seq` incrémenté en tête du corps de boucle de
  `vblank_thread()` (juste après `host::sleep_until_ns`, avant tout
  traitement du tick) + accesseur `rsx_vblank_seq()`. Aucun effet sur
  cadence, attente ni sur les compteurs existants (`flips`, sonde
  intervalles).

Fenêtre = intervalle entre deux `present_frame` (le garde present
remet les accumulateurs à zéro). `g_frame_no` n'est **pas** utilisé comme
borne : il n'avance que toutes les ~3 s (bloc presentprof de
`present_frame`), ce qui aurait perdu des draws.

Kill-switch : `PS3BASE_FRAMEBUDGET=0` désactive les lectures d'horloge
(reste une branche par draw/present ; lecture d'env paresseuse au premier
draw, comme slowdraw/`ledger_probe_on`, donc poseable après chargement
DLL). Comportement = base `76ae9448`.

## Coût de la sonde

- **2 lectures `steady_clock::now()` par draw** (~1 000 draws/trame,
  ~25 trames/s ⇒ ~50 000 paires/s) : c'est le coût déjà présent dans
  slowdraw, **réutilisé tel quel** (même horloge, même garde RAII) ; on
  n'ajoute que l'accumulation bornée (somme, compteur, top1, insertion
  top-5) et 2 lectures par frame (present + submit). Ordre de grandeur
  attendu : < 2 % du coût moyen d'un draw (~15 µs/draw, `DRAW-COST.md`) ;
  à vérifier en A/B si la session le permet.
- 1 ligne `LOG_INFO` par frame (~25/s) + 1 ligne par fenêtre de 60
  (~0,4/s) : négligeable.
- En `lv2/rsx.cpp` : 1 `fetch_add` atomique par tick vblank (~60/s) et
  1 branche. Négligeable.
- Aucun effet de bord GPU : les gardes ne lisent que des compteurs et
  des horloges ; ni l'ordre ni le contenu des appels wgpu ne changent.

## Champs à extraire (session)

Depuis `session/ps3base.log`, lignes `framebudget:` / `framebudget-win:` :

| champ | extraction |
|---|---|
| `f`, `draws`, `draw_ms`, `top1_ms`, `top5_ms`, `submit_ms`, `wait_ms`, `vb`, `total_ms` | `framebudget: f=…` |
| `over265`, `over334`, `over50`, parts draw/wait/submit | `framebudget-win:` |

Extracteur livré : `tools/framebudget_report.py <session/ps3base.log>`
(ou `--json`). Il vérifie en plus la couverture
`draw+submit+wait == total` (aux arrondis d'affichage près) et
`top1 <= top5 <= draw`.

## Attendu / risque

Attendu en session : pour chaque frame > 26,5 ms, trancher entre
(a) régime draw (beaucoup de draws, `draw_ms` élevé, `top1` modeste),
(b) draw extrême (`top1_ms` ≈ `draw_ms`), (c) attente (`wait_ms` dominant,
`vb ≥ 2`), (d) submit (`submit_ms` dominant) — et corréler au résumé de
fenêtre (part moyenne draw vs wait dans les frames en dépassement).

Risque : uniquement le coût d'horloge ci-dessus, qui gonfle `draw_ms` de
la même façon pour tous les draws ; aucun risque de rendu. Contrôle :
`PS3BASE_FRAMEBUDGET=0` = comportement de la base.

## Build / dépôt

Artefact livré : `_candidates/gta/framebudget-0014.dll` (64 438 272 o,
md5 `3f1aaa07d1573496eae1a34c2c133093` relu en flux NAS = bac = JSON) +
`.json` compagnon. Branche `perf/framebudget`, commit `ce2ed447` sur
`76ae9448` (4 fichiers : 2 sources, cette fiche, extracteur).

Build bac **neuf** `gta-framebudget-0014` (`sbx_lfteufyi2m`, xlarge),
source clonée GitHub `perf/framebudget`, recette corrigée :
toolchain posix explicite (`cmake/toolchain-posix.cmake` md5
`8374f61c…`, copie du témoin — le clone GitHub ne le contient pas),
`poll_wait.h` build-local md5 `d213cbd5…`, `out-gta` + wgpu repris du
bac témoin `witness-posix` par lien Harbor signé (md5 vérifiés),
`PS3BASE_BUILD_UWP_DLL=ON`, `PS3BASE_EXPORT_GATE=OFF`, `-j8`,
`PS3BASE_BUILD_ID=framebudget-0014`, `strip --strip-all`.

Préflight `--profile gta` (`/root/Dev/ps3/dll-preflight.py`) :
**VERDICT OK** (delta PE=0, `ps3base_uwp_main` exporté, 6/6 exports,
12 DLL importées == référence, `libwinpthread-1.dll` présente,
**KERNEL32=77**, wgpu 51, modèle posix, build-id `framebudget-0014`
lu à l'ancre exacte). Dépôt NAS par `smbclient` **dans le bac** vers
`_candidates/gta/`, md5 relu en flux.

Aucun run, aucune console.
