# Journal superviseur — perf-draws

Référence (handover console, DLL c36ba73b) : **19 µs/draw** médian, 46 p90,
69 p99 ; images lourdes 2 224 draws ≈ 33 µs/draw. Ventilation `drawprof2` :
6 µs avant mirror + **15 µs mirror wgpu** ; `bind_for` ~0 ; bind groups 99,3 %
de hits. Cible 2× : **≤ 9,5 µs/draw**.

Base : `04734e67` (= arbre `c36ba73b`), branche `perf-draws` (origin).
Intégration : worktree `.agents/worktrees/perf-integration`.

## Résultats des pistes

| piste | branche | mesure | verdict |
|---|---|---|---|
| état / dédup | `perf/state` (6d686c0c) | memcmp 96 o : 0,0635 µs/draw ; tracker : 0,0632 µs/draw (Δ +0,0003, bruit) | **gain nul**, le memcmp coûte des ns. Parité du hash incrémental prouvée (200 k écritures, 0 échec). À exclure de la combinaison sauf besoin du hash pour un tableau ouvert. |
| passes / clears | `perf/passes` (62d95df3) | une passe vivante par cible ; 40 alternances 30,4→5,3 ms, dense 966→3,1 ms ; correctifs d'ordre et de clears différés, readbacks identiques | **retenue** (le gain D3D12 se voit surtout dans present/submit : 61,5 % du total) |
| mirror par draw | `perf/mirror` (c231b12e/e732ac37) | 16,55 → 8,7 µs/draw (StageU, dummy_view O(1), cache bind, sondes) ; UAF et StageU multi-fenêtres corrigés par audit | **retenue**, ~2× sur le corps du mirror |
| constantes | `perf/const` (bef5f629) | buffers séparés 20,3 → ring+write 12,3 → **ring existant 5,2 µs/draw** (N=44 480, RADV) | **déjà optimal** : ring persistant + stage + un seul `QueueWriteBuffer` par flush. Gain résiduel ≤0,5 µs/draw. Aucun changement runtime proposé. À exclure. |
| hash incrémental | `perf/hash` (5b8ea736) | complet 54–58 ns/état → incrémental 25 ns, lecture 2,4 ns ; **gain ≈0,03–0,05 µs/draw** | **marginal** (0,2–0,3 % des 19 µs). Parité prouvée (3×200 k marches, 0 mismatch). Utile seulement si on remplace le `std::map` par une table ouverte. Pas prioritaire. |
| allocations | `perf/alloc` (6877273e) | **12 → 0 alloc/draw** ; micro-banc 0,54–0,60 → 0,30–0,31 µs/draw | gain ~0,25 µs/draw, réel mais insuffisant seul. Patch `frame_arena.h` + `SmallVector` ; **non compilé avec les vrais en-têtes**, à vérifier. |
| textures / uploads | `perf/tex` (909b2bf2) | lot différé : **5,6 → 4,1 µs/draw** sur le poste copie+barrières (×1,40), N=2 224 BC1 | mesuré sur **RTX 4060 local** (Harbor plein) = hors règle, à refaire. Trouve que les textures neuves cassent la passe (`end_pass` + 2 barrières) : recoupe la piste passes. `PipeKey` : memo 0–3 ns, table ouverte plus lente (89–103 ns). |
| multi-thread / bundles | `perf/mt` (aca763dc) | bundles : **9,37 → 7,28 µs/draw** (×1,29), pixels identiques ; allocations prepare 0,163 → 0,047 µs | l'encodage réel reste séquentiel : `g_regs`/`ring_alloc`/caches globaux. Gain réel ~0,19 µs/draw hors bundles. Build Linux du backend non validé. |
| décodage FIFO | `perf/decode` (62dc0081) | **2,31 → 1,95 ns/méthode** à 4 args ; parité 1 000 099 vérifs, 0 échec | ~0,04 % de la trame : ne peut pas porter l'objectif. |
| index / vertex CPU | `perf/index` (2b5aed4e) | indices 373–476 → 334–422 ns/draw ; attributs 5,12–5,20 → 4,40–4,75 µs/draw ; banc mixte **5,50 → 4,73 µs/draw (×1,16)** | gain réel ~0,8 µs/draw, parité exhaustive (prims 1-10, restart, types 0-7). |
| bind groups | `perf/bind` (f3a40233) | clé string 352 o + map → clé FNV 64 bits : **1,4–1,6 → 0,8–1,1 µs/draw** (N=2 224, RADV) | gain ~0,6 µs/draw. Memo de set inutile en prod (offsets dynamiques changent). Corrige une constante FNV tronquée. |
| pipeline lookup | `perf/pipe` (10c907f1) | 72 → **31 ns/lookup** (identité pure 9 ns) ; 0,16 → 0,07 ms/frame | gain ~0,04 µs/draw. Corrige un bug `slot_for` (trou d'éviction). |
| instrumentation | `perf/instr` (9e450ec4) | overhead on/off **0,042 µs/draw** ; CSV 40 colonnes par frame | réutilisable pour la mesure finale ; pas de gain en soi. |
| chunks de submit | `perf/chunks` | en cours | — |
| bundles inter-frames | `perf/bundles` | en cours | — |
| pipeline CPU/GPU | `perf/frame` | en cours | — |
| cache vertex/index upload | `perf/vertexcache` | en cours | — |
| cache décodage vertex | `perf/vtxcache` | en cours | — |

## Faits établis

- Le handover affirme que la clé `PipeKey` (memcmp 96 octets/draw) est le seul
  levier restant : **mesure = 0,06 µs/draw**, donc ce n'est pas le levier. Le
  coût est dans le travail par appel du mirror et le churn de passes/cibles.
- `check_no_game_conditions` : vert sur la base (296 fichiers hors `game/`).

## Phase 2 — recentrage D3D12 (VM Windows) et bug de clé

- **Bug bloquant trouvé et corrigé** : `PipeKey` a 4 octets de padding de queue
  (92..95) ; `operator==` comparait `sizeof=96` par `memcmp`. Sous clang, le
  padding garde des octets de pile : toutes les comparaisons échouaient, la map
  évincait et recréait les pipelines (2 955 créations / 5 000 draws, map figée à
  68 entrées). Preuve : 12 impressions `pipediff` montrent les 21 champs égaux et
  pourtant `key differs`. Correctif `perf/pipekeyfix` (1d9befb6) : `==` champ par
  champ, `canon_padding()`, plan dédoublonné (624→68).
- **VM RYZEN9-VM** : RX 6600 présente, backend wgpu = **4 (D3D12)**. Config
  `launch284.ps1`: `PS3BASE_NO_VK=1`, `WGPU=1`, `BACKEND=d3d12`, `CHUNK_DRAWS=100`.
  `PS3BASE_WGPU_BG_CACHE` **absent** → cache de bind groups OFF par défaut :
  `bgcrea = 1/draw`, `bind cost create = 20,38 µs/draw`, chunks médians
  4,1 ms/100 draws. Le cache est ON seulement si la variable est posée (source
  L141-151). C'est le premier levier D3D12.
- Capture réelle : 3 frames, 1 150–1 163 draws, **16 passes / 15 changements de
  cible**, 288 textures/frame, 592 UBO uniques pour 4 600 liaisons (7,86× de
  réutilisation), 41 couples de shaders. Max observé sur un run de 600 s :
  1 397 draws/frame (les 2 224 du handover Xbox ne sont pas atteints sous Linux).
- Profil D3D12 du run VM (686 M draws) : `drawprof2` 11 µs avant mirror + 37 µs
  mirror ; `TARGET switch` loggé plafonné à 200 ; switch→chunk médian 11,2 ms.
- Les caches déjà en place (bind groups 99,3 %, ring d'uniformes, mémo
  pipeline) rendent les pistes « état » et « constantes » sans gain mesurable.
  Le facteur 2× ne viendra pas d'eux ; il faut le travail par appel, les passes
  et l'encodage.
- Piège mesuré par `perf/const` : `wgpuInstanceWaitAny` n'est pas implémenté dans
  le `wgpu-native` disponible (panic) ; utiliser `wgpuInstanceProcessEvents`,
  comme le backend existant (`wgpu_backend.cpp:522-525`).
- Quota NAS Harbor saturé par le nombre de bacs : `perf-const` supprimé après
  rapport. Surveiller l'espace avant tout nouveau bac.
