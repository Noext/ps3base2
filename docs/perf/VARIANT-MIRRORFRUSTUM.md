# VARIANT-MIRRORFRUSTUM — pile deux leviers mirror-lite + frustumcull gardé, sans pipecache (build only, aucun run)

Branche `perf/mirrorfrustum` depuis `perf/spikestack5` (`95e18dd5`), HEAD `141e90f2` :
même pile que `spikestack5-0750` (`c55e3e94dce0c0160d4dd33c438b8d17`) **sauf** le
levier `pipecache-disk`, retiré proprement. Aucun run, aucune console pour cette
variante.

## Question posée

> **Le cull ajoute-t-il quelque chose par-dessus le seul acquis ?**

`spikestack5-0750` empile trois leviers (`pipecache` + `mirror-lite` +
`frustumcull` gardé), dont `pipecache` qui est désormais **non acquis**. Tant que
les trois restent ensemble, un gain de pile ne peut pas être attribué : il peut
venir du seul `mirror-lite`, du seul `pipecache`, ou du cull. Cette variante à
**deux leviers seulement** (`mirror-lite` + `frustumcull` gardé, **sans**
`pipecache`) est l'instrument qui isole l'apport du cull par-dessus le seul
acquis (`mirror-lite`) : en session, comparer `mirrorfrustum` manche cull ON vs
manche cull OFF (même DLL, sentinelle `frustumcull_on` présente/absente) mesure
exactement ce que le cull ajoute — rien de plus, rien d'autre.

## Composition (ordre, commits source → commits pile)

| Leviers | Source | Pile (`perf/mirrorfrustum`) | Kill-switch |
|---|---|---|---|
| `mirror-lite` + hist portable (−4,5 ms, `_STAGEU` inclus) | `bdc566d7` (= `9221d290` fiche) | `2bfb7802` (hérité stack5, inchangé) | `PS3BASE_MIRROR_LITE=0` (+ lots `_BGKEY/_BE/_STAGEU/_PROBES/_DUMMY/_CLOCKS/_MISC/_COUNTERS`) |
| `frustumcull` **gardé** (viewport/flot/MV/topo + `why`) | `1f0ebfc3` sur `perf/frustumcull-guards` | `231ad911` (ancien) **remplacé par** `4b0ebbab` (cherry-pick `1f0ebfc3`, hérité stack5) | `PS3BASE_FRUSTUMCULL=0` + sentinelle retirée |
| sentinelle `frustumcull_on` | `3e1c98c0` | `e7dec060` (hérité stack5, inchangée) | retirer `LocalState\frustumcull_on` |
| ligne `mirrorfrustum:` (ex-`stack5:` renommée, 2 leviers) | — | `141e90f2` (renommage + retrait pipecache) | — |
| fix lien `fcull_on_for_stack` (scope `gpu::rsx`) | — | `52a2de76` (hérité stack5, inchangé) | — |
| ~~`pipecache-disk`~~ | `13279135` = `f9b5c89c` | **retiré dans `141e90f2`** (voir § Retrait) | n'existe plus (`PS3BASE_PIPE_CACHE_DISK=0` dans le binaire) |

Base `76ae9448` exacte quand les deux kills sont à 0 et la sentinelle retirée :
`ml_lite_cached()` faux = chaque lot retombe sur le chemin historique ;
`fcull_enabled()` faux = une branche prédite, aucun compteur, aucune lecture
dans `rsx::draw()`. Il n'y a plus aucun `pipecache_disk_enabled()` à éteindre :
le levier est absent du code. L'histogramme portable est inerte sans sentinelle
`LocalState\sessionframes` (1 branche/hook).

## Retrait du `pipecache` (commit `141e90f2`, vérifié au diff)

Le commit source du levier est `f9b5c89c` (`gpu(wgpu): pipecache disque par
etat + prechauffage au chargement`, 2 fichiers : bloc pipecache-disk dans
`wgpu_backend.cpp` + `runtime/include/runtime/poll_wait.h` nouveau). Le retrait
n'est **pas** un `git revert f9b5c89c` aveugle, parce que `f9b5c89c` a entrelacé
deux correctifs **hors levier** dont dépendent les deux leviers gardés :

1. **`poll_wait.h`** : en-tête *requis par `rsx_renderer.cpp:2` de la base
   `76ae9448` elle-même* mais absent de cette base (prise inchangée de
   `1013d032`). Sans lui, `frustumcull` (qui vit dans `rsx_renderer.cpp`) ne
   compile pas. **Conservé tel quel** — ce n'est pas un levier, c'est une
   dépendance de la base.
2. **Correctifs pipeplan** (`canon_padding()`/`operator==` champ par champ sur
   `PipeKey`, `pipeplan_ensure_dir()`, dédup au chargement, `filesystem::rename`
   qui écrase sous CRT Windows) : ce sont des correctifs du *plan de pipelines
   historique* (présent dès `76ae9448`), pas du levier disque. Les revenir
   réintroduirait le gel du plan (« 1 keys loaded » pour toujours). **Conservés.**

Ce qui est retiré, chirurgicalement, est exactement le levier disque :

- le bloc complet `pipecache-disk` dans `wgpu_backend.cpp` (370 lignes) :
  `pipecache_disk_enabled()` (lecture `PS3BASE_PIPE_CACHE_DISK` + garde sondes
  `TRIVIAL_FS`/`WGSL_VS`), compteurs `g_pc_loaded/created/missed/hits`, index
  disque `g_pc_disk_keys`, hash FNV-1a de la clé, lecture/écriture atomique
  `PCD1` des fichiers `pipecache/key-<hash>.bin`, `pipecache_disk_save()`,
  `pipecache_disk_precreate_at_load()` (préchauffage borné
  `PS3BASE_PIPE_CACHE_BUDGET_MS`), `pipecache_disk_tick()`, et l'include
  `<cstddef>` ajouté pour le bloc ;
- les deux appels `pipecache_disk_note_hit(k)` dans `pipeline_for()`
  (mémo + hit map : le chemin historique de retour est inchangé) ;
- le bloc `g_pc_missed`/`pipecache_disk_save(k)` après création réussie dans
  `pipeline_for()` (reste `pipeplan_add(k)` + `precreate_planned(...)`,
  chemin historique du plan) ;
- l'appel `pipecache_disk_precreate_at_load()` en fin d'`init()` ;
- la cadence `pipecache_disk_tick()` dans `pipeplan_tick()` (le tick de pile
  `mirrorfrustum` subsiste seul, même cadence 1/900).

Résultat vérifiable : `grep -c pipecache_disk` = 0 dans `wgpu_backend.cpp`,
`PS3BASE_PIPE_CACHE_DISK` = 0 occurrence ASCII dans la DLL, `pipecache:` = 0.
Les seuls mots « pipecache » survivants sont un commentaire historique du
retrait — aucun code, aucun compteur, aucune lecture d'env.

## Ligne `mirrorfrustum:` (facteurs + cumuls, 1/900 frontières)

`141e90f2` renomme la ligne `stack5:` en `mirrorfrustum:` (fonction
`mirrorfrustum_log_counters()`/`mirrorfrustum_tick()`, même cadence 1/900 via
`pipeplan_tick()`, patron inchangé) et la ramène à **deux leviers** :

```
mirrorfrustum: mirror=%llu frustumcull=%llu candidates=%llu hash_hits=%llu hash_miss=%llu memo_hits=%llu undef=%llu
```

Facteurs effectifs relus à la publication : `mirror=ml_lite_cached()`
(`PS3BASE_MIRROR_LITE`, `_STAGEU` déjà inclus), `frustumcull=
gpu::rsx::fcull_on_for_stack()` (même cache statique que `fcull_enabled()`,
sentinelle posée au boot incluse). Cumuls : `candidates/hash_hits/hash_miss/
memo_hits` de mirror-lite + `undef` (`g_undef_window_bytes`). Plus aucun champ
pipecache (`loaded/created/missed/hits` disparus avec le levier).

La ligne `frustumcull:` par fenêtre de 60 presents reste celle du renderer
(`fcull_dump_and_reset()`), inchangée : compteurs
`tested/skipped/skipped_state/vp_nonaffine/us`, plans `x±/y±/z±`, et granularité
des rejets `why=zpass:.. queries:.. zcull:.. clip:.. bounds:.. target:.. mask:..
viewport:.. mv:.. topo:..` + `vpwhy=range:.. nodata:.. stride:..`. C'est cette
ligne qui dira, manche ON, *pourquoi* un draw n'est pas culé et combien le sont.

## Le cull gardé (rappel, inchangé vs stack5 — vérifié par diff)

- **Viewport** (`fcull_state_ok()`) : `sx,sy,sz > 0` (`RF(0x0A30/34/38)`),
  couverture `[ox-sx, sx+ox] ⊇ [0,clip_w]`, `[oy-sy, sy+oy] ⊇ [0,clip_h]`,
  `oz-sz <= 0 && sz+oz >= 1` (Z dans `[0,1]`, `RF(0x0A20/24/28)`).
- **VP à flot** (`finish_pos()`) : `has_flow_` ⇒ `pos_bad_` (jamais de cull sur
  une écriture `o[0]` en branche/boucle) ; GLSL émis inchangé (OFF strict).
- **Motion vectors** : `mv::enabled()` rejette le cull.
- **Non-triangles** : `topology_class(topo) != 2` rejette le cull avant le test VP.
- **Point d'insertion** : bloc gardé dans `gpu::rsx::draw()` avant
  `wgpu::draw(win)` (chemin mirror-lite) — un rejet court-circuite tout le
  mirror (pipeline/bind/record/draw) du draw rejeté. Un seul chemin `draw()`
  par couche, mêmes gardes d'état.

## OFF strictement historique

Sans `PS3BASE_FRUSTUMCULL=1` et sans sentinelle `frustumcull_on` :
`fcull_enabled()` faux ⇒ branche prédite seule dans `draw()`, aucun compteur,
aucune lecture d'état ; `vp_decompiler` n'émet aucun GLSL différent.
Kill-switch complet : `PS3BASE_MIRROR_LITE=0` + `PS3BASE_FRUSTUMCULL=0` +
sentinelle `frustumcull_on` retirée = `76ae9448` exact pour le rendu.
Il n'y a **plus de kill-switch pipecache à poser** : le levier n'est pas dans
ce build (poser `PS3BASE_PIPE_CACHE_DISK=0` est sans effet, la variable n'est
jamais lue). C'est précisément le point : aucun artefact de pipecache ne peut
fausser la manche.

## Artefact déposé

`_candidates/gta/mirrorfrustum-0835.dll` (63 621 120 o, md5
`ba671bc6b71bd10ddec10ad1a5bd3f2c`, sha256
`071f6f3147aa7231009fc63ca2559a9be390a5837e269c240069bf9659ebcaab`,
relu en flux NAS = bac) + `mirrorfrustum-0835.json` (relu en flux NAS = local).
Build-id `mirrorfrustum-0835`, `PS3BASE_BUILD_ID=mirrorfrustum-0835`.

Bac neuf `gta-mirrorfrustum-0835` (`sbx_iujqohgs5c`, xlarge, template
`ps3-native`, toolchain POSIX installée dans le bac : cmake 3.31.6, ninja
1.12.1, gcc/g++ 14-posix). Code amené par `git clone` direct GitHub `origin`
public `perf/mirrorfrustum` @`141e90f2` (branche poussée sur `origin` — aucun
bundle/archive > 50 Mo sur noext). Recette POSIX identique à `spikestack5-0750` :
`cmake/toolchain-posix.cmake` explicite (md5 `8374f61c…`), `out-gta` + wgpu
repris du bac témoin `gta-spikestack5-0750` via liens signés
`sandbox_repo_serve`/`sandbox_fetch` (archives `52a00fa9…`/`49529c48…`,
`libwgpu_native.dll.a` `a456e069…` vérifié des deux côtés), `poll_wait.h`
versionné (pas de copie build-local), cibles explicites
`PS3BASE_GENERATED_DIR=out-gta/ppu`, `GOWA_SPU_GENERATED_DIR=out-gta/spu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/gen/spu`, cible unique `ps3base_uwp`,
`RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip.
Build `[317/318]` rc=0 en ~9 min. Dépôt DLL bac→NAS en flux
(`sandbox_repo_serve` + `curl | smbclient put`), md5 relu en flux NAS = bac.
`xbox-hist-verify.py smb:_candidates/gta/mirrorfrustum-0835.dll
--counters mirrorfrustum:,mirrorlite:,frustumcull:,why=zpass,frustumcull_on,…`
→ `ARMABLE`. `xbox-nas-verify` : **ARMABLE** (relecture NAS ci-dessus).

Préflight `--profile gta` : `VERDICT: OK` (12 DLL importées == référence,
`KERNEL32=77`, `WINMM=1`, `libwinpthread-1=11`, exports 6/6, `wgpu_native=51`,
build-id exact à l'ancre, delta PE = 0). Chaînes binaires requises (ASCII) :
`mirrorfrustum:` ×1, `mirrorlite:` ×1, `frustumcull:` ×2, `why=zpass` ×1,
`vpwhy=` ×1, `sentinel=` ×1, `PS3BASE_MIRROR_LITE` ×9,
`PS3BASE_FRUSTUMCULL` ×2, `sessionframes` ×3 (+1 UTF-16LE),
`GOWA_FRAMES_HIST` ×3 (+1 UTF-16LE), `sessionframes armed` ×2,
`frustumcull_on` ×1 UTF-16LE (0 ASCII : littéral large),
`mirrorfrustum-0835` ×1. Et la preuve du retrait :
`PS3BASE_PIPE_CACHE_DISK` ×0, `pipecache:` ×0, `stack5:` ×0, `stack4:` ×0.

## Critère de preuve (session, à venir — ne pas lancer ici)

Piloté par le superviseur. La question est **Δgap apparié** + **Δ≥3 vb** entre
les deux manches du *même* build (cull ON par sentinelle vs cull OFF sentinelle
retirée), `mirror-lite` allumé dans les deux :

- **Critère principal — Δgap apparié ±10 %** : `% ≥3 vb` et `% ≥4 vb` (poolés
  par bras, IC95 Newcombe) à **charge appariée ±10 %**
  (`xbox-vb-dist.py --match-draws 10`) ou ajustée @1000
  (`xbox-load-adjusted.py`), jamais brut ; cohérence
  `|%(A1)−%(A2)| > 5 pts` → session instable, verdict invalide.
  Le `Δ` qui compte est **ON − OFF** sur ce build-ci : c'est l'apport net du
  cull par-dessus le seul `mirror-lite` (le pile pleine `spikestack5` ne peut
  pas le donner, pipecache étant non acquis).
- **Δ≥3 vb** (et Δ≥4 vb) : écart de pourcentage entre bras, IC90 excluant 0,
  avec `Δ draw ms` (`xbox-record-delta.py`) et `Δ µs/draw` en mécanisme
  secondaire. Mécanisme attendu du seul cull : ≈ −(part hors-frustum réelle) ;
  à titre de borne, ~0–1 ms à `skipped/tested` ≈ 10 %.
- **Pixel identique obligatoire** puisque `frustumcull` doit être invisible :
  captures t0/t30/t60 par bras + `xbox-capture-diff.py`, **aucune différence
  tolérée** (`diff=0`) ; `DEVICE_LOST` = 0 sur les 4 manches ; restauration
  `c36ba73b` prouvée. Toute divergence pixel invalide le levier, quel que soit
  le Δgap.
- Jalon = `% ≥3 vb ≤ 5 %` apparié/ajusté, `n ≥ 300`/bras, fenêtre exploitable,
  **deux sessions consécutives** (`docs/perf/JALON-CRITERIA.md`).
- Armement à vérifier dans les logs avant tout verdict : ligne `mirrorfrustum:`
  facteurs effectifs conformes à la manche (`mirror=1` dans les deux bras,
  `frustumcull=1` seulement en manche ON), ligne
  `frustumcull: sentinel=… mode=ON|OFF` au boot, `frustumcull: tested>0` par
  fenêtre quand ON (avec `why=`/`vpwhy=` lisibles), `sessionframes armed`.

## Prérequis — ne pas lancer avant la manche ON `frustumcull-guards`

**Ne pas lancer cette variante comme preuve tant que la manche ON isolée de
`frustumcull-guards` (build `frustumcull-guards-0723`, md5
`74341685dc4152106e337a3716bcb62d`) n'a pas montré
`skipped/tested ≥ 10 %`.** C'est le build gardé isolé qui doit d'abord prouver
que le hors-frustum réel dépasse le seuil ; en dessous, le levier ne vaut pas
son coût de test (`us/tested` ≈ 0,2 µs/sommet indexé, balayage complet ~8 µs à
vcount 86), son gain net ne change pas le verdict, et lancer `mirrorfrustum`
mesurerait du bruit. Au-dessus, la preuve pixel 200 images ON vs OFF `diff=0`
(sentinelle présence `frustumcull_on`, même DLL — ici la `-0835`) reste la
condition d'activation par défaut — rien ne passe à ON par défaut dans ce build.

**Interdiction rappelée : ne jamais lancer l'ancienne `frustumcull-sentinel-0555`
(md5 `2833144e…`) ni `spikestack4-0714` en manche ON** — viewport jamais lu,
VP à flot accepté, `skipped_state` muet : un draw visible peut disparaître.
`crossflush`/`smallcull`/`frustumcull-0515` et toute variante sans les gardes
viewport/flot/MV/topo sont hors sujet pour cette question.
