# VARIANT-VSLOTS2-HIST — vslots2 + histogramme portable (build only, aucun run)

Branche `perf/vslots2-hist` depuis `perf/vslots2` (`077c3352` docs sur
`e04b696b` sur `76ae9448` = `c36ba73b`), commit `74bc1ab7` (patch
histogramme portable, sentinelle seule, inerte quand désarmé ;
`docs/perf/hist-portable.patch` 59 666 o versionné). Le levier
`vslots2` est inchangé : attributs vertex entrelacés en 1 buffer par
draw (`e04b696b`, 1 fichier `runtime/src/gpu/wgpu_backend.cpp`
186+/16−, zéro `lv2/`), kill-switch `PS3BASE_VSLOTS=0` (chemin
historique exact des deux côtés, aussi désactivé sous
`PS3BASE_WGPU_ALIAS_SLOT` / `PS3BASE_WGPU_CONST_ATTR`), compteurs
`vslots2:` conservés dans le bloc périodique `bind_for` (fenêtre
5000 draws). L'histogramme ajoute les hooks `frametimeline`
(`stageu_flush` + submit frame, `ring_note_submit()` conservé après),
sentinelle `LocalState\sessionframes` (`GOWA_SESSION=1`,
`GOWA_FRAMES_HIST=1` + alias `GOWA_FRAMETIMELINE=1`,
`GOWA_SLOW_FRAME_MS=0`), sorties `session/frames.bin` (GFRM1),
`frametimeline.csv`, `frametimeline-summary.txt` (5 buckets
demi-ouverts + p50/p90/p95/p99/max) — inerte quand désarmé (1
branche/hook, 0 `now_ns()`, 0 ligne/fichier/allocation).

Motif (même que `timeres-hist-0205` / `nopace-hist`) : l'artefact
existant `vslots2-2156.dll` (md5 `aaa60b32…`, 63 578 624 o) ne porte
pas `sessionframes` (0 hit) → aucune session `--probe` appariable, pas
de p99.9, alors que le superviseur l'exige. Ce combiné fournit le bras
B `--probe frames-hist` du levier vslots2.

## Artefact déposé

`_candidates/gta/vslots2-hist-0334.dll` (63 595 008 o, md5
`d9cc4881f063712fde6fd7942fee2634`, relu en flux NAS = bac) +
`vslots2-hist-0334.json` (md5 `e4e18737cff80ad801a2debb3a06e8f6`,
5 549 o, md5/taille relus en flux, conformes). Build-id
`vslots2-hist-0334`, `PS3BASE_BUILD_ID=vslots2-hist-0334`.

Bac neuf `gta-vslots2-hist-0322` (`sbx_yrdres46zo`, xlarge, source
clonée GitHub `origin` public `perf/vslots2-hist` @ `74bc1ab7`, code
amené par `git push` direct — aucun bundle/archive >50 Mo sur noext),
recette corrigée POSIX (toolchain explicite md5 `8374f61c…`,
`poll_wait.h` build-local md5 `d213cbd5…`, `out-gta` + wgpu repris du
bac `gta-fifospin-hist-0209`, md5 archives `52a00fa9…` / `49529c48…`,
md5 wgpu `f4c6a94c…` vérifié), cible unique `ps3base_uwp`,
`RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip.

Preflight `--profile gta` : `VERDICT: OK` (12 DLL importées ==
référence, `KERNEL32=77`, `libwinpthread-1.dll` présente, `WINMM=1`,
exports 6/6, `wgpu_native=51`, build-id exact à l'ancre, delta PE = 0,
toolchain `14-posix`). Chaînes binaires (ASCII + UTF-16LE) :
`vslots2:` (1 ASCII), `PS3BASE_VSLOTS` (1 ASCII), `sessionframes`
(3 ASCII + 1 UTF16LE), `GOWA_FRAMES_HIST` (3 ASCII + 1 UTF16LE),
`sessionframes armed` (2 ASCII), build-id `vslots2-hist-0334`
(1 ASCII). Le pré-contrôle binaire `--probe frames-hist` accepte donc
ce bras B.

## Ce que la session prouve

Critère levier (compteur propre, ligne `vslots2:` du bloc périodique
`bind_for`, fenêtre 5000 draws ; aucun parseur `vslots2:` dans
`xbox-mechanism.py` au 2026-12-13) : appels/draw en baisse vs
historique déclaré, `sauves` > 0 croissant en scène, `padding evite`
> 0. Critère draw/record : **Δ draw ms** via
`scripts/xbox-record-delta.py` (GFRM1 `draw`@2, IC95 bootstrap blocs,
critère levier RECORD-PLAN : IC95 exclut 0 et ≥ 1 ms/img) et
décomposition coût/nombre via `scripts/xbox-drawcost.py` (`us/draw` +
draws/image ; borne vslots2 ≈ 1,47 ms/img, `DRAW-COST-PER-IMAGE.md`).
Critère histogramme (bras A `frames-hist-2332` officiel, apparié via
`--probe frames-hist`) : images à **3 vblanks** et **≥4 vb** via
`scripts/xbox-vb-dist.py` source `gap` **estimé** (`round(gap/16,6667)`,
26 % d'images mal classées vs tick exact — ni GVBS1 ni `framebudget
vb=` sur cette pile, étiqueté « estimé », biais identique des deux
bras) : `% ≥3 vb` et `% ≥4 vb` avec IC95 de Newcombe (B−A) < 0 =
amélioration ; référence marche ≥3 vb 56,0 % [53,2 ; 58,8], ≥4 vb
26,8 % [24,4 ; 29,4] (n = 1 187/bras, `VB-THRESHOLDS.md` ; seuil de
détection ≈ 4 pts à n ≈ 1 200/bras). Aussi : **gap** p50/p90/p95/p99/max,
**spikes/min**, **p99.9** (et max) sur `frames.bin` GFRM1 +
`frametimeline-summary.txt` (`hist_*` 5 buckets).

**Preuve pixel (classe fidélité `vslots2` = c, `FIDELITY-MATRIX.md` :
P2 avant A/B, rejet sur tout écart)** : readback scène figée
bit-identique (`ps3base_uwp_read_frame` / `PS3BASE_HASH_FRAMES`) +
captures t0/t30/t60 comparées A/B (moyenne RGB, % pixels non noirs,
PSNR/MAE, % pixels différents) **avant** tout verdict fps. Le levier
touche le layout vertex (mauvais VB/offset = rendu faux
silencieusement) ; un mauvais layout d'attribut se voit immédiatement
dans le readback. Rendu identique attendu : mêmes attributs, même
ordre, mêmes `shaderLocation` réelles (0,3,8…).

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, fenêtre
effective divergente > 10 %, build-id mismatch, `vslots2:` absent ou
`sauves` = 0 en scène, écart pixel ≠ 0 (P2), `DEVICE LOST`/crash
(restaurer `c36ba73b` avant relance). Kill-switch sonde/levier :
`PS3BASE_VSLOTS=0` (chemin historique octet pour octet, sans rebuild).

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=d9cc4881f063712fde6fd7942fee2634 \
B_SIZE=63595008 \
EXPECT_B_ID=vslots2-hist-0334 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/vslots2-hist-0334.dll'
```

Même commande avec `--dry-run` d'abord (pré-contrôles seuls), puis sans
`--dry-run`. Budget BA par défaut 480 s (2 manches, une session, format
mécanisme, sans ABBA ni `--require-aa`). Restauration `c36ba73b` après
chaque manche prouvée par md5 en flux (exit 3 = restauration non prouvée
⇒ arrêt).

**Rendu identique par construction côté sonde** : runtime seulement,
jamais le rendu (mêmes flips, mêmes draws) — les hooks histogramme sont
no-op désarmés (1 branche/hook, 0 `now_ns()`, 0 ligne/fichier/
allocation). Le levier vslots2, lui, restructure les buffers vertex
(same attributes, same order, same real locations) ; la preuve P2
readback+captures tranche avant tout verdict fps.
