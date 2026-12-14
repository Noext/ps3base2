# VARIANT-RINGMAP — ring mappé par segment frais + repli historique prouvé (build only, aucun run)

Branche `perf/ringmap` depuis `76ae9448` (= `c36ba73b`). Correctif
`ringmap-fix-0623` (commit `f9c388ce`) des deux défauts bloquants de
`cc4c0ed2` identifiés par `RINGMAP-CODE-REVIEW.md` (`db047fd9`,
verdict **à corriger, ne pas lancer `ringmap-0455`**). Histogramme
portable inchangé (sentinelle `sessionframes` seule, inerte désarmé ;
`docs/perf/hist-portable.patch` versionné). Gain estimé 1,5–2,5 ms/image,
image identique — **preuve pixel obligatoire en session** (voir Critère).

## Les deux défauts bloquants de `cc4c0ed2` (`ringmap-0455`, ne pas lancer)

1. **Re-map invalide après `Unmap`** (`ringmap_try_write:363`) : après le
   premier dé-map avant submit, `ringmap_try_write` rappelait
   `wgpuBufferGetMappedRange` sans `MapAsync` — invalide après `Unmap`,
   impossible en usage `Vertex|Index|Uniform` — donc refus garanti dès le
   2ᵉ segment. Le repli latché prenait alors le relais.
2. **Repli sans `CopyDst`** (`stageu_flush:311` / `bind_for:3594`
   historique) : le ring était créé sans `CopyDst` (681, 738), donc les
   `QueueWriteBuffer` du repli étaient rejetées en silence — image
   corrompue sans crash, exactement le risque visé. Aggravé par la
   journalisation muette : un seul drapeau `g_ringmap_logged` servait
   l'`INFO` succès et le `WARN` refus ; après un premier succès, le refus
   n'était jamais loggé. Oublis associés : `stageu_flush` directs pouvant
   verser dans un ring encore mappé, et `release_frame_buffers` sans garde
   (poussée du ring au pool sans dé-map).

## Correctif `f9c388ce` (lecture du code, avant tout run)

Principe : **le mapping est par segment, jamais repris après un `Unmap`**
(les deux options de l'audit ; « recréer les rings en mode historique au
premier refus » est le volet repli du même correctif).

- **Défaut (1) — buffers frais par segment** (`wgpu_backend.cpp:390`
  `ringmap_alloc_fresh_mapped`, `:416` `ringmap_try_write`) : après le
  dé-map du segment précédent, `ringmap_try_write` ne rappelle **jamais**
  `GetMappedRange` sur l'ancien ring. Il crée un buffer **neuf**
  `mappedAtCreation` (usage `Vertex|Index|Uniform`, sans `CopyDst`,
  jamais un buffer déjà `Unmap`, jamais un buffer du pool) et obtient sa
  range **avant** toute écriture du segment. L'ancien frais dé-mappé est
  libéré à l'ouverture du segment suivant (`:437-440`) et n'est jamais
  remis au pool (`ring_take_mappable_ok:463`, garde dans
  `ring_take_pooled:721`). Les 5 dé-maps avant submit/reuse de `cc4c0ed2`
  sont conservés (chunk 4898, fin de trame 5250, readback 5150, reuse
  `ring_upload:796` / `ring_reserve:844`).
- **Défaut (2) — repli complet et prouvé** (`ringmap_use_historic_creation:381`,
  `ring_upload:770`, `ring_reserve:830`) : au premier refus (création ou
  range du frais), `refused=true` latch ; tous les rings neufs sont alors
  créés en mode historique (`CopyDst`, `mappedAtCreation=false`) et plus
  aucune écriture directe n'a lieu. `QueueWriteBuffer` vers un ring sans
  `CopyDst` est donc impossible — jamais d'écriture silencieuse. En régime
  sain (aucun refus), aucun frais n'est créé en historique.
- **Journalisation séparée** (`RingMapState:351-352` +
  `g_ringmap_logged:357` / `g_ringmap_logged_refused:358`) : `INFO`
  succès (« ringmap: fresh mapped ring … segment N ») et `WARN` refus
  (« ringmap: fresh mapped segment refused (creation/range), fallback
  history CopyDst ») ont des drapeaux **distincts** ; un refus après un
  succès est toujours loggé. `release_frame_buffers:880` dé-mappe
  désormais en tête (`:885`, avant retrait au pool / libération retired).
- **Compteur régime** (`:3561`, fenêtre 5000 draws) :
  `ringmap: mode=mapped|fallback writes=N mapped=N direct=N fallback=N copy_saved_bytes=M segments=S remaps=R`
  — `mode=mapped` tant que `PS3BASE_RING_MAP` n'est pas `0` et qu'aucun
  refus n'a latché, sinon `mode=fallback` ; `segments` = segments ouverts
  (un par dé-map), `remaps` = buffers frais créés.
- **Kill-switch exact** : `PS3BASE_RING_MAP=0` ⇒ `ringmap_enabled=false`,
  `ringmap_use_historic_creation()==true` dès le premier buffer
  (`CopyDst`, `mappedAtCreation=false`) = historique `76ae9448` octet pour
  octet, sans rebuild. Sans variable (défaut), mode mappé tenté.

## Artefact déposé

`_candidates/gta/ringmap-fix-0623.dll` (63 595 520 o, md5
`242342b24710f942e898d97a259852a0`, sha256
`696d0168bbe83ab0ef5bc495bc48969031a6edcb7482624c20edb6b13b140f66`,
relu en flux NAS = bac) + `ringmap-fix-0623.json` compagnon.
Build-id `ringmap-fix-0623`, `PS3BASE_BUILD_ID=ringmap-fix-0623`.

Bac neuf `gta-ringmap-fix-0623` (`sbx_p6cxx44qnr`, xlarge, source clonée
GitHub `origin` public `perf/ringmap` @ `f9c388ce`, code amené par
`git push` direct — aucun bundle/archive > 50 Mo sur noext), recette
POSIX reprise du bac témoin `gta-ringmap-0455` (toolchain explicite
md5 `8374f61c…`, `poll_wait.h` build-local md5 `d213cbd5…`,
`out-gta` + wgpu repris en flux signés du bac témoin, md5 wgpu
`f4c6a94c…` vérifié), cible unique `ps3base_uwp`, `RelWithDebInfo`,
`EXPORT_GATE=OFF`, `-j8`, strip `--strip-all`, build sous verrou machine
(`machine_lock.sh run ringmap-fix-build`, `[318/318]` + strip).

Preflight `--profile gta` : `VERDICT: OK` (**12 DLL** importées ==
référence, **`KERNEL32=77`**, `WINMM=1`, exports 6/6, `wgpu_native=52`,
build-id exact à l'ancre, delta PE = 0, ABI posix). Chaînes binaires
(`strings -a`, strip) : `ringmap:` (3 ASCII), `PS3BASE_RING_MAP`
(1 ASCII), `fresh mapped ring` (1 ASCII), `fresh mapped segment refused`
(1 ASCII), `remaps` (1 ASCII), `sessionframes` (3 ASCII + 1 UTF-16LE),
`GOWA_FRAMES_HIST` (3 ASCII + 1 UTF-16LE), `sessionframes armed`
(2 ASCII), build-id `ringmap-fix-0623` (1 ASCII).
`xbox-hist-verify.py --counters 'ringmap:,PS3BASE_RING_MAP'` sur la DLL
déposée = **ARMABLE** (exit 0) — le pré-contrôle binaire
`--probe frames-hist` accepte donc ce bras B.

## Vérification dé-map / repli (lecture du code, avant tout run)

`ringmap_unmap_before_submit()` (`wgpu_backend.cpp:366`) : si
`g_ringmap.map != nullptr`, `wgpuBufferUnmap(g_ringmap.buf)` puis remise
à zéro (`map/map_size/buf`), puis `stageu_flush()` (versement historique
en repli). Elle est appelée avant **tout** `wgpuQueueSubmit` pouvant
référencer le ring, avant réutilisation, **et** en tête de
`release_frame_buffers` :

| Site | Submit / usage | Dé-map avant ? |
|---|---|---|
| chunk (`draw`, ligne 4898 → submit 4906) | `wgpuQueueSubmit(g.queue, 1, &cb)` | oui — juste avant |
| fin de trame (`present_frame`, 5250 → 5254) | idem | oui — avant le submit, suivi de `submit_begin/_end` (hist) |
| readback (5150 → 5151) | idem | oui — avant le submit |
| reuse (`ring_upload:796`, `ring_reserve:844`) | création/reprise de ring | oui — avant `push` de l'ancien ring au pool |
| `release_frame_buffers` (880 → 885) | retrait au pool / libération retired | **oui — ajout correctif** (avant : garde absente) |
| self-test | triangle magenta + copie d_self-test | sans objet — aucun ring (`g_ring` nul au boot) |
| overlay surface présente, `WriteTexture` | copie FPS `e` | sans objet — ne référence jamais le ring ; dé-map via 5250 |
| capture async `capture_frame_for_host`, `read_frame` | copie texture→`buf` dédié | sans objet re ring (buffers dédiés, jamais le ring) |
| `panel_gpu.cpp` | device shell propre | sans objet |
| resize `make_targets` | clear dans encoder, aucun submit | sans objet |

Lectures CPU du ring : aucune hors `GetMappedRange` du frais
(`ringmap_alloc_fresh_mapped:404`, buffer neuf jamais dé-mappé) ; les
autres `GetMappedRange` portent sur des buffers dédiés.

Repli backend (`ringmap_try_write:416` + `ringmap_alloc_fresh_mapped:390`) :
si la création du frais ou sa range refuse (`nullptr` ou `g.errors`
bougé — validation wgpu), le code logge le `WARN` refus (drapeau dédié),
pose `g_ringmap.refused = true` (**repli définitif** pour toute la
session), libère le frais partiel, et retourne `false`. L'appelant retombe
alors sur le chemin historique exact : tampon `g_stageu` (même règle
base/rel que `76ae9448`) versé par `stageu_flush()`/`wgpuQueueWriteBuffer`
avant submit, ou write immédiat en `bind_for` — vers des rings créés avec
`CopyDst` (`ringmap_use_historic_creation`). Même repli si
`offset+size > map_size`, si un autre ring est déjà mappé (`buf != ring`),
ou si le kill-switch est actif. Aucun panic : la range n'est jamais écrite
sans être obtenue, et le latch évite de retenter un mapping refusé à chaque
draw. Le buffer du segment précédent, dé-mappé, n'est jamais réécrit ni
repris : libéré à l'ouverture du segment suivant.

Risque résiduel si dé-map manquant : un submit consommant le ring pendant
que la range est encore ouverte ferait lire au GPU des octets jamais
versés (données périmées/à zéro) ou un refus backend — image corrompue/noire
sans erreur dans le chemin chaud (le seul signal serait `g.errors`/
compteurs). Les 3 submits consommateurs (chunk/présent/readback), les 2 sites
de reuse et `release_frame_buffers` sont couverts ; les autres submits ne
référencent jamais le ring (self-test, overlay, captures texture). Le
kill-switch `PS3BASE_RING_MAP=0` (création historique + CopyDst,
`mappedAtCreation=false`, `ringmap_enabled=false` dès la première lecture
d'env) reproduit `76ae9448` octet pour octet sans rebuild.

## Critère de session (format mécanisme, une session BA)

Compteur qui juge : ligne
`ringmap: mode=.. writes=.. mapped=.. direct=.. fallback=.. copy_saved_bytes=.. segments=.. remaps=..`
(fenêtre 5000 draws, cumulatif, `wgpu_backend.cpp:3561`) — invariants
exacts du code, **en régime mappé** :

- **`mode=mapped`** (`fallback` au log = repli, session invalide si
  persistant) ;
- **`writes = mapped + fallback`** (chaque écriture stage compte 1 writes,
  puis soit 1 mapped + size octets direct, soit 1 fallback) ;
- **`fallback == 0`** en régime (tout fallback en mode mappé signale un
  dé-map ou un refus backend) ;
- **`copy_saved_bytes == direct`** (octets NON copiés via `g_stageu`) ;
- **`segments ≥ 1`, `remaps == segments`** (un frais par segment ouvert) ;
- ligne fenêtre `appels/trame:` : `wbuf` en baisse, `submit` inchangé.

**Preuve pixel obligatoire** : captures t0/t20 des deux bras
(`xbox-capture-diff.py`) **identiques** exigées ; contre-épreuve sans
rebuild : `PS3BASE_RING_MAP=0` doit rendre à l'identique. Un dé-map manquant
se manifesterait par des octets non versés lus par le GPU → image corrompue
sans crash ; écart pixel = rejet, quel que soit le gain. Δ draw ms négatif
(bras B − bras A) sur `draw_ms` (`frametimeline.csv`) / `record`
(`frames.bin`) confirme le gain CPU (1,5–2,5 ms/image attendus).

Critère histogramme (bras A `frames-hist-2332` officiel, md5
`fbb1c43f067fded4ce823aa051a0584a`, apparié via `--probe frames-hist`) —
**les deux seuils conjoints**, lus ajustés (charge appariée, jamais bruts) :

- **% ≥ 3 vb** en baisse : `hist_33_4_50/hist_total` (bucket 33,4–50 ms de
  `frametimeline-summary.txt`, equally `frames.bin` GFRM1 re-bucketé) ;
- **% ≥ 4 vb** en baisse : `(hist_50_66_7+hist_ge66_7)/hist_total` (≥ 50 ms) ;

et **Δ draw ms** négatif (bras B − bras A) avec **gap** p50/p90/p95/p99/max,
**spikes/min**, **p99.9** (et max) en contexte sur `frames.bin` +
`frametimeline-summary.txt` (`hist_*` 5 buckets demi-ouverts).
`copy_saved_bytes` (cumulatif fenêtre) est la preuve mécanisme ;
`Δ draw ms` est la preuve effet.

Invariant : **octets versés identiques** par construction — offsets/
tailles/alignement 256 inchangés, mêmes `memcpy` aux mêmes offsets, trous
zéro-remplis par `resize` comme en base ; seul le transport change
(écriture directe dans la range du frais au lieu de tampon `g_stageu` +
`QueueWriteBuffer`).

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, fenêtre effective
divergente > 10 %, build-id mismatch, `ringmap:` absent ou `writes=0`,
`mode=fallback` persistant, `fallback > 0` persistant en mode mappé,
`writes != mapped + fallback`, `copy_saved_bytes != direct` avec
`fallback=0`, `remaps != segments`, écart pixel, `DEVICE LOST`/crash
(restaurer `c36ba73b` avant relance). Kill-switch sonde/levier : sentinelle
`LocalState\sessionframes` retirée = hist inerte (1 branche/hook) ;
`PS3BASE_RING_MAP=0` = chemin historique octet pour octet.

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=242342b24710f942e898d97a259852a0 \
B_SIZE=63595520 \
EXPECT_B_ID=ringmap-fix-0623 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/ringmap-fix-0623.dll'
```

Même commande avec `--dry-run` d'abord (pré-contrôles seuls), puis sans
`--dry-run`. Budget BA par défaut 480 s (2 manches, une session, format
mécanisme, sans ABBA ni `--require-aa`). Restauration `c36ba73b` après
chaque manche prouvée par md5 en flux (exit 3 = restauration non prouvée
⇒ arrêt).

**Rendu identique par construction** : mêmes flips, mêmes draws, mêmes
octets versés aux mêmes offsets — l'histogramme est no-op désarmé
(1 branche/hook, 0 `now_ns()`, 0 ligne/fichier/allocation) et ringmap ne
change que le transport (1 write par bloc dans la range du frais au lieu
d'1 `QueueWriteBuffer` par chunk), jamais le contenu versé ; kill-switch
`PS3BASE_RING_MAP=0` sans rebuild. Preuve pixel à fournir en session
(voir ci-dessus).

## ringmap-fix-0638b — le segment possède le ring courant (preuve hors console)

Le levier `28a08209` n'a jamais été mesuré et il était cassé ; branche
`perf/ringmap-fix0638b` (depuis `28a08209`) : `32b4cd73`. Fiche
`docs/perf/RINGMAP-FIX.md`, harnais `tools/replay-ringmap/`.

**Rejeu mock WebGPU** (4 trames × 900 draws, aucun GPU, aucun run), `base`
= `76ae9448`, `arm` = ce commit, `hist` = même binaire avec
`PS3BASE_RING_MAP=0` :

| flux | arm vs base | hist vs base | 28a08209 vs base |
|---|---|---|---|
| `ppm` (image publiée) | SAME ×4 | SAME ×4 | **DIFF** trame 0 |
| `reads` (octets lus/draw) | SAME ×4 | SAME ×4 | **DIFF** trame 0 |
| `ubytes` (uniformes lus) | SAME ×4 | SAME ×4 | SAME (corruption silencieuse) |
| `wbuf`/trame | 1 → **0** | 1 → 1 | 1 → 0 |
| `write_bytes`/trame | 29 951 968 → **0** | inchangé | 0 |

`errors=0`, `DEVICE LOST=0`, `mapped_in_use=0`, `written_after_release=0`,
`segments=4 remaps=4`, `writes=mapped=21600`, `fallback=0`,
`ring_current_mismatch=0`. Le témoin `28a08209` déclenche `errors=1` et
`mapped_in_use=1` (un buffer encore mappé soumis) : c'est le défaut.

**Artefact cuit par défaut actif** (aucune variable d'environnement) :
atelier `/w` (`gta`, RelWithDebInfo, ccache, 78 s), build-id
`gta-32b4cd731ec9-e3b0c4`, md5 `a2bdb4106eff38410757ca6cc4866926`,
71 972 864 o. Preflight `--profile gta` : **VERDICT: OK** (12 DLL,
`KERNEL32=77`, exports 6/6, `wgpu_native=52`, ABI posix, build-id exact).
Chaînes : `ringmap:` 3, `PS3BASE_RING_MAP` 1, `ring_current_mismatch` 1,
`fresh mapped ring` 1, `fresh mapped segment refused` 1, build-id 1.
Déposé `_candidates/gta/gta-32b4cd731ec9-e3b0c4.dll` + `.json` (smbclient),
md5 relu **en flux depuis le NAS** = local, `ls` distant 71 972 864 o.

Note : `PS3BASE_WGPU_CHUNK_DRAWS>0` ouvre un segment mappé (64 Mo) par chunk ;
laisser la valeur par défaut (0) pour ce levier. `ring_ref_no` n'existe pas
dans cet arbre.
