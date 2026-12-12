# VARIANT frames-hist — histogramme par image corrigé

> Correctif de mesure, aucun levier de performance. Build `frames-hist-2155`
> (md5 `95c30d24be91d190ac6776d48f3ab249`, 63 591 936 o), NAS
> `_candidates/gta/frames-hist-2155.dll/.json`, commit DLL `6f405d1b`
> (branche `perf/sessionframes`, base `76ae9448`=`c36ba73b` via `08d3889e`),
> scripts `91f3470d` (branche `perf-draws`). Aucun run console pour ce
> correctif : preuve par test synthétique sans console (ci-dessous).

## Le bug (A/A 12/12 22:28)

Session A/A à code identique : `hist_lt33_4=0`, `hist_33_4_50=23`,
`hist_ge50=0`, `hist_total=23`, alors que la manche comptait ~1 300 flips et
`max_frame_ms=113/165`. L'histogramme était **faux**, pas seulement bruité.

Cause racine, vérifiée dans le code et sur `gowa-runF.log` local
(24 lignes `rsx: flip`, 1 380 flips réels, 23 intervalles) :
`lv2/rsx.cpp` `flip_done` ne logge `rsx: flip` que **tous les 60 flips**
(`flips % 60 == 1`). Les scripts d'extraction construisaient les intervalles
`(t1-t0)/(c1-c0)` entre ces lignes : chaque intervalle est une **moyenne sur
~60 flips**, donc `hist_total` ≈ flips/60 (23 pour ~1 300) et les pics sont
lissés (un spike de 165 ms noyé dans 60 flips donne ~35 ms → `ge50=0` alors
que le champ `worst` par flip, lui, voit le pic). Le bug est dans
l'extraction, pas (seulement) dans la DLL.

## La correction — ligne exacte à lire

**Dans `precreate-extract.txt` de chaque manche** (écrit par
`extract_precreate` dans `xbox-fair-ab-session.sh` /
`xbox-precreate-ab-session.sh`), la ligne à lire est :

```
hist_lt16_7=<n> hist_16_7_33_4=<n> hist_33_4_50=<n> hist_50_66_7=<n> hist_ge66_7=<n> hist_total=<n>
hist_lt33_4=<n> hist_33_4_50=<n> hist_ge50=<n> hist_total=<n>
hist_source=frames.bin
max_frame_ms=<x.x>
```

- Buckets **demi-ouverts** `[lo,hi)` : `<16,7 / [16,7,33,4) / [33,4,50) /
  [50,66,7) / ≥66,7` ms.
- Source : **`frames.bin`** de la sonde sessionframes (GFRM1, 1 enregistrement
  par `present`, champ `gap` = present-à-present ms, champ `t` = uptime même
  horloge que les horodatages du log), filtré sur la fenêtre de marche
  `ly-`+5,20 → +62,20 s. La première image après le début de fenêtre porte un
  gap mesuré depuis avant la fenêtre : ±1 bord toléré.
- La 2e ligne est le **legacy dérivé des mêmes gaps** (`lt33=b0+b1`,
  `ge50=b3+b4`) pour les lecteurs anciens ; elle n'est plus calculée depuis
  les lignes de log.
- Sans `frames.bin` exploitable : `hist_source=log-averaged(INTERDIT comme
  preuve)` et totaux à 0 — les verdicts doivent **refuser** l'histogramme,
  pas le moyenner.

**Dans la DLL** (`build frames-hist-2155`, `frametimeline.cpp`
`write_summary()`), `session/frametimeline-summary.txt` émet la même forme :

```
frames=<n> hist_lt16_7=<n> (<pct>%) hist_16_7_33_4=<n> (...) hist_33_4_50=<n> (...) hist_50_66_7=<n> (...) hist_ge66_7=<n> (...) hist_total=<n>
gap<33.4ms=<n> (...) 33.4-50ms=<n> (...) >=50ms=<n> (...)
gap_ms p50=... p90=... p95=... p99=... max=...
```

Armement : sentinelle vide `LocalState\sessionframes` (posée par les scripts
quand `GOWA_FRAMES_HIST=1`, avant lancement ; sinon comportement inchangé)
→ `GOWA_SESSION_DIR=<LocalState>\session`, `GOWA_FRAMETIMELINE=1`,
`GOWA_SLOW_FRAME_MS=0`, `GOWA_CRITPATH=0`. Relue après la marche depuis
`LocalState\session\frames.bin` (`get_session_file`, chemin portail
`\LocalState\session`, modèle `xbox-frametimeline-session.sh`).

## Cohérence prouvée (sans console)

1. **DLL** : `g_gaps` reçoit une entrée par frame émise (`gap_ns>0` dans
   `emit_pending`, première frame exclue) ; les 5 buckets partitionnent
   `[0,∞)` en demi-ouverts, donc `somme(buckets) == frames == hist_total`
   par construction, et `max` vient du même vecteur trié :
   `max ≥ 66,7 ssi hist_ge66_7>0` (idem aux autres bornes). Plus aucun
   chemin par moyennes 1/60.
2. **Scripts, test synthétique** (faux `frames.bin` GFRM1 + faux
   `ps3base.log`, fenêtre `ly-` 10,0 → +5,20/+62,20) : 11 enregistrements en
   fenêtre de gaps connus → `hist_* = [2,3,2,3,1]`, `hist_total=11` =
   nombre de flips de la fenêtre, `max_frame_ms=120.0` cohérent avec
   `hist_ge66_7=1`, legacy `[5,2,4]` cohérent. `frames.bin` corrompu →
   totaux 0 + `hist_source=log-averaged(INTERDIT comme preuve)`.
3. **Outils** : `tools/frames_report.py` (buckets 5 + legacy dérivés,
   l'ancien `le_33_4` en `<=33,4` inclusif faussait la somme),
   `tools/frametimeline_report.py` (5 buckets + legacy, markdown aligné),
   `scripts/xbox-session-verdict.sh` (`hist_from_frames` 5+legacy avec
   repli anciens rapports), tableau `/root/Dev/ps3/moteur/scripts/
   xbox-session-table.py` (`RE_HIST5`, source tracée, fallback log marqué
   `log-averaged INTERDIT`). Tests : `test_frames_report.py` et
   `test_frametimeline_report.py` verts (rc 0), `bash -n` OK sur les trois
   scripts, `py_compile` OK.

> Note float32 : les gaps `frames.bin` sont stockés en float32
> (`16.7` → `16.70000076…` ≥ borne) ; les bornes DLL sont en ns entiers.
> L'écart d'un enregistrement à la borne exacte est sans effet sur les
> verdicts (tolérance ±1 bord déjà prévue).

## Build (bac neuf, recette témoin)

Bac Harbor **neuf** `frames-hist-build` (`sbx_rq4idrrby6`, xlarge, POSIX),
clone `git` de `perf/sessionframes` @`6f405d1b` (aucun bundle/archive sur
noext ; `out-gta` et `wgpu-native` transférés bac-à-bac par lien signé
`witness-posix` → bac neuf, construits dans les bacs). Recette identique à
`frames-timeline-2050` : GCC 14-posix explicite
(`cmake/toolchain-posix.cmake` recopiée du témoin), `RelWithDebInfo`,
`PS3BASE_BUILD_UWP_DLL=ON`, `PS3BASE_EXPORT_GATE=OFF`,
`PS3BASE_UWP_PROFILE=gta`, `PS3BASE_UWP_TITLE_ID=BLES02219`,
`GENERATED_DIR=out-gta/ppu`, `SPU_NATIVE_GEN_DIR=out-gta/gen/spu`,
`WGPU_DIR=third_party/wgpu-native`, cible `ps3base_uwp` seule (les tests
hôte `mmapper_conformance` échouent sous mingw, hors DLL),
`x86_64-w64-mingw32-strip --strip-all`, `PS3BASE_BUILD_ID=frames-hist-2155`.

- `runtime/include/runtime/poll_wait.h` (md5 `d213cbd5…`, 1415 o) absent de
  l'arbre git `76ae9448`/`08d3889e` alors que `rsx_renderer.cpp` l'inclut
  (cf. commits `6964773e`/`47f1ec96`) : copié du bac témoin par lien signé —
  c'est le même fichier que l'ancien build utilisait via sa copie de source.
- **Préflight** `dll-preflight.py --profile gta` : `VERDICT OK` (rc 0),
  12 DLL, `KERNEL32=77`, `libwinpthread-1=11`, `wgpu_native=51`, exports 6/6,
  `.text 0x39e1800` identique à `frames-timeline-2050`, delta PE=0,
  build id `frames-hist-2155` présent. Taille 63 591 936 o = témoin.
- **Dépôt** : depuis le bac, `smbclient put` en flux vers
  `_candidates/gta/frames-hist-2155.dll/.json` ; relecture `ls` (tailles) +
  md5 relu en flux `95c30d24be91d190ac6776d48f3ab249` **identique** au md5
  local. (Le garde-fou `>300000000` de `candidate-put.sh` vise une autre
  famille de DLL ; ici dépôt direct en flux dans le bac, comme le témoin.)

## Ce qu'on doit voir en session

Avec `GOWA_FRAMES_HIST=1` sur `xbox-fair-ab-session.sh` (ou precreate) :
`sessionframes armed` dans le log, `frames.bin` relu depuis
`LocalState\session`, et dans `precreate-extract.txt` de chaque manche la
ligne `hist_*` ci-dessus avec `hist_source=frames.bin`,
`hist_total` ≈ flips de la fenêtre (centaines/~1 300, pas 23), somme des
5 buckets = `hist_total`, et `max_frame_ms ≥ 66,7` ssi `hist_ge66_7>0`.
Tout verdict fondé sur un histogramme `log-averaged` est à refuser.
