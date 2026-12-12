# Où partent les 25,6 µs/draw du rejeu réel — ventilation de `bind_for`

Base mesurée : branche `perf/linux-wgpu` (`c39deede`), binaire `ps3base-base` et
capture `capture-cutscene.gta` (4 frames, 3 470 draws, max 1 163/frame, 840
textures, 84 Mio de texture, 21,1 Mio de sommets). Bac Harbor `perf-prof`
(Debian 13, 4 vCPU Xeon E5-2690 v4, RADV Radeon RX 6600, `DISPLAY=:0`),
`perf 6.12.121`, wgpu-native **v29.0.1.1** lié statiquement.

Commande : `PS3BASE_WGPU=1 PS3BASE_DRAW_REPLAY=capture-cutscene.gta
PS3BASE_DRAW_REPLAY_REPS=3 PS3BASE_LEDGER_PROBE=1` ; CSV par étape.

> Charge de l'hôte pendant les mesures : `load average` 60-90 (plusieurs bacs en
> parallèle). Les valeurs absolues sont 20-30 % au-dessus de la référence de
> l'équipe (p50 25,6) ; **les écarts appariés** (mêmes conditions, runs à la
> suite) sont la partie solide de ce document.

## 0. Résumé

| question | réponse mesurée |
|---|---|
| coût d'un draw, base | **p50 33,0 µs**, moyenne `draw` 36,8 ; `present` 15,6 en plus |
| dont `bind_for` | **29,4 µs**, soit 89 % de `draw` |
| dont `wgpuDeviceCreateBindGroup` | **24,5 µs/draw** (un groupe NEUF par draw, 44 entrées) |
| dont construction des 44 entrées + uniformes | 4,5 µs (uniformes 2,8 inclus) |
| `key` et `set` du CSV | 0,00 — le cache est désactivé, la clé n'est pas calculée |
| postes hors `bind_for` | `present` 15,6 (dont 4,95 % destruction des groupes, 8,6 % rejeu d'encodage, 5,1 % `write_buffer`), `ring_upload` 5,3 %, `pipeline_for` 2,2 % |
| avec le cache de bind groups déjà présent (`PS3BASE_WGPU_BG_CACHE=1`) | **p50 12,2 µs** (−20,8, −63 %), `bind` 7,1 |
| instructions retirées par le cache | 140,7 k → 85,9 k par draw |

## 1. Ce que le CSV compte, et ce qu'il ne compte pas

| colonne | contenu réel |
|---|---|
| `stage_bind_us` | tout `bind_for`, **y compris la création du groupe** |
| `stage_uniform_us` | les 4 `ring_reserve` + copie dans le tampon stage |
| `stage_units_us` | `bind_for` depuis son entrée jusqu'à la fin des 20 paires — **inclut `uniform`** (double comptage assumé, `wgpu_backend.cpp:3717`) |
| `stage_upload_us` | `upload_texture` seulement (0,03 µs en régime, 29 µs/appel au démarrage) |
| `stage_key_us` / `stage_set_us` | clé de cache et `SetBindGroup` — **0 parce que `bg_cache_enabled()` est faux** : le bloc `bkey` (ligne 3772) n'est jamais exécuté |
| `stage_present_us` | `present_frame()` : `Finish` + `Submit` + `release_frame_buffers` + `stageu_flush` |
| **`wgpuDeviceCreateBindGroup`** | **dans aucune colonne** : seulement la ligne de log `bind cost: create`, `wgpu_backend.cpp:3902` |

C'est le point central : le CSV ne permet pas de fermer le budget. La ligne de
log, elle, le ferme à 0,2 µs près :

```
bind_for 29,4 = create 24,5 (log) + units 4,5 (CSV, uniform 2,8 inclus) + set 0,3
```

## 2. Ventilation de la création (29,13 % des échantillons du process)

`perf report --call-graph dwarf` sur 40 répétitions (9 k échantillons ; 23 k
en `--call-graph fp`, dont 25 % de chaînes non résolues) :

| % du process | symbole / étape |
|---|---|
| 29,13 | `wgpu_core::device::resource::Device::create_bind_group` |
| 8,25 | `wgpu_hal::vulkan ... create_bind_group` (dont `DescriptorAllocator::allocate` 1,72) |
| 4,92 | `create_texture_binding` — **20 appels par draw**, dont `grow_one`/`realloc` |
| 2,27 | `create_sampler_binding` — 20 appels par draw, `realloc` 1,16 |
| 1,48 | `wgpu_core::weak_vec::WeakVec::push` |
| 1,33 + 1,16 | `RawVec::grow_one` (vecteur d'entrées, autre vecteur) |
| 1,24 | `create_buffer_binding` (dont `hashbrown` rehash 0,49) |
| 1,23 | **tri stable des entrées** (`driftsort`), par création |
| 0,62 / 0,58 / 0,55 | `indexmap::get_index_of`, `Vec::from_iter`, `drop Cow<[BindGroupEntry]>` |

Deux lectures. D'abord **la création est proportionnelle au nombre d'entrées** :
20 `create_texture_binding` + 20 `create_sampler_binding` + 4
`create_buffer_binding` = 44, dont ~10 % du process en `malloc`/`realloc`/
`cfree` (chaque binding pousse dans un `Vec` qui grandit d'un élément à la fois).
Ensuite **le layout déclare 44 entrées pour tous les draws**, alors qu'un draw
du rejeu n'échantillonne qu'une à trois unités (`mask 0x1` dans les menus) : 8
des 44 entrées (16..19 et leurs samplers) sont toujours le dummy magenta
(`wgpu_backend.cpp:3683-3691`).

Micro-banc indépendant, même wgpu-native, même carte, même layout que le miroir
(4 uniformes + paires texture/sampler), 3 000 créations × 4, médiane de 3
exécutions (`docs/perf/csv/rejeu-bench-bindgroup.txt`) :

| entrées | µs/création |
|---:|---:|
| 44 (layout actuel) | **29,9** |
| 36 (sans les 8 paires vertex) | **17,2** |
| 24 (4 ubo + 10 paires) | **11,6** |
| 12 (4 ubo + 4 paires) | **6,2** |
| 8 (4 ubo + 2 paires) | **4,7** |

## 3. Les postes hors `bind_for`

| % du process | poste | où |
|---|---|---|
| 8,64 | `Finish` → `encode_render_pass` | `present` : rejeu des 868 draws, `flush_bindings` 2,75, `set_bind_group` core 1,72, `register_init_action` 1,10 |
| 5,09 | `wgpuQueueWriteBuffer` | `present` : le flush du tampon stage (une écriture par frame) |
| 4,95 | `release_frame_buffers` | `present` : `wgpuBindGroupRelease` → `destroy_bind_group` → `gpu_descriptor::free` (1,28) — détruire les 868 groupes de la trame |
| 5,28 | `ring_upload` | `draw` : copie des sommets/indices dans le ring |
| 3,55 | `rep stos` (memset) | `std::vector<unsigned char>::_M_default_append` : `g_stageu.buf.resize()` zéro-remplit les octets neufs (2,0 % depuis `bind_for`, 1,3 % depuis `ring_upload`) |
| 2,21 | `pipeline_for` | `draw` : recherche pipeline (création 1,9 % au démarrage seulement) |
| 1,31 | `wgpuQueueSubmit` | `present`, dont 0,33 d'`ioctl` amdgpu |
| 8,83 | fautes de page | dont `do_anonymous_page` 2,89 : les allocations neuves de wgpu |

## 4. Moyens matériels (perf stat, 20 répétitions, 72 870 draws)

| compteur | base | cache ON |
|---|---:|---:|
| instructions / draw | **140 700** | **85 900** |
| IPC | 1,07 | 0,81 |
| cache-misses | 49,8 M (683/draw) | 66,2 M (908/draw) |
| cache-references | 180 M | 206 M |
| fautes de page | 223 k | 274 k |

Le cache retire **54 800 instructions par draw** : c'est la mesure
indépendante de la machine qui confirme le poste. Les cache-misses montent au
contraire de 33 % : la clé du cache actuel est une `std::string` de 352 octets
(`bkey`, `wgpu_backend.cpp:3772`) dans une `std::map`, qui coûte plus de cache que
la création qu'elle évite — d'où l'intérêt de la clé 64 bits de `perf/bind`.

## 5. Cinq recommandations, par gain attendu

1. **Activer le cache de bind groups par défaut** (`wgpu_backend.cpp:150`,
   `:3151`, `:3772-3800`, `:3902-3906`). Mesuré dans ce rejeu, runs appariés :
   **−20,8 µs/draw, p50 33,0 → 12,2 (−63 %), 54,8 k instructions/draw en moins**.
   C'est **déjà couvert** par `perf/mirror` (16,55 → 8,4-9,2 µs/draw) et par le
   drapeau existant. Deux préalables : `hasDynamicOffset` doit être **toujours**
   vrai (aujourd'hui conditionné par l'env, donc le layout dépend du mode et un
   pipeline créé dans un mode est invalide dans l'autre) ; et la clé doit porter
   les 4 tailles de blocs uniformes (cf. `perf/mirror`). Le verrou est
   documenté ligne 100 : sur D3D12, 0.8.15.0 avait mesuré 10,1 ms/draw de
   `SetBindGroup` avec offsets dynamiques — le drapeau doit devenir une
   capacité du backend, pas une variable d'environnement globale.
2. **Retirer les 8 entrées vertex toujours factices** (16..19 et leurs
   samplers) du layout (`:3165-3179`) et de la boucle (`:3683-3691`), après
   vérification qu'aucun SPIR-V de vertex ne les déclare. Micro-banc :
   44 → 36 entrées = **29,9 → 17,2 µs, soit −12,7 µs/draw** tant que la création
   est sur le chemin chaud. En régime cache, ne concerne que les 0,7 % de miss.
3. **Variantes de layout par masque de textures** (déclarer seulement les paires
   réellement liées) : **−18,8 µs/draw à 24 entrées, −23,6 à 12** (micro-banc).
   Coût : `PipeKey` doit inclure le layout (`:2xx-2xx`, `pipelines`), donc une
   pipeline par variante. À réserver au cas où (1) resterait impossible sur
   D3D12, où la création reste le seul poste.
4. **Tampon stage des uniformes** (`:298-306`, `:630-631`, `:3497`) : remplacer
   `buf.resize()` (qui zéro-remplit, 3,55 % du process en `rep stos`) par
   `reserve()` + taille logique, et supprimer le double passage
   copie→`QueueWriteBuffer` (5,09 %) en écrivant dans un buffer persistant
   mappé. **−3,5 à −3,8 µs/draw** au total, dont la moitié profite aussi au
   mode cache (le flush reste par frame).
5. **Vecteurs alloués par draw** (`be`, `dyn`, `bkey` : `:3434-3435`, `:3440`,
   `:3772`) : `malloc` 1,47 + `realloc` 1,54 + `cfree` 1,16 + fautes de page
   2,89 % ≈ **−1,5 à −2 µs/draw** en les passant en `thread_local` de taille
   fixe (44 entrées max, 4 offsets) et en supprimant la clé `std::string`.
   Recoupe `perf/alloc` (12 → 0 alloc/draw) et `perf/bind` (clé 64 bits).

Postes **déjà couverts**, à ne pas re-mesurer : la clé et le `SetBindGroup`
(`key`/`set` = 0 tant que le cache est off ; avec cache, 0,17 + 0,02 µs/draw,
soit le gain de `perf/bind` ≤ 0,1 µs/draw) ; les 8 `SetVertexBuffer` de
`perf/vslots` (le profil ne voit que 0,25 % de `set_vertex_buffer` ; le coût réel
est le `memcpy` de `ring_upload`, 5,3 %, que `vslots` ne supprime pas) ; les
uniformes (`perf/const`, ring + un write, déjà en place) ; les allocations
serveur `perf/alloc` (recoupé par la recommandation 5).

## 6. Limites

- **Charge hôte** 60-90 : p50 varie de ±10 % entre deux runs identiques. Les
  deltas appariés (base puis cache, à la suite) sont fiables ; les valeurs
  absolues ne le sont pas. Un run de contrôle à charge basse rejouerait
  volontiers ces chiffres.
- **La sonde `PS3BASE_LEDGER_PROBE` ne coûte rien de mesurable** : p50 33,0
  avec sonde contre 33,2 sans (3 répétitions, même binaire). Les répétitions
  tardives d'un run long descendent à 29 µs, effet de chauffe et de charge, pas
  de la sonde. Le « 25,6 µs/draw » de la référence vient donc de conditions
  d'hôte plus calmes que celles-ci, pas d'une instrumentation différente.
- **Le rejeu n'est pas le monde chargé** : 4 frames, 1 163 draws max, masques de
  textures des menus (`0x1`). Un draw du monde échantillonne plus d'unités, donc
  les recommandations 2 et 3 y gagnent davantage, et le coût par entrée réelle
  augmente.
- **`drawprof` est inutilisable** : il imprime `pipeline 0,345 ms/draw` là où
  `perf` mesure 2,2 % du process (~1 µs/draw) et où le ledger mesure 34,5 µs
  pour tout le draw. Ne pas s'appuyer sur cette ligne.
- **Chaînes d'appel** : `--call-graph fp` laisse 25 % de chaînes `[unknown]`
  (0x0) et ne permet pas d'attribuer les enfants ; les pourcentages de ce
  document viennent du run `--call-graph dwarf` (40 répétitions, 155 Mio de
  perf.data, 9 k échantillons), dont le p50 reste dans la même enveloppe que le
  run fp (32,7 contre 34,9 au même point).
- **D3D12 non mesuré** : tout ceci est RADV. Les recommandations 1 et 3 ont un
  historique D3D12 défavorable (10,1 ms/draw, 0.8.15.0) qu'il faut re-tester
  avant de porter le drapeau sur console.

## 7. Reproduire

```bash
export PS3BASE_WGPU=1 DISPLAY=:0 PS3BASE_DRAW_REPLAY=capture-cutscene.gta
PS3BASE_DRAW_REPLAY_REPS=3 PS3BASE_LEDGER_PROBE=1 \
  PS3BASE_DRAW_REPLAY_CSV=csv-rejeu-base.csv ./ps3base-base
# puis, pour le profil :
perf record -F 999 -g --call-graph dwarf -o perf.data -- ./ps3base-base
perf report -i perf.data --stdio --no-inline -g graph,caller --sort sym
```

CSV joints : `docs/perf/csv/rejeu-base.csv`,
`docs/perf/csv/rejeu-bgcache.csv`,
`docs/perf/csv/rejeu-base-chunk256.csv`,
`docs/perf/csv/rejeu-bgcache-chunk256.csv`,
`docs/perf/csv/rejeu-stat.csv`,
`docs/perf/csv/rejeu-symboles.csv`,
`docs/perf/csv/rejeu-bench-bindgroup.txt`.
