# VARIANT-PIPEPRE — mémo pipeline avant les gardes (build only, aucun run)

Branche `perf/pipepre` depuis `76ae9448` (= `c36ba73b`), commits
`b89560ad` (levier seul) + `9c4327ed` (patch histogramme portable,
`docs/perf/hist-portable.patch` 59 666 o versionné, `git apply` rc=0).
Source poussée sur `origin` par `git push` direct (nouvelle branche),
clonée dans le bac neuf. Motif : `UNEXPLORED-RECORD.md` `cb671bef` #3 —
le mémo de pipeline (`pipe_memo`, `wgpu_backend.cpp:1293` en base) testé
**avant** les deux `g_*_words.count` et le garde `atomic` (`:1247/1252`
en base). Gain estimé ≤ 0,12 ms/image à ~1 074 draws.

## Quoi

`pipeline_for` construit `PipeKey k` avec **exactement le même code**
qu'en `76ae9448` (champs, ordre, canonicalisation `depth_bias_slope`
−0,0 f inchangés), puis teste le mémo **avant** les gardes d'entrée.
Même décision qu'en base, seul l'ordre change :

- **Hit mémo** : sert `g.pipe_memo`, saute les deux `count` (`std::map`
  `g_vs_words`/`g_fs_words`) et le garde `atomic` — 2 count + 1
  `fetch_add` économisés, comptés par hit.
- **Miss mémo** : les deux `count` changent les mots SPIR-V comme en
  base (`:1247-1250`), garde `atomic` inchangé, puis lookup cache
  pipelines et création identiques.
- **Invalidation** : inchangée — `shutdown` raz `g.pipe_memo` au seul
  `pipelines.clear()` (`:5697` en base), test `g.pipe_memo &&`
  conservé. Un mémo périmé après purge ne peut jamais être servi.
- **Mots SPIR-V** : cachés seulement sur miss mémo (et cache
  pipelines). Un hit implique un couple déjà créé dont l'appel
  créateur a caché les mots ; `precreate_planned` (qui ne s'exécute
  que depuis `pipeline_for`) les retrouvera comme en base.

Kill-switch `PS3BASE_PIPEPRE=0` = `76ae9448` exact (aucun hit compté,
chemin base octet pour octet, compteurs `pipepre:` à 0/0/0).

> **Avertissement** : si `atomics_saved` est **nul**, le levier ne
> s'exerce pas — le mémo n'est jamais servi (draws consécutifs à clés
> différentes) et le gain est nul par construction. Lire
> `pipepre: memo_hits/memo_misses/atomics_saved` avant tout Δgap :
> `atomics_saved == 0` ⇒ clos, aucun run de plus à payer.

## Artefact déposé

`_candidates/gta/pipepre-0820.dll` (63 592 960 o, md5
`20c718081f67d9d4fb2571c6db98f6c5`, relu en flux NAS = bac = JSON) +
`pipepre-0820.json` (md5 relu en flux, conforme). Build-id
`pipepre-0820`, `PS3BASE_BUILD_ID=pipepre-0820`.

Bac neuf `gta-pipepre-0820` (`sbx_rmww6cgdk4`, xlarge, source clonée
GitHub `origin` public `perf/pipepre` @`9c4327ed` par `git push`
direct — aucun bundle/archive >50 Mo sur noext), recette POSIX
(toolchain explicite md5 `8374f61c…`, `poll_wait.h` build-local md5
`d213cbd5…`, `out-gta` + wgpu repris du bac témoin
`gta-framebudget-hist-0117`, md5 wgpu `f4c6a94c…` vérifié), cible
unique `ps3base_uwp`, `PS3BASE_BUILD_UWP_DLL=ON`, `RelWithDebInfo`,
`EXPORT_GATE=OFF`, `-j8`, strip.

Preflight `--profile gta` : `VERDICT: OK` (12 DLL importées ==
référence, `KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`,
build-id exact à l'ancre, delta PE = 0). Chaînes binaires (ASCII +
UTF-16LE, flux NAS relu) : `pipepre:` ×1, `PS3BASE_PIPEPRE` ×1,
`memo_hits` ×1, `memo_misses` ×1, `atomics_saved` ×1, `sessionframes`
×3 ASCII + ×1 UTF16LE, `GOWA_FRAMES_HIST` ×3 ASCII + ×1 UTF16LE,
`sessionframes armed` présent, `pipepre-0820` ×1, `counters:` ×1.
`xbox-nas-verify.py pipepre-0820` : **ARMABLE** (md5+taille conformes,
compteurs 4/4).

## Ce que la session prouve

Critère levier : **Δgap apparié IC95 < 0 exigé** avec n suffisant
(gain attendu petit, ≤ 0,12 ms/image) vs bras A `frames-hist-2332` —
sinon **clos**. Lu sur `gap` p50/p90/p95/p99/max + **p99.9**
(`frames.bin` GFRM1 + `frametimeline-summary.txt`) et la série draw
du mécanisme, **sans** déplacer les images 3 vb / ≥4 vb entre
familles (gain retiré du draw, pas de l'attente). **Pixel identique**
obligatoire (readback t0/t30/t60, diff=0) : même pipeline servi,
mêmes décisions, seul l'ordre des tests change.

Ligne `pipepre: memo_hits=… memo_misses=… atomics_saved=…` (fenêtre
5000 draws, cumul) dans le bloc périodique `bind_for` — doit être
présente, `atomics_saved > 0` et `== memo_hits` ; sinon le levier ne
s'exerce pas (voir avertissement). Quand `PS3BASE_PIPEPRE=0` :
0/0/0 = chemin `76ae9448`.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, fenêtre
effective divergente > 10 %, build-id mismatch, `pipepre:` absent,
pixel divergent, `DEVICE LOST`/crash (restaurer `c36ba73b` avant
relance). Kill-switch levier : `PS3BASE_PIPEPRE=0`.

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=20c718081f67d9d4fb2571c6db98f6c5 \
B_SIZE=63592960 \
EXPECT_B_ID=pipepre-0820 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/pipepre-0820.dll'
```

Même commande avec `--dry-run` d'abord (pré-contrôles seuls), puis
sans `--dry-run`. Budget BA par défaut 480 s (2 manches, une session,
format mécanisme, sans ABBA ni `--require-aa`). Restauration
`c36ba73b` après chaque manche prouvée par md5 en flux (exit 3 =
restauration non prouvée ⇒ arrêt).

**Rendu identique par construction** : runtime seulement, jamais le
rendu (mêmes flips, mêmes draws, même pipeline servi) — seuls
l'ordre des tests et les compteurs changent ; les hooks histogramme
restent no-op désarmés (1 branche/hook, 0 `now_ns()`, 0
ligne/fichier/allocation).
