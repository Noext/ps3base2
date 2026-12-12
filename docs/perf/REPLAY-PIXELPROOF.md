# Preuve pixel du rejeu `capture-cutscene.gta` — base76 vs bindlayout-clean

Capture `capture-cutscene.gta` (md5 `b672331bbd4f67fd43fab9970e081783`),
4 frames, 3470 draws (max 1163/frame), 840 textures. Comparaison :
`perf/base76` `0db9c388` (+ hook `e0f1459a`) contre
`perf/bindlayout-clean` `6613a56c` (+ hook `2613a3b6`). Le hook est
identique sur les deux branches ; le seul delta entre elles est le
commit bindlayout.

## Hook

Dans `runtime/src/gpu/draw_capture.cpp` (`replay_capture`, branche
`perf/replay-pixelproof` / `perf/replay-pixelproof-bl`), après la rep
mesurée et sa ligne CSV — donc hors temps mesuré — le hook appelle
`gpu::wgpu::capture_ppm()` (readback synchrone de la cible couleur
finale, 1280×720), puis calcule un FNV-1a 64-bit sur les octets pixels
du PPM (en-tête sauté). Ligne de log :

```text
replay pixel proof: frame=<rep>/<frames> fnv=<16 hex> bytes=2764800 ppm=<path>
```

Activation par variables d'environnement (kill-switch : tout absent =
comportement actuel, aucun readback) :

| Variable | Effet |
|---|---|
| `PS3BASE_DRAW_REPLAY_PPM=<path>` | dump PPM après la 1re rep mesurée |
| `PS3BASE_DRAW_REPLAY_PPM_EACH=1` | dump à chaque rep (`<path>_rep<N>.ppm`) |
| `PS3BASE_DRAW_REPLAY_FNV=1` | FNV à chaque rep, même sans PPM (dump temporaire supprimé) |
| `PS3BASE_DRAW_REPLAY_REPS=<n>` | nombre de reps (défaut 5) |

Un dump échoué rend le processus rc=2. `tools/ppm_diff.py` compare deux
PPM (FNV de chacun, pixels différents, erreur max/moyenne) ; seuils
stricts par défaut (0 pixel différent).

## Procédure (bac Harbor GPU)

Suite exécutée dans le bac Harbor `replay-pixelproof` (RX 6600, RADV),
binaires construits dans le bac (md5 `427177991edfdb0578909bac69789742`
base, `bdfff3fb5efc2aacd19016c4c560b7a5` bl), adaptateur vérifié dans
chaque log (`AMD Radeon RX 6600 (RADV NAVI23)`, backend Vulkan, pas
llvmpipe). Trois processus frais par binaire, 3 reps chacun :

```text
DISPLAY=:0 PS3BASE_DRAW_REPLAY=<capture> PS3BASE_WGPU=1 \
  PS3BASE_WGPU_BG_CACHE=1 PS3BASE_WGPU_BACKEND=vulkan \
  PS3BASE_DRAW_REPLAY_REPS=3 [PS3BASE_DRAW_REPLAY_PPM=… PS3BASE_DRAW_REPLAY_PPM_EACH=1] \
  [PS3BASE_DRAW_REPLAY_FNV=1] ./ps3base
```

Modes : `off` (rien), `on` (PPM_EACH + FNV), `fnvonly` (FNV seul).
Les PPM restent dans le bac (`/root/pp-out-{base,bl}/`) ; seuls md5 et
diffs sont rapatriés ici.

Note fenêtre de mesure : `sandbox_measure_claim` a été demandé avant
les replays mais refusé — la fenêtre était détenue par `perf-alloc`.
La preuve pixel ne dépend pas des cœurs réservés ; les temps du bac
ci-dessous sont donc indicatifs seulement (enveloppe off/on/fnvonly),
pas une mesure réservée.

## Résultats (RX 6600 / bac Harbor)

FNV identiques base ↔ bl à chaque rep, md5 PPM identiques :

| rep | FNV-1a (base = bl) | md5 PPM (base = bl) | diff base↔bl |
|---|---|---|---|
| 0 | `6b085c4656fedda4` | `a68af0b7ae5a1a1f0de76dc3eec968ef` | 0/921600 px |
| 1 | `f9020561af70bede` | `a605678453a48ee31dac0a46a0b7608b` | 0/921600 px |
| 2 | `9444b88f2dc163a6` | `ca0d1258f04facc5458ec9bdd372c486` | 0/921600 px |

`ppm_diff.py` strict (0 pixel, erreur 0) : `IDENTICAL`, rc=0, aux
trois reps. Contrôles : `off` produit 0 ligne « replay pixel proof »
(kill-switch vérifié) ; `fnvonly` reproduit les mêmes FNV que `on` aux
cinq processus des deux binaires ; les 6 PPM sont 100 % non-noirs
(921600/921600). p50 par draw dans la même enveloppe off/on/fnvonly
(≈7,1 µs/draw, bac non réservé — indicatif).

Verdict : sur cette capture et ce chemin de rejeu, le delta
bindlayout-clean (`6613a56c`) est **pixel-identique bit à bit** à
base76 (`0db9c388`).

## Historique noext (RTX 4060 / noext, relatif seulement)

Avant la règle « plus aucun ps3base sur noext », 3 processus base76
réussis sur noext (off / on / fnvonly, rc=0, readback 1280×720
100 % non-noir) : FNV rep0 `e30be1d537c46f3e`, rep1 `927937b05c66a04f`,
rep2 `fb6aa3ec211c618a` ; md5 PPM rep0
`cdc644508eb330f970b4c08cb72eb270`, rep1
`d3d5d95cb9d2584df29a1cb952489bff`, rep2
`3e5ab1a19fe3183934a337063fc0fd83`. 0 manche bindlayout sur noext
(tentatives en échec de configuration, aucun binaire). Ces chiffres
ne valent qu'en relatif sur cette machine (même capture, même
processus A/B) ; la preuve définitive ci-dessus est celle du bac.

## Limites

- Le dump est celui de la **frame finale de chaque rep** (cible après
  le dernier `present_frame()` de la rep), pas une comparaison
  frame par frame.
- À rep d'indice égal le rendu est stable entre processus, mais
  d'une rep à l'autre le même binaire diffère déjà : rep0 vs rep1 =
  10 px (0,0011 %), rep0 vs rep2 = 13 px, erreur max ±1 LSB (même
  phénomène sur noext : 10/14/5 px). Comparer **toujours au même
  indice de rep** ; un seuil strict à 0 échoue même pour le même
  binaire entre reps différentes.
- Une seule capture (cutscene), un seul backend mesuré par machine
  (Vulkan/RADV dans le bac ; historique RTX 4060 relatif sur noext).
  Rien n'est prouvé pour D3D12/Windows ni pour d'autres scènes.
- Les temps du bac Harbor n'ont pas bénéficié de cœurs réservés
  (fenêtre détenue par `perf-alloc` au moment des replays).

Suite (3 reps × off/on/fnvonly × 2 binaires) entièrement dans le bac
Harbor GPU `replay-pixelproof` ; aucun `ps3base` lancé sur noext
depuis la règle du superviseur (`pgrep -x ps3base` vide, vérifié).
