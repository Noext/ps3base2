# Cache de cibles du mirror : ce qu'il rapporte, et ce qu'il ne coûte plus

Piste **perf-draws / cibles**, base `04734e67`, branche `perf/targets`.
Question posée : `make_targets()` recrée-t-il les textures et les vues de cible
à chaque changement de cible, et combien cela coûte-t-il par trame ?

Réponse mesurée : **non, plus depuis 0.8.20.** Les cibles sont gardées pour la
session, une par surface invitée et par zeta. Après l'amorçage, le code de
`04734e67` crée **0,000 texture de cible par trame**. Le coût qui reste à un
changement de cible est la fermeture/réouverture de passe, pas une allocation.

## Antécédents

| source | ce qui est déjà établi | où |
|---|---|---|
| `1a7e7e61` (branche xbox, 0.8.20) | « cibles en cache, listes bornées » : une cible par surface, gardée | `runtime/src/gpu/wgpu_backend.cpp` |
| 0.8.284.0 | une image depth par zeta (`DepthKey`) : deux zeta 1280x720 ne partagent plus la profondeur | `wgpu_backend.cpp:781` |
| `HANDOVER-regression-attentes.md:128-133` | `make_targets` ferme la passe à chaque changement ; ~17 changements de cible/s, ~13 clears pleine surface/s | `unifie-drain-work/docs/` |
| `57ce1cda` (`perf/passes`, non mergée) | passes vivantes par cible, clears différés en loadOp — **piste voisine**, non touchée ici | branche `perf/passes` |

## Ce que fait le code au départ

- `TargetKey` = `(offset, main, format couleur, format depth, largeur, hauteur)`
  → `g_targets` ; `DepthKey` ajoute `(zeta_offset, zeta_main)` → `g_depths`.
  Les deux maps vivent jusqu'à `shutdown()`.
- Chemin « clé connue » de `make_targets` : `end_pass()`, `make_depth()` (qui ne
  crée rien si le zeta est connu), recopie des champs. **Aucune création.**
- `loadOp` : `Clear` **une seule fois**, à la création d'une surface neuve (une
  texture non initialisée ne peut pas être chargée par WebGPU) ; `Load` ensuite
  (`begin_pass`) ; `clear()` du jeu efface selon le masque RSX, et seulement lui.
- Risque « passe en vol » : une cible n'est jamais recyclée pour une autre
  surface. Elle est réécrite par la trame suivante sur la **même** file, donc
  après le `QueueSubmit` de la trame précédente (`present_frame`), et jamais
  pendant qu'une autre passe la lit.

## Ce que le commit ajoute

1. **Compteurs de durée de vie des cibles** (`wgpu_backend.cpp:801-841`) :
   textures couleur, images depth, vues, octets, passes de clear, `make_targets`
   hit/miss et leur temps. Ajouts uniquement sur les chemins froids.
2. **Publication** : `PS3BASE_TARGET_PROBE=n` → une ligne toutes les `n` trames
   (`target_report`, `wgpu_backend.cpp:2926`) et une à l'arrêt, avec
   `creations/frame`, `octets/frame`, `make_targets` moyen. Muet par défaut.
3. **Correctif** : `shutdown()` libérait `g.color_view`/`g.color` et
   `g.depth_view`/`g.depth` une seconde fois (ce sont les handles de la cible
   courante, déjà libérés par les boucles `g_targets`/`g_depths`). Mesuré :
   `malloc_consolidate(): unaligned fastbin chunk detected` à chaque arrêt du
   banc. Les quatre releases en double sont retirées (`wgpu_backend.cpp:5801`).
4. **Preuve** : `tools/perf_targets_check.cpp`, cible CMake `perf_targets_check`.
5. **Portabilité** : `wgpu_backend.cpp` appelait `GetModuleHandleW`/`HMODULE`
   (DRED) et construisait la sonde `SondeMode` (API Win32) sans `#ifdef _WIN32`.
   La base ne compilait donc pas sur Linux dès qu'un binaire liait ce fichier ;
   les blocs sont maintenant gardés, ce qui rend la preuve reproductible.

## Utilisation en jeu

Une ligne toutes les 120 trames, dans `ps3base.log` :

```
PS3BASE_TARGET_PROBE=120
I ... targets: probe periodic: frames 240 | make_targets hit 5120 miss 12
      (mean 0.90 / 88.00 us) | creations/frame color 0.050 depth 0.050
      views 0.100 | clears/frame 0.050 | allocated 21.09 MiB (92160 B/frame)
```

Si `creations/frame` tombe à 0,000 après les premières secondes, la prémisse est
fausse en jeu aussi ; s'il reste non nul, c'est que la taille, le format ou le
zeta de la clé changent, et la ligne le dit sans instrumentation supplémentaire.

## A/B, même banc, même minute

Banc `perf_draws_bench` (piste banc, non commitée ici), mode GPU RADV,
2 224 draws/trame, `--switch-every=53` (≈ 42 alternances/trame), 30 trames,
5 répétitions, 5 tours **alternés** cache/nocache. Charge machine relevée :
23 → 32 (jeu 1, chiffres de cibles) et 30 → 77 (jeu 2, temps de trame).

Deux variantes, même source, un `#ifdef` de mesure près :

- **cache** = le code livré (`04734e67` + sonde) ;
- **nocache** = la prémisse de la mission, rendue vraie pour la mesure : à chaque
  changement, la cible en cache est détruite puis recréée (variante **non
  commitée**, reproduite par le bloc `PS3BASE_TARGET_NOCACHE`).

| grandeur (par trame) | nocache | cache (code livré) |
|---|---|---|
| créations couleur | **42,007** | **0,020** (3 en 151 trames, amorçage) |
| créations depth | **42,007** | **0,020** |
| vues créées | **84,013** | **0,040** |
| passes de clear d'amorçage | **42,007** | **0,020** |
| octets alloués | **309,7 Mo** | **146 Ko** |
| `make_targets` hit / miss | 0 / 6 343 | 6 340 / 3 |
| coût moyen d'un switch | **41,9 µs** (miss) | **0,86 µs** (hit) |
| coût `make_targets`/trame | **1,76 ms** | **0,036 ms** |
| `draw_total` (µs/draw, 5 tours) | 37,02 | 34,70 (identique dans le bruit) |
| temps de trame (paires adjacentes) | +2,9 % à +18 %, **médiane +5,7 %** | référence |

Le `draw_total` ne bouge pas parce que, dans ce banc, les changements de cible
sont émis par `clear()` (hors du mur mesuré par `draw()`) : la comparaison
utile est le temps de trame complet, mesuré autour de
`clear + draws + present`. La pénalité sans cache dépasse les 1,76 ms de
`make_targets` parce que 309,7 Mo/trame sont aussi alloués **et détruits**.

En jeu, à ~17 changements de cible/s, la même arithmétique donne
0,28 switch/trame × 41,9 µs ≈ **12 µs/trame** : ce poste n'explique ni les
19 µs/draw ni les gels de 675 ms. Le gel est la fermeture/réouverture de passe
et le clear (piste `perf/passes`), pas la création de textures.

## Preuve d'équivalence (readback FNV-1a)

```
$ PS3BASE_WGPU=1 DISPLAY=:0 build-bench/perf_targets_check
perf_targets_check: surfaces 0xdc8000 / 0xa44000, zeta 0x300000 / 0x114c000, 1280x720
A trame 1 (clear rouge)                        1280x720 fnv c354eab5e75da383 texel 00 00 ff ff
B trame 1 (clear vert)                         1280x720 fnv 3b8b735280918383 texel 00 ff 00 ff
A trame 2 (Load, doit rester rouge)            1280x720 fnv c354eab5e75da383 texel 00 00 ff ff
B trame 2 (Load, doit rester vert)             1280x720 fnv 3b8b735280918383 texel 00 ff 00 ff
A trame 3 (clear bleu)                         1280x720 fnv 1e5b2d8f57332383 texel ff 00 00 ff
A trame 4 (clear vert, zeta 2)                 1280x720 fnv 3b8b735280918383 texel 00 ff 00 ff
A trame 5 (Load zeta 1, doit rester vert)      1280x720 fnv 3b8b735280918383 texel 00 ff 00 ff
PASS  toutes les lectures ont abouti
PASS  deux surfaces de meme taille = deux textures (FNV differents)
PASS  A garde son contenu apres une trame et un passage sur B
PASS  B garde son contenu apres une trame et un retour depuis A
PASS  un clear sur une surface en cache ecrit bien le nouveau contenu
PASS  changer de zeta ne touche pas la couleur (retour zeta 1 intact)
PASS  premier texel identique pour A entre trame 1 et trame 2
perf_targets_check: PASS (0 echec(s))
```

Ce que chaque assertion couvre :

- **surfaces distinctes** : deux invitées 1280x720 (0xdc8000, 0xa44000) restent
  deux textures (FNV différents) — pas d'aliasing par la taille ;
- **surface partagée, deux trames** : A est effacée en rouge, B en vert, puis on
  revient sur A et B avec `loadOp Load` (mask 0) : les FNV sont **identiques** à
  ceux de la première trame, donc la texture a survécu au passage sur l'autre
  cible et à la soumission intermédiaire ;
- **loadOp** : un clear sur une surface en cache écrit bien le nouveau contenu
  (bleu ≠ rouge) ;
- **deux zeta, une couleur** : changer de zeta puis revenir sans clear laisse la
  couleur intacte (le split `DepthKey` ne recrée pas la cible couleur).

## Risques

- **Passe en vol** : aucune cible n'est recyclée pour une autre surface, donc pas
  d'écriture dans une texture qu'une passe en vol lirait. La réécriture d'une
  cible par la trame suivante est ordonnée par la file unique.
- **Variante nocache** : mesure seulement, elle détruit la cible avant de la
  recréer et laisse `g_cur_*_key` à `nullptr` ; elle ne doit jamais être livrée.
- **Mémoire** : le cache est non borné par construction (une entrée par surface
  invitée rencontrée). Le compteur `allocated` publié par la sonde est là pour
  le rendre visible ; aucune éviction n'est ajoutée (elle perdrait le contenu).

## Limites et blocages rencontrés

- Pas de capture GTA réelle dans le bac (pas de disque PS3) : le rejeu est le
  corpus synthétique du banc, calibré sur les tailles du journal console.
- Le SPIR-V inline du banc est rejeté par wgpu-native v29/naga
  (`invalid word count`) ; les mesures ont utilisé des modules compilés par
  glslang (`BENCH_VS_SPV`/`BENCH_FS_SPV`, correctif de banc non commité).
- Le corpus synthétique liait sa texture d'unité 0 à l'offset de la cible
  (0x300000) : WebGPU refuse une texture à la fois RESOURCE et COLOR_TARGET.
  Offset déplacé à 0x800000 dans le banc (correctif non commité).
- Charge machine 23 → 77 pendant les mesures : les chiffres de cibles (compteurs
  directs) sont stables ; les temps de trame sont donnés en paires adjacentes.
