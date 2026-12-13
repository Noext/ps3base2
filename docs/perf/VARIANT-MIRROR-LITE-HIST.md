# VARIANT-MIRROR-LITE-HIST — mirror-lite wgpu + histogramme portable (build only, aucun run)

Branche `perf/mirror-lite-hist` depuis `76ae9448` (= `c36ba73b`), commit
`bdc566d7` : port du chemin wgpu `mirror-lite` de `5a750c03` (+ correctifs
audit `c231b12e` : memo bind-group par génération anti-UAF, garde
`be_overflow` → `bind_for` rend `false`, raccourci dummy gardé
`texture_offset==0` ; `e732ac37` : bindings uniformes à taille exacte,
`g_undef_window_bytes`) sur la base, chaque lot derrière son switch
`PS3BASE_MIRROR_LITE*` (défaut allumé si unset, lu paresseusement au premier
draw via `ml_*_cached()`) avec repli historique exact quand le switch est à
`0` : `_BGKEY` (clé `BgKey` fixe 49 + `unordered_map` + memo au lieu de
`std::string`/`std::map`), `_BE` (`be_buf[44]`/`dyn[4]` fixes), `_STAGEU`
(`StageU` manuel sans zero-fill + `stageu_write`/`stageu_flush` double voie,
binding = `size` copié), `_PROBES` (sondes gatées `mirror_probes_on`),
`_DUMMY` (`dummy_view` O(1) + raccourci unités non lues gardé), `_CLOCKS`
(horloges diag gatées), `_MISC` (`vhighest` par `__builtin_clz`,
`const_fill` thread-local, code mort UniCache sauté), `_COUNTERS` (ligne
`mirrorlite:`). Aucun changement de draw ni d'ordre : chaque allègement est
vérifié/documenté « image identique » (mêmes flips, mêmes draws, mêmes
bindings ; `undef_window_bytes==0` exigé pour `StageU` à taille exacte).
Kill-switch global `PS3BASE_MIRROR_LITE=0` = historique exact `76ae9448`.

Histogramme portable repris de `f6d69900`/`perf/timeres-hist` : timer dans
`stageu_flush` (les deux voies vector + lite couvertes par `StageuTimer`),
`submit_begin()`/`submit_end()` encadrant le submit final de `present_frame`
(`ring_note_submit()` conservé), hooks `rsx_renderer`/`lv2/rsx`, sentinelle
`LocalState\sessionframes` seule dans `uwp_entry` (`GOWA_SESSION`/
`GOWA_FRAMES_HIST` + alias `GOWA_FRAMETIMELINE` historique,
`GOWA_SLOW_FRAME_MS=0`, `GOWA_CRITPATH=0`), sorties `session/frames.bin`
(GFRM1), `frametimeline.csv`, `frametimeline-summary.txt` inchangées.
Fichiers hist : `runtime/include/runtime/frametimeline.h`,
`runtime/src/frametimeline.cpp` (globbés par `CMakeLists.txt:157`).

Motif (`MIRROR-COST.md`, `MIRROR-IN-LOGS.md`) : le mirror médian vaut
14,3 µs/draw = 15,3 ms/img = 82 % du `record` Xbox ; le banc Harbor mesure
le port à 16,55 → 8,4–9,2 µs/draw (`skipped=0`, audits `audit-uaf`/
`audit-stageu` OK). Ce combiné fournit le bras B `--probe frames-hist` du
levier mirror sur la base qui boote, avec compteurs
`mirrorlite: us_per_draw p50=… candidates=… hash_hits=…` (fenêtre 5000
draws) pour prouver le mécanisme dans la même session que le verdict.

## Artefact déposé

`_candidates/gta/mirror-lite-hist-0452.dll` (63 610 368 o, md5
`e9844786ee6b70f277859a64b62103d0`, relu en flux NAS = bac) +
`mirror-lite-hist-0452.json` (md5/taille relus en flux, conformes).
Build-id `mirror-lite-hist-0452` (21 car., lu à l'ancre exacte),
`PS3BASE_BUILD_ID=mirror-lite-hist-0452`.

Bac neuf `gta-mirror-lite-hist-0403` (`sbx_a6z6a2gkkr`, `default` r730 —
le `xlarge` échouait sur la mesure NAS du guichet Harbor), source clonée
GitHub `origin` public `perf/mirror-lite-hist` @`bdc566d7` (code amené par
`git push` direct — aucun bundle/archive >50 Mo sur noext), recette
corrigée POSIX (toolchain explicite md5 `8374f61c…`, `poll_wait.h`
build-local md5 `d213cbd5…` copié dans `runtime/include/runtime/`,
`out-gta` + wgpu repris du bac `gta-timeres-hist-0205` via liens signés
` sandbox_repo_serve`/`sandbox_fetch`, md5 wgpu `f4c6a94c…` vérifié),
cibles explicites `PS3BASE_GENERATED_DIR=out-gta/ppu`,
`GOWA_SPU_GENERATED_DIR=out-gta/spu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/spu_native`, cible unique
`ps3base_uwp`, `RelWithDebInfo`, `EXPORT_GATE=OFF` (défaut),
`PS3BASE_BUILD_UWP_DLL=ON`, `-j4` (quota bac `default`), strip.
Note strip : `x86_64-w64-mingw32-strip --strip-all` sur cette DLL n'a
touché que 3 octets d'en-tête COFF (`cmp -l` : 3 lignes, table de symboles
déjà vide des deux côtés) — le md5 déposé `e9844786…` est celui du fichier
fonctionnellement strippé ; le témoin `timeres-hist-0205` porte la même
propriété.

Préflight `--profile gta` : `VERDICT: OK` (12 DLL importées == référence,
`KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`, build-id exact à
l'ancre, delta PE = 0) — relu le 2026-12-13 sur le bac
(`dll-preflight.py` md5 `feec3a5c…`, rc=0). Chaînes ASCII+UTF16LE :
`mirrorlite:` 1 ASCII, `sessionframes` 3 ASCII (+1 UTF16LE),
`GOWA_FRAMES_HIST` 3 ASCII (+1 UTF16LE), `PS3BASE_MIRROR_LITE` présent,
build-id `mirror-lite-hist-0452` 1 ASCII.

## Commande de session (dry-run d'abord, ne pas lancer ici)

Bras A de référence : `frames-hist-2332`, md5
`fbb1c43f067fded4ce823aa051a0584a`, taille 63591936 (relu en flux NAS,
conforme). Session `--probe frames-hist` en ABBA (`BUDGET=960`, sinon
`BA`/`BUDGET=480`) — commande complète dans
`docs/perf/MIRROR-LITE-SESSION.md` / `docs/perf/MIRROR-LITE-LAUNCH.md`
(lancement détaché uniquement via `xbox-session-detached.sh`, fenêtre
`ly-@0.20:25`, garde de charge `CHARGE_BAND=999` ±10 %) :

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=e9844786ee6b70f277859a64b62103d0 B_SIZE=63610368 EXPECT_B_ID=mirror-lite-hist-0452 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag mirror-lite ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/mirror-lite-hist-0452.dll' mirror-lite-hist-0452
```

## Critères de preuve sur Xbox

- `% ≥3 vb` et `% ≥4 vb` (poolés par bras, IC95 Newcombe ; amélioration si
  IC95 < 0), seuil σ 6,8 pts à charge fixée — verdict à charge
  appariée/ajustée (`xbox-vb-dist.py --match-draws 10`,
  `xbox-load-adjusted.py`), jamais brut ; cohérence
  `|%(A1)−%(A2)| > 5 pts` → session instable, verdict invalide.
- `Δ draw ms` (`xbox-record-delta.py` ; mécanisme `Δdraw ≤ −1 ms`, IC90
  excluant 0) et `Δ µs/draw` (`xbox-ms-per-draw.py`, attendu ≈ −8,15).
- **Preuve pixel/readback obligatoire** : captures t0/t30/t60 par bras +
  `xbox-capture-diff.py`, aucune différence visuelle tolérée ;
  `DEVICE_LOST`=0 sur les 4 manches ; restauration `c36ba73b` prouvée.
- Rappel : le levier ne réduit **pas** le nombre de draws, seulement le
  coût par draw — le jalon **≤5 % de `≥3 vb` n'est pas garanti** même
  avec ~8,5 ms gagnés ; le verdict tranchera sur le `Δ ≥3 vb` poolé.
- Invalideurs : sans `frames.bin` ou `hist_source=log-averaged` → manche
  invalide ; classes de régime (`draws/image` tardif ≥20 s) différentes
  entre A et B → session invalide ; manche hors bande de charge rejetée.

## Kill-switches / repli

`PS3BASE_MIRROR_LITE=0` = historique exact `76ae9448`. Par lot (bras B
uniquement, A sans ces variables) : `_BGKEY=0` (clé string + `std::map`),
`_BE=0` (vecteur `be` historique), `_STAGEU=0` (vector + resize historique),
`_PROBES=0` (sondes actives comme `76ae9448`), `_DUMMY=0`,
`_CLOCKS=0`, `_MISC=0`, `_COUNTERS=0`. Histogramme seul : sentinelle
`LocalState\sessionframes` absente = inerte (1 branche/hook).

## Risque

Équivalence image documentée par lot (aucun changement de draw/bindings).
Hors du port, seul écart de recette : `poll_wait.h` build-local copié dans
l'arbre du bac (absent de git sur `76ae9448`, voir `build2.log`) — aucun
changement de comportement, header de la recette témoin. Aucun run, aucune
console pour cette variante.
