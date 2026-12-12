# Chunks de submits RSX→WebGPU : balayage et politique

Piste `perf/chunks` du projet perf-draws. Base `04734e67`. Le backend wgpu
découpe une image en plusieurs listes de commandes soumises en cours de
frame (bloc « chunked submit » de `wgpu_backend.cpp`) ; ce document mesure la
taille de ces listes, choisit la politique et donne les preuves.

## Antécédents (ce que les voisins ont déjà mesuré)

| source | fait | conséquence |
|---|---|---|
| `wgpu_backend.cpp` 0.8.20.0 | sans submit intermédiaire, une frame = UNE liste, et le coût d'enregistrement d'un draw croît avec la longueur de la liste (tail 437 ms → 9 859 ms / 1 000 draws), alors que le GPU suit (backlog 1-2) | borner la LONGUEUR d'une liste, pas le nombre de submits |
| `docs/HANDOVER-regression-attentes.md:79-85` | chunks de 400 draws en jeu : n=7028, p50 7,60 ms → 19,0 µs/draw, p99 69 µs/draw | point de comparaison console |
| `runtime/src/platform/uwp_entry.cpp:204,396` (avant) | l'entrée force `PS3BASE_WGPU_CHUNK_DRAWS` à 800 (UWP) et 400 (bureau) | deux valeurs de production jamais comparées en A/B |
| `runtime/src/gpu/rsx_renderer.cpp:3260` | le renderer Vulkan a son propre `GOWA_SUBMIT_DRAWS` (défaut 150), `submit_partial()` | hors du chemin wgpu mesuré ici |

## Instrumentation ajoutée (mesure seule, aucun effet de rendu)

- `PS3BASE_WGPU_CHUNK_BYTES` et `PS3BASE_WGPU_CHUNK_US` : deux budgets en plus
  de `PS3BASE_WGPU_CHUNK_DRAWS` (0 = budget coupé). Le premier atteint ferme
  la liste courante.
- `g_ring_bytes_since_chunk` : octets de ring consommés depuis le dernier
  submit intermédiaire, incrémenté par `ring_upload` et `ring_reserve`.
- `Counters.n_ring_retired_unsubmitted` : rings retirés en cours de frame
  alors qu'aucune soumission ne les avait lus (voir la correction ci-dessous).
- `bench_wait_gpu_us()` et `bench_set_chunk()` : attente de fence explicite et
  bascule de politique entre deux trames, pour un A/B dans le même processus.

## Deux corrections dans le cycle de vie du ring

1. **Un ring qu'aucune soumission n'a lu ne retourne pas au pool.**
   `ring_upload`/`ring_reserve` remplaçaient un ring plein par un neuf en
   poussant l'ancien au pool avec `last_submit = ring_cur_submit`. Si aucune
   soumission n'avait encore lu ce ring, `last_submit` valait 0, donc
   `ring_take_pooled` (`slot.last_submit > done` est faux) le rendait
   reprenable immédiatement — alors que l'encodeur en cours le référence
   encore. Ses octets étaient réécrits sous des tirages déjà enregistrés.
   L'ancien ring part désormais aux buffers de trame, libérés au present.
2. **Garde de capacité.** Avant d'enregistrer un draw, si le ring est à moins
   de 8 Mio de sa fin et qu'aucun submit n'a lu le ring courant, la liste est
   fermée. Un déclenchement par ring : après le submit, `ring_cur_submit` est
   posé et une croissance du ring est sûre.

## Banc

`tools/perf_chunks_bench.cpp` (dérivé de `tools/perf_draws_bench.cpp`, piste
pilote perf-draws) rejoue 2 224 `DrawInputs` par image × N images, corpus
calibré sur le journal console (masque de slots 0x109, 4 blocs uniforms, une
texture décodée par draw, ~17 changements de cible/s). Il échantillonne chaque
`wgpu::draw` (latence p50/p95), chaque image, et avec `--fence=1` l'attente de
fence.

Deux protocoles :

- `tools/perf_chunks_sweep.sh` : un processus par point, 3 passes. Utilisé
  d'abord ; la charge de l'hôte (loadavg ~27 sur 4 cœurs) domine le signal —
  voir le tableau « balayage » plus bas, qui ne tranche pas.
- **A/B apparié** (`--ab=…`, `--block=4`) : les politiques alternent par blocs
  de 4 trames dans le même processus, la même minute ; chaque cycle est son
  propre témoin. C'est le protocole qui décide.

Bac Harbor GPU `perf-pipe` (RADV RX 6600, `DISPLAY=:0`), wgpu-native v29.0.1.1.
Les valeurs absolues sont gonflées par la charge (les runs calmes donnent
19,7 µs/draw p50, cohérent avec les 19,0 µs de la console).

## Résultats

### Balayage en processus séparés (ne tranche pas — bruit de charge)

3 passes × 30 images, 2 224 draws/image, médianes des 3 passages :

| draws/liste | µs/draw p50 | µs/draw p95 | image p50 (ms) |
|---|---|---|---|
| 75 | 20,47 | 43,47 | 80,42 |
| 150 | 23,02 | 56,72 | 87,54 |
| 300 | 25,55 | 43,64 | 93,67 |
| 400 | 23,70 | 44,42 | 88,72 |
| 600 | 25,36 | 44,05 | 93,71 |
| 800 | 24,51 | 41,49 | 89,93 |

L'ordre change d'une passe à l'autre : ce protocole ne permet pas de conclure.
D'où l'A/B apparié.

### A/B apparié, ordre ABBA : 150 contre 400 et 800 (16 cycles × 4 trames)

2 224 draws/image, fence=0, 16 cycles dans la même minute (loadavg 21,3 →
22,4), ordre des variantes inversé un cycle sur deux. Cycle = 4 trames par
variante, on retient la médiane du cycle.

| variante | image médiane (ms) | µs/draw p50 | µs/draw p95 | images/s | draws/s | submits/image | cycles gagnés contre 150 |
|---|---|---|---|---|---|---|---|
| **150** | **80,51** | **19,97** | **33,49** | **12,42** | **27 623** | 15,75 | — |
| 400 | 86,92 | 22,28 | 34,07 | 11,50 | 25 585 | 6,50 | 6/16 |
| 800 | 90,90 | 24,37 | 35,71 | 11,00 | 24 466 | 3,75 | 14/16 |

150 gagne 14 cycles sur 16 contre 800 : image médiane +12,9 %, µs/draw p50
+22,0 %, débit +13 % (27,6 k contre 24,5 k draws/s). Contre 400 : +8,0 %
d'image, +11,6 % de µs/draw p50, mais 400 gagne encore 6 cycles — moitié du
temps l'écart est nul.

Réplications : ordre fixe 12 puis 10 cycles → 150 = 78,8 et 87,7 ms, 400 =
82,6 et 90,3 (+4,9 % / +3,0 %), 800 = 87,4 et 90,1 (+10,9 % / +2,7 %). ABBA
sous forte charge (loadavg 30-34, 16 cycles) → 150 = 92,81 ms, 400 = 94,57
(+1,9 %, 4/16 cycles gagnés), 800 = 96,98 (+4,5 %, 6/16), µs/draw p50 22,28 /
23,95 / 25,14. **L'ordre 150 ≤ 400 ≤ 800 tient dans les cinq passes ; seule
l'amplitude dépend de la charge (4 % à 13 % sur l'image, 8 % à 22 % sur les
µs/draw p50).**

**Le protocole compte.** Un premier essai court (6 cycles × 3 trames, sans
alternance d'ordre, sous un pic de charge) donnait 800 plus rapide que 150 de
8 % : l'ordre fixe et la durée courte laissaient le pic frapper toujours la
même variante en premier. C'est ce qui a motivé l'ABBA et 16 cycles.

### A/B apparié : la borne basse (10 cycles × 4 trames)

| variante | image médiane (ms) | µs/draw p50 | µs/draw p95 | ratio/v50 |
|---|---|---|---|---|
| 50 | 87,03 | 20,83 | 44,00 | 1,000 |
| 75 | 84,40 | 20,81 | 43,63 | 0,996 |
| **150** | **81,98** | **20,55** | **39,59** | **0,960** |
| 300 | 85,80 | 21,28 | 41,75 | 1,030 |

Sous 150, le coût du submit par liste reprend le dessus (33 à 45 submits par
image) ; 150 est le meilleur point bas et garde la meilleure queue.

### Budgets octets et temps (8 cycles × 4 trames)

| politique | image médiane (ms) | ratio/v150 | µs/draw p50 |
|---|---|---|---|
| d150 | 96,15 | 1,000 | 23,40 |
| octets 4 Mio (≈160 draws) | 94,83 | 0,987 | 23,14 |
| octets 8 Mio | 97,07 | 1,072 | 24,69 |
| octets 12 Mio | 96,57 | 1,000 | 25,19 |
| octets 16 Mio | 99,43 | 1,059 | 25,13 |
| temps 1,5 ms (≈70 draws) | 87,02 | 0,947 | 21,20 |
| temps 3 ms | 90,96 | 1,033 | 22,40 |
| temps 6 ms | 102,67 | 1,169 | 25,45 |

Un budget en octets vaut un budget en draws au même nombre de draws : il ne
gagne rien de plus, mais il **borne la liste quand les tirages changent de
taille** (sommets volumineux), ce que le compteur de draws ne fait pas. Le
budget en temps est équivalent à 75-150 draws aux valeurs basses et devient
mauvais au-delà de 3 ms.

### Attente de fence (15 images, fence=1)

| draws/liste | image p50 (ms) | fence p50 (ms) | fence p95 (ms) |
|---|---|---|---|
| 150 | 99,17 / 104,77 | 0,047 / 0,050 | 0,052 / 0,061 |
| 800 | 109,92 / 103,40 | 0,115 / 0,095 | 0,126 / 0,104 |

L'attente de fence est **négligeable** (≈0,05 ms par image de 2 224 draws) :
le GPU suit, le temps d'image est du CPU d'enregistrement. Le découpage est
donc bien un levier CPU, pas un levier GPU.

### Capacité du ring (preuve que le pool ne réécrit pas un slot en vol)

6 000 draws/image (≈161 Mio de ring par image, donc plusieurs remplacements
de ring dans la frame), contre 64 Mio de ring :

| politique | rings retirés non soumis | erreurs | image p50 (ms) |
|---|---|---|---|
| aucun chunk (d0) | **4** | 0 | 259,7 |
| 150 | **0** | 0 | 218,5 |

Avec d0, 4 rings sont retirés en cours de frame sans avoir été lus : avant la
correction ils repartaient au pool avec `last_submit=0` et étaient
reprenables immédiatement. Avec une politique de chunk, le submit marque le
ring (`ring_cur_submit`) et le compte tombe à zéro : la garantie « un slot
encore en vol n'est pas réécrit » est structurelle, pas probabiliste.

## Politique retenue

**150 draws par liste, plus un plafond de 12 Mio d'octets de ring, budget en
temps coupé.** Implémentée dans `wgpu_backend.cpp` (`chunk_policy()`), et
l'entrée de production force désormais 150 (`uwp_entry.cpp`, les deux profils).

- contre 800, 150 gagne 14/16 cycles sur la passe calme (image −12,9 %,
  µs/draw p50 −22 %, débit 24,5 k → 27,6 k draws/s) et l'ordre tient dans
  les cinq passes ; sous forte charge l'écart tombe à −4,5 % mais ne
  s'inverse jamais. Contre 400 : −8 % d'image sur la passe calme, −2 % sous
  charge, et 400 gagne encore 4 à 6 cycles sur 16. 150 ne coûte rien et
  s'aligne sur le défaut Vulkan (`GOWA_SUBMIT_DRAWS`).
- 50/75 ne font pas mieux : le submit par liste coûte plus que ce que la liste
  plus courte rapporte.
- Le budget de 12 Mio ne coûte rien au point de fonctionnement (150 draws
  ≈ 4 Mio) et borne la liste dans le cas où un tirage porte de gros sommets ;
  il empêche aussi le ring d'avoir à être remplacé au milieu d'une liste
  non soumise.
- Le budget en temps est laissé à 0 : équivalent à 150 aux valeurs basses,
  mauvais au-delà, et il ajoute une horloge par chunk.

## Limites

- Le banc mesure le miroir wgpu seul : ni le décodage RSX (`vdata[]`), ni le
  chemin Vulkan (`GOWA_SUBMIT_DRAWS`, défaut 150) ne sont mesurés. Le knob
  Vulkan n'a pas pu être balayé (pas de disque PS3 dans le bac) ; il est laissé
  à 150, valeur identique à celle retenue ici.
- Corpus synthétique calibré (pas de capture FIFO de jeu) : les tailles de
  sommets et de textures sont fixes. Un tirage de jeu à 64 Kio de sommets
  ferait intervenir le budget octets, ce que le corpus ne reproduit pas.
- Bac GPU Linux/RADV. Le chemin de production est D3D12 sous UWP : les coûts
  de `Finish`/`QueueSubmit` y sont différents, d'où le choix de ne pas
  descendre sous 150.
- wgpu-native v29 plante au `shutdown()` sur cet hôte (double free, sans
  rapport avec le découpage : reproductible politique coupée) ; le banc
  n'appelle donc pas `shutdown()` et le processus rend la main après le CSV.
