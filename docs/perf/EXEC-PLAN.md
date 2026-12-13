# EXEC-PLAN — AUCUN SPIKE (recadrage Maxime, 12/12, sur `76ae9448`)

**Objectif unique : AUCUN SPIKE.** Critère de succès unique, route identique
(`ly-@0.20:62`, marche 60 s) : **images ≥50 ms par minute** et **p99** —
fps moyen secondaire, jamais critère d'adoption. **Règle de verdict de la
nuit (13/12)** : mécanisme d'abord (une session suffit), `max` et `p99.9`
systématiques, `spikes/min` secondaire, fps hors jugement, exclusion des
manches à `draws/flip` divergent >12 % (`MECHANISM-VERDICT.md`). Preuves :
`WTEX-CORRELATION.md` (uploads écartés), `PIPECACHE-MISSES.md` (cache correct
mais non représentatif : 7 états nouveaux), `PIPECACHE-PERSISTENCE.md`. Référence A fixe =
`c36ba73b` (= `76ae9448`, md5 `c36ba73beeb2ce327c031a3249c4a6ff`,
69 076 418 o) ; chaque B = **un levier seul** sur `76ae9448` (jamais base76),
source `smb:_candidates/gta/<id>.dll` (`smbclient //192.168.100.100/xbox-dev`,
auth `/root/.config/xbox-smb-rw.auth`), déployée en flux, md5 relu avant
chaque manche. Sources des familles : `XBOX-FRAME-BUDGET.md` §§1–2 (journaux
Xbox bindlayout A `c36ba73b` / B bindlayout-clean, 12/12 17:15–17:20, marche
94,0–151,3 s / 94,5–149,6 s, 1 440 / 1 380 flips) + relecture directe des
journaux (`bindlayout-session/A|B/ps3base.log`). **Étalon de fond (toutes
familles confondues, manche A actuelle) : 41 spikes A (2,8 %) et 37 B (2,7 %)
≥50 ms sur la marche ≈ 43 / 40 spikes·min⁻¹ ; les ≥100 ms sont 5/5 corrélés
`shader dumped` (famille 1). Une candidate ne « gagne » que si elle fait
baisser **à la fois** les ≥50 ms/min et le p99, route identique ; un gain de
fps moyen sans baisse des spikes est un échec pour ce plan.**

## Protocole (inchangé, verdict recadré)

- **ABBA en une session**, budget **960 s** (4 manches A1 B1 B2 A2,
  `--order ABBA` via `xbox-fair-ab-session.sh`, ou bloc warmcache
  `xbox-warmcache-ab-session.sh` pour precreate).
- Fenêtre `ly-@0.20:62` (vpad figé ci-dessous) : **mêmes entrées aux mêmes
  timings** pour A et B, purge des caches avant chaque manche — **sauf
  precreate**, dont le plan ne vient que d'un run précédent (warmcache :
  l1 amorce non mesurée, l2 seule mesurée).
- **Restauration `c36ba73b` prouvée** (md5 relu en flux) après chaque manche
  (trap EXIT ; exit 3 = alarme : restaurer à la main, ne pas relancer).
- **Verdict par image** : `% ≥50 ms`, nombre d'images ≥50 ms, nombre
  d'images ≥100 ms, `p99`, `max`, **`p99.9`** (systématique, nuit 13/12) ;
  `draws/flip` divergent >12 % entre jumelles = manche exclue du pool
  (`--exclude`/`--arms`, `MECHANISM-VERDICT.md`).
- **Seuil d'adoption (recadré nuit)** : **mécanisme d'abord, une session** —
  Δgap IC95 excluant 0 et |Δ| ≥1 ms/image, `max`/`p99.9` sans régression ;
  `spikes/min` secondaire, fps jamais critère. Manche de référence >5 % sous
  la médiane des références connues = alerte, pas effet.
- Build-id `unversioned` au log = session invalide d'avance (smoke-tester
  avant tout A/B dans ce cas).

Préparation (1 fois, avant la session 0) :

```sh
printf 'ly-@0.20:62\n' > /root/Dev/ps3/xbox-proof/vpad-frozen.txt   # vpad figé, réutilisé partout
```

## Session 0 — A/A témoin `witness-1950` (ABBA, obligatoire)

```sh
FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --aa --order ABBA \
  smb:_candidates/gta/witness-1950.dll aa
```

B témoin figé (`witness-1950`, md5 `078a9bb5926204a7d0c6e8a62d18beab`,
63 578 112 o, même code que A). En ABBA même session, mesure le **biais
résiduel après correction par l'encadrement** et le bruit des métriques par
image (≥50 ms/min, p99) ; produit `aa-noise.json`. Pré-requis :
`--dry-run` exit 0, verrou `free (forge …)`. Succès : exit 0 + verdict
`pas-de-biais`/`bruit-mesure` ; sinon refaire avant de mesurer.

---

## (a) Compilation de pipelines en jeu — famille 1 de `XBOX-FRAME-BUDGET.md` §2

Preuves journaux (A, relecture directe) : 61 `shader dumped`, 17
`SLOWCREATE` dont **16 `pipeline` médiane ≈139 ms** (137,6 / 140,9 / 149,3 ms
au boot ; 427,9 / 512,1 / 695,7 / 642,5 ms en rafale 42–46 s) et 1 `shader`
61,4 ms ; B : 62 dumps, 17 `SLOWCREATE`, médiane 144 ms, max 741 ms
(`XBOX-SHADER-SPIKES.md`, `SHADER-CACHE-PERSIST.md`). Signature §2 famille 1 :
`draw` explose (86–158 ms), `wait` ≤15 ms, `dumped` à ±1,5 s (59/61 A,
59/62 B). Cause racine : modules/pipelines wgpu jamais persistés (naga/D3D12
rejoués au 1er usage, thread RSX) ; le cache SPIR-V `LocalState\shader_cache/`
persiste, mais le pipeplan PPK2 est gelé (`std::rename` Windows refuse
l'écrasement, pas de mkdir côté wgpu) — corrigé `b5ec04d4` sur
`perf/precreate`, absent de `perf-final`. Deux candidates, un seul levier
par session.

### A1 — `pipecache` puis `precreate-walk-0030` (ordre 1, mécanisme confirmé)

`pipecache` : **confirmé** 13/12 (`MECHANISM-VERDICT.md`, session
`20261213-0016` A1/B1 propre, B2 exclue draws/flip −13,8 %) : Δgap
**−1,83 ms/image, IC95 [−3,19 ; −0,66] excluant 0** ; `max` 581→180 ms,
`p99.9` 172→139 ms. Cache correct mais session non représentative :
`PIPECACHE-MISSES.md` (7 créations B2 = états nouveaux), survie entre boots
prouvée `PIPECACHE-PERSISTENCE.md`. Même levier, `precreate-walk-0030`
(branche `perf/precreate-walk`, ~30/41 paires de B2 couvertes, aucune à
programme nouveau) — réduction attendue, pas 0.

Ancien A1 `precreate-probe-2021` (plan PPK2 + `precreate_at_load()`, kill-switch
`PS3BASE_PRECREATE=0`, bâtie `cbca494d`, préflight complet exigé) : **remplacé
par `pipecache`** ci-dessus (même famille, preuve mesurée supérieure).
Protocole **warmcache** obligatoire (deux lancements sans purge ; l1 amorce,
l2 mesurée) :

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=3395c7362078aae876d88ba1ad8d9538 B_SIZE=63601664 EXPECT_B_ID=precreate-probe-2021 \
/root/Dev/ps3/xbox-proof/scripts/xbox-warmcache-ab-session.sh --order ABBA smb:_candidates/gta/precreate-probe-2021.dll precreate-probe-2021
```

- **Gain attendu** : famille 1 → ~0 en marche sur l2 (`precreate: N pipelines
  created at load` N≥1, 0 `SLOWCREATE`, 0 `dumped` en marche, `created` plat)
  ⇒ **≥50 ms/min : les pics ≥100 ms disparaissent (5/5 corrélés `dumped`),
  estimation file 48→~30 spikes/marche** ; p99 ↓ (les queues 86–158 ms de
  famille 1 sortent de la distribution). Rafale déplacée au boot/l1.
- **Mesure** : l2 seule, ABBA warmcache ; compteurs `precreate:`/`SLOWCREATE`/
  `dumped` + histogramme ≥50 ms/p99 apparié A2/B2. **Rejet** : plan non
  persisté au 2e lancement (`0 keys loaded`), `created` non plat, DEVICE LOST.

### A2 — `asyncpipe-posix-2043` (création asynchrone, repli si A1 rejetée)

`wgpuDeviceCreateRenderPipelineAsync` (mode `AllowProcessEvents`, récolte en
tête via `wgpuInstanceProcessEvents`) ; en attente : dernier pipeline
compatible ou draw sauté comme avant. Kill-switch `PS3BASE_ASYNC_PIPE=0`
(= synchrone). **État : bâtie** (branche `perf/asyncpipe`, commit `698af0d8` ;
DLL NAS `asyncpipe-posix-2043.dll`, md5 `1b8589ed8f81c2b7c1e4d85fc75d8854`,
63 584 768 o, préflight OK posix ; build-id lu « unversioned » par
l'extracteur — chaîne présente, **smoke-test obligatoire avant A/B**).
Rebuild posix déjà fait : ne pas rebuilder win32 (`asyncpipe-1837`/`1931`
win32 ou doublons : ne pas tester).

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=1b8589ed8f81c2b7c1e4d85fc75d8854 B_SIZE=63584768 EXPECT_B_ID=asyncpipe-posix-2043 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/asyncpipe-posix-2043.dll asyncpipe-posix-2043
```

- **Gain attendu** : 0 blocage >50 ms sur pipeline (plus de pics
  `CreateRenderPipeline` 139–741 ms, même sans plan) ⇒ **≥50 ms/min :
  famille 1 → ~0** ; p99 ↓. Risque : repli visuellement faux (draws sautés) —
  captures t0/t30/t60 exigées, `draws/flip` doit rester stable.
- **Mesure** : protocole fair ABBA standard (purge avant chaque manche —
  l'async ne dépend pas du plan) ; 0 `SLOWCREATE pipeline` >50 ms en manche B.

---

## (b) Attente au flip — famille 2 de `XBOX-FRAME-BUDGET.md` §2

Preuves : draw normal (22–25 ms) mais `wait` saute à 40–64 ms (A 107,88 s :
draw 22,1 / wait 64,0 ; A 128,33 s : 23,1 / 52,4 ; B 113,25 s : 24,7 / 55,2) —
le renderer a fini, le flip/GPU bloque. `FLIP-WAIT-EVIDENCE.md` : grille
vblank **en moyenne non alignée par image** (tick logiciel 59,94 Hz
`sleep_until_ns`, pas vsync Xbox ; distance au multiple de 16,68 ms :
médiane 2,4–3,6 ms) ; fence absente du code (`present=fence=0` sur 1 010
slowframes) ; swapchain Fifo possible, non prouvée. `WAIT-MAP.md` :
exclus sémaphore/grille/hors-paquets ; reste `put`/tail/Fifo/préemption.
**Aucune candidate de cette famille n'est testable avant identification de
la cause exacte** : trois sondes de mesure seule, dans l'ordre, en session
courte mono-manche (≤10 min, `xbox-frametimeline-session.sh`, sentinelle
`LocalState\sessionframes`, `GOWA_SLOW_FRAME_MS=0`, CSV `fflush` vérifié
— défauts de sonde §5 du BUDGET à corriger avant la session de référence).
Gain direct = **0 par construction** (mesure seule) ; le gain est celui de
la candidate qu'elle débloque, chiffré après lecture.

### B1 — `vblanksync-2316` (grille vs FIFO vs vblank manqué)

Sonde GVBS1 par flip dans `frames.bin` (`t_now`, `t_submit_done`,
`t_present_done`, `t_flip_done`, `nb_vb`, `attendu_vblank_us`,
`attente_pre/post_submit_us`). **État : bâtie** (branche `perf/vblanksync`,
commit `f7e126d4` ; DLL NAS `68626474` o, md5 `22b220cd81277c96850ce51fd5affd6d`,
préflight OK). Lecture : grille = `attendu≤0` + post <1 ms ; fence =
`attente_post_submit≥3 ms` + `attendu>1000 µs` ; swapchain = post long,
`attendu≤0`, `nb_vb≥3` (`tools/vblanksync_report.py`). Commande (session
sonde unique, pas d'A/B) :

```sh
FRAMES_MD5=22b220cd81277c96850ce51fd5affd6d FRAMES_SIZE=68626474 \
/root/Dev/ps3/xbox-proof/scripts/xbox-frametimeline-session.sh --dry-run smb:_candidates/gta/vblanksync-2316.dll vblanksync-2316
# puis sans --dry-run, même env, après verdict du dry-run (exit 0)
```

- **Gain attendu** : 0 direct ; débloque la candidate B4 (ci-dessous) —
  famille 2 = **~5–7 spikes·min⁻¹** en A (A 107,88/128,33/95,81/130,64 s +
  B 113,25/134,45 s sur ~55 s de marche) et la part attente de la famille 3
  mixte (majorité : A 30/41, B 27/37, `SPIKE-SIGNATURES.md`).
- **Mesure** : 1 manche marche 60 s ; classes (a)/(b)/(c)/(d) par flip sur
  les frames ≥50 ms ; seuil = cause nommée sur ≥80 % des frames ≥50 ms.

### B2 — `gpustamp-2212` (fence GPU horodatée)

`wgpuQueueOnSubmittedWorkDone` + `steady_clock` ; colonne `gpu` de
`frames.bin` / `gpu_done_ns,gpu_ms,gpu_submit` du CSV (0 partout avant).
**État : bâtie** (branche `perf/gpustamp`, commits `985b2013`+`5172c8cd` ;
DLL NAS, md5 `6c728c38554216511d3ffdd2664872ef`, 63 592 960 o, préflight OK).
Si B1 dit « post long » : `gpu_ms` élevé = exécution GPU réelle ; faible +
résidu élevé = attente FIFO/vblank. Même session sonde, autre DLL :

```sh
FRAMES_MD5=6c728c38554216511d3ffdd2664872ef FRAMES_SIZE=63592960 \
/root/Dev/ps3/xbox-proof/scripts/xbox-frametimeline-session.sh --dry-run smb:_candidates/gta/gpustamp-2212.dll gpustamp-2212
```

- **Gain attendu** : 0 direct ; tranche « GPU lent » vs « FIFO idle » sur la
  famille 2 (40–64 ms d'attente). Coût sonde : 1 callback/frame, 0 attente.
- **Mesure** : idem B1 ; lecture sur frames ≥50 ms uniquement.

### B3 — `timers-2205` (décomposition `record` + submit/finish)

9 postes disjoints par draw (`pipeline uniform units bind vert index chunk
submit finish`) + agrégat médiane/p95, lignes `timers`/`timers agg` dans
`ps3base.log`. **État : bâtie** (branche `perf/timers`, commit `bccdf21b` ;
DLL NAS, md5 `5b9533f01c4447a68bacb7b3e6afea1e`, 63 588 352 o, préflight OK).
Coût sonde ~15 % : **ne jamais juger le fps avec cette DLL** ; seuil de
validité ≥600 frames, ≥1 000 draws, 9 postes non nuls. Sert aussi à
localiser la part `record` (15,48 ms) des frames mixtes famille 3.

```sh
FRAMES_MD5=5b9533f01c4447a68bacb7b3e6afea1e FRAMES_SIZE=63588352 \
/root/Dev/ps3/xbox-proof/scripts/xbox-frametimeline-session.sh --dry-run smb:_candidates/gta/timers-2205.dll timers-2205
```

- **Gain attendu** : 0 direct ; attribue le résidu `other = record −
  sum7draw` et borne le poste `finish`/`submit` de l'attente.
- **Mesure** : session sonde ; `grep 'timers agg' ps3base.log`.

### B4 — candidate post-sonde (à construire, une seule hypothèse)

À définir **après** B1–B3 : grille ⇒ verrouillage sur grille 2 vb ; fence ⇒
recyclage/poll différé ; swapchain pleine ⇒ profondeur/relâche ; FIFO idle ⇒
réveil producteur. **État : non bâtie — ne pas lancer avant la lecture des
sondes.** Gain cible : famille 2 → ~0, soit **≥50 ms/min −5 à −7** et p99 ↓
d'autant ; la commande exacte (`B_MD5`/`B_SIZE`/`EXPECT_B_ID`/`smb:`) sera
scellée au dépôt NAS de la DLL construite.

---

## (c) Uploads de textures/chunks en début de marche

Preuves : aux spikes de famille 1/2, `uploads` est quasi nul (`slowframe`
tex 0,2–0,3 ms, 0–2 uploads ≤1,3 Mo ; relecture A : max marche `uploads 20
(0,7 Mo)` à 98,53 s, `1 (1,3 Mo)` à 94,98 s en B) — les uploads ne causent pas
les spikes §2, mais la rafale initiale `wtex` (945, A 40–50 s,
`TEXTURE-DECODE-WAIT.md`) et le budget cache 512 Mo par défaut alimentent le
début de marche (94–108 s = 20 premières secondes, la moitié des spikes).
Levier : budget cache textures élargi, kill-switch = valeur héritée.

### C1 — `texbudget-mech` (ordre 5, conditionnel) — `texbudget-2145` gelée

**Réfutée comme levier spikes** par `WTEX-CORRELATION.md` : uploads écartés
(83–95 % des ≥50 ms sans upload, r poolé +0,01). Ne lancer que si le compteur
`evict` bouge effectivement (`texbudget-mech`, branche `perf/texbudget-mech`) ;
`texbudget-2145` (512→768 Mo) ne sort **pas** sans cette preuve.

`set_tex_budget_default()` pose 768 Mo si la variable n'est pas déjà
présente ; consommateur `upload_texture()` inchangé. Kill-switch :
`PS3BASE_WGPU_TEX_BUDGET_MB=512` restaure la référence sans rebuild.
**État : bâtie** (branche `perf/texbudget`, commit `5bbf7733` ; DLL NAS,
md5 `90351e58ac5b33a84ee6a8a1b724d6dc`, 63 578 624 o, préflight OK).

```sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=90351e58ac5b33a84ee6a8a1b724d6dc B_SIZE=63578624 EXPECT_B_ID=texbudget-2145 \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/texbudget-2145.dll texbudget-2145
```

- **Gain attendu** : évictions/re-uploads ↓, rafale de début de marche
  atténuée ⇒ **≥50 ms/min : −2 à −5** (les uploads aux spikes sont ≤1,3 Mo,
  gain plafonné) ; p99 stable à légèrement ↓. **Risque VRAM majeur** : 512 Mo
  dédiés sur Xbox, budget 768 ⇒ surveiller `wgpuDeviceCreateTexture` /
  `DEVICE LOST` ; tout device lost = rejet immédiat.
- **Mesure** : fair ABBA standard ; compteurs évictions/uploads + spikes
  94–108 s appariés.

---

## (d) Autres familles ≥50 ms trouvées dans les journaux

Relecture complète des journaux A/B (`bindlayout-session/*/ps3base.log`,
38 336 lignes en A) : **aucune autre famille ≥50 ms autonome n'est étayée.**
GC : 0 occurrence. I/O disque : 0 ligne `fs_read/open` lente aux spikes
(le `compile stall 16,2 ms` du boot est déjà famille 1). Allocations :
`alloc` par draw déjà à 0 sur le chemin chaud (`perf/alloc`), et
`texture images: 0,0 allocated/frame` en marche. Shaders : c'est la
famille 1. Ce qui reste, honnêtement classé :

| Reste | Preuve | Candidate | Gain attendu |
|---|---|---|---|
| Famille 3 mixte (majorité des ≥50 ms : A 30/41, B 27/37) | draw 25–46 ms + wait 15–39 ms, draws ≈950–1250 (`SPIKE-SIGNATURES.md`) ; `record` médian 15,48 ms = 38,9 % du budget | aucune directe : se résorbe par A1/A2 (draw ↓) + B4 (wait ↓) ; B3 (`timers-2205`) pour attribuer | indirect : −la part draw des A et la part wait des B ; p99 ↓ |
| Rafale boot/menu (draws 219–321 ms, gaps 1,0–2,6 s à 42–54 s) | `XBOX-SHADER-SPIKES.md` : 45/42 dumps, +81/+79 pipelines | A1 (préchauffage au chargement, hors draw) | hors fenêtre de marche : ne change pas les ≥50 ms/min de marche, mais supprime le risque de débordement en début de marche |
| Queue tardive B à 149 s | BUDGET §2 répartition temporelle | aucune : régime calme 135–148 s presque sans spike | — résidu accepté tant que A1+B4 non mesurées |

**Conclusion (d)** : pas de candidate autonome supplémentaire. Toute
candidate « GC » / « allocations » / « I/O » serait sans preuve dans les
journaux — ne pas en ouvrir. Le reliquat honnête après A1+A2+B4+C1 est la
famille 3 mixte, traitée par composition, pas par un levier de plus.

---

## GELÉ — ne pas tester

Recadrage Maxime : ces candidates sont **gelées** — ne pas les lancer, ne
pas les rebuilder pour les lancer, ne pas les empiler sur les candidates
ci-dessus. Elles attaquent la médiane/le fps moyen ou des postes déjà
réfutés, pas les spikes mesurés.

`pollless`, `pollonce`, `putspin`, `statememo`, `bindlayout`,
`clearless`, `ringbatch`, `submitbatch2`, `unifone`, `constmemo`,
`bindmemo`, `pipememo`, `finishgate` (**rejetée**, `FINISHGATE-REJECTED.md`),
`fifospin`, `vslots2`, `texmemo2`,
`guestprio`, `procprio`, `fifoaffinity`, `interleave`, `vtxoffload`,
`chunk*` (chunk0, chunk800 rejeté, chunk1600, chunkbudget, chunks).

Motifs consignés (une ligne chacun, preuves existantes) :

- `pollless` / `pollonce` : polls du chemin création, pas par draw en régime
  ; gain médian ~0, effet histogramme non prouvé (`QUEUE-ORDER.md` §par
  candidate ; `WAIT-MAP.md` : « pollless testée : nul »).
- `putspin` : spin 75 µs ≠ trous d'attente 40–64 ms (`SPIKE-SIGNATURES.md`).
- `statememo`, `bindmemo`, `constmemo`, `texmemo2`, `vslots2`, `unifone` :
  mémoïsations `record` (médiane), aucun lien aux spikes §2 ; `statememo`
  reste le levier médiane abandonné par ce recadrage.
- `bindlayout` : rejetée (gain record reperdu en vertices, BUDGET §1).
- `clearless` : poste `misc+pipeline` 0,04 ms/image (BUDGET §1).
- `ringbatch`, `submitbatch2` : submits/trame, médiane ; `submitbatch2`
  exigeait P2 avant fps — hors objectif spikes.
- `pipememo` : doublon du cache pipelines déjà en base (`PIPE` 10c907f1 :
  fold 64b + mémo 2 entrées) ; le coût est la création, pas la recherche.
- `finishgate` : **rejetée** (Δgap +4,06 ms, spikes +81 % à équité
  comparable) ; `fifospin` : verrou/spin de frontière, famille 2 non
  identifiée — interdit avant B1–B3.
- `guestprio`, `procprio`, `fifoaffinity` : famine hôte non prouvée
  (`CPU-FAMINE` : threads PPU en attente, pas le chemin) ; masqueraient la
  cause B au lieu de la mesurer.
- `interleave`, `vtxoffload` : poste `vertices` 1,77 ms, médiane ; risque
  déjà inconsistant (+1,9 ms mesuré sur vtxcache/base76).
- `chunk*` : courbe caractérisée (0 désastreux, 400 ≈ optimum, 800 rejeté :
  record ↓ mais 3 vb 13 %→57 %).

Non gelées mais **hors plan** (pas des candidates anti-spikes, ne pas
lancer dans ce cadre) : `earlypresent`, `sublock`, `ppuprio-posix`,
`texbatch`, `texthreads` (réfuté), `ringsize`, `witness` (témoin S0
uniquement), sondes `frames-timeline-2050`/`frames-hist-2155` (remplacées
par B1–B3 ci-dessus).

## Ordre d'exécution (réordonné nuit 13/12, preuves réelles)

0. **S0 A/A** `witness-1950` — seuil de bruit ; verdict nuit ci-dessus
   (`max`/`p99.9` systématiques, exclusion `draws/flip` >12 %).
1. **`pipecache`** (confirmé : `max` 581→180, `p99.9` 172→139, Δgap
   −1,83 ms/image, IC excluant 0) puis **`precreate-walk-0030`** (~30/41
   paires) — warmcache, `PIPECACHE-MISSES.md` + `PIPECACHE-PERSISTENCE.md`.
   `precreate-probe`/`asyncpipe` : seulement en appoint si rejet.
2. ~~`finishgate-fix`~~ **REJETÉE** (`FINISHGATE-REJECTED.md`, session
   01:35–01:42 BA équité `comparable` : Δgap **+4,06 ms/image** IC95
   [3,05 ; 5,02], spikes/min 77,9→141,3, p99 66,85→69,65 ms ; compteurs
   `finishgate-mech` absents de la DLL `988f1ec2`). Retirée de la pile ;
   variante « `Finish` tous les N chunks » = étude seule, avec sonde
   buckets vérifiée dans le binaire avant toute session.
3. **`gridanchor`/`timeres`** (dérive de grille vblank ; `timeres-2345`,
   compteur `wake_err_us`).
4. **`vblanksync`** pour nommer la cause de la famille 2 (sonde GVBS1 ≤10 min).
5. **`texbudget-mech` seulement si le compteur `evict` bouge** — uploads
   écartés (`WTEX-CORRELATION.md`) ; `texbudget-2145` gelée hors preuve `evict`.

Retirés de l'ordre actif : tout réfuté (uploads, GC/alloc/I/O, chunk — voir
`SPIKE-FAMILIES-ALL.md` §Réfutations), gelé (section GELÉ) ou rejeté
(`finishgate-fix-0038`). Re-mesure A de
référence ; adoption candidate par candidate sur le verdict nuit. Aucun
empilement avant verdict propre par levier.

**Pile restante (image identique)** : `pipecache` + coût CPU par draw.
`DRAWS-MODEL` : insuffisant pour 100 % ≤33,4 ms (a≈16 ms, σ≈12,5 ms,
xmax≈700 draws vs médiane 966–1071 ; b÷2 ne suffit pas). Retirer des
draws (culling/LOD/fréquence) changerait le rendu : **étude seule sans
accord de Maxime** (`STRATEGY-DRAWS.md`), jamais un réglage runtime.

## À l'exécution (rappels)

- **Verrou (garde de tour)** : aucune session sans `free` du détenteur
  précédent — `tail -n 1 /root/Dev/ps3/console.lock` affiche
  `free … (forge …)` et `fuser` est vide. Le script ouvre `console.lock` en
  `>>` (fd 9, `flock -n`) — ne jamais tronquer (`>` interdit).
- **Alternance GTA/LEGO** : une GTA puis une LEGO, jamais deux instances ;
  LEGO = file séparée (profil lego, réf `a34257f7`), hors de ce plan.
- **16 min maximum** par session (budget protocole 960 s) ; sondes B1–B3 :
  ≤10 min mono-manche.
- **Archivage** : dossier rangé dans `sessions/AAAAMMJJ-HHMM-<tag>` avant la
  session suivante — le script réécrit le sien (`: > session.log`, manches
  écrasées).
- Restauration `c36ba73b` prouvée par md5 relu en flux après chaque manche
  et en trap ; exit 3 ou `restore=FAILED` ⇒ restaurer à la main (commandes
  dans l'en-tête du script) et ne pas relancer.
- Aucun fichier >50 Mo dans `/tmp`, aucun serveur HTTP : tout passe en flux
  (`smbclient`/`curl` du script).
- **Fidélité (superviseur)** : on optimise le runtime, jamais le rendu —
  image identique exigée. Toute piste qui retire des draws (LOD, culling,
  fréquence réduite) est **étude seule** sans accord de Maxime.
