# perf/uniform — coût réel des 4 blocs uniformes par draw (base 04734e67)

## Antecedents (mesures deja prises, ne pas re-deriver)

| mesure | source | chiffre |
|---|---|---|
| coût median par draw GTA | HANDOVER §2 | 19,0 us/draw (p50) |
| `t_bf_uniform_us` (4 blocs) | HANDOVER §2, 11 890 053 appels | **0 us** |
| banc constantes (GPU) | `perf/const` bef5f629, Harbor RADV | ring+stage+flush 5,2 us/draw ; CPU seul copies 0,4-1,0 |
| chemin draw wgpu | `perf/mirror` 5a750c03, ledger | uniform ~23 us/draw cumule (sondes actives) |
| reutilisation de slot | 0.8.134.0 creee, 0.8.142.0 desactivee (`if(false&&...)`), 0.8.195.0 stockage supprime | ecran noir jamais attribue |

## Le desaccord tranche par la mesure

`t_bf_uniform_us` accumule des durees tronquees en microsecondes
entieres par appel (`duration_cast<microseconds>`, wgpu_backend.cpp
:3506 base). Un bloc uniform de 4 copies + 4 reserves < 1 us/draw y
vaut **0** : le « uniform 0 us » du handover est un artefact de
troncature, pas une mesure. La sonde nanoseconde de cette piste
(`PS3BASE_UNIFORM_PROBE`, defaut off) donne, sur le vrai
`wgpu::draw` (banc `perf_mirror_bench`, Harbor RADV RX 6600,
17 792 draws mesures, blocs aux tailles reelles) :

| sous-etape (par draw) | varying | identical |
|---|---|---|
| reserve ring (4 blocs) | 0,10 us | 0,14 us |
| copie tampon stage (4 blocs) | 2,15 us | 2,73 us |
| sonde reutilisation (memcmp) | 0,10 us | 0,14 us |
| **total uniform** | **2,35 us** | **3,00 us** |

Soit ~2,3-3,0 us/draw de travail reel — ni 0 (handover, artefacts
de troncature) ni 5,2 (banc `perf/const`, qui incluait un submit par
draw dans sa variante iv). Le poste **depasse 0,2 us/draw** : il
existe, mais il ne suffit pas a lui seul pour la cible 9,5 us/draw
(19 -> 9,5) ; il en vaut au plus ~1,5 us/draw quand la reutilisation
frappe.

## Chemin actuel (fichier:ligne, base 04734e67)

- RSX -> `win.uniform[0..3]` : rsx_renderer.cpp:4315-4322 (VP 7488 o
  `g_vp_constants` :381, VS 64 o :3660, FP `lits` :3674-3684,
  FS 112 o :3686-3713). Le backend recoit les pointeurs ; il ne
  reconstruit rien.
- WebGPU `bind_for` : wgpu_backend.cpp:3434-3505 — pour chaque bloc :
  `ring_reserve(size, bgc?8160:0)` puis copie dans `g_stageu` (:3487).
  La reutilisation de slot (`UniCache` 0.8.134) est morte :
  `if(false&&...)` :3466, stockage retire en 0.8.195.
- `StageU` etait un `std::vector` : chaque `resize(need)` zero-fillait
  le trou d'alignement (fenetre 8160 o en BG_CACHE) avant le memcpy.

## Changements (cette piste)

1. `StageU` manuel (ptr/cap/size, `place()` sans zero-fill) :
   seuls les octets utiles sont copies ; les trous du bloc verse ne
   sont lus par aucun binding. Echec d'alloc -> repli WriteBuffer
   direct (memes octets, meme offset). wbody : rn `ring_upload`.
2. Sonde ns gatee `PS3BASE_UNIFORM_PROBE` (reserve/stage/probe +
   compteurs hit/miss/octets), exposee via `uniform_stats()`.
3. Reutilisation de slot gatee `PS3BASE_UNIFORM_REUSE` (defaut OFF) :
   `memcmp` complet sur les octets utiles, invalidation par trame et
   par changement de ring, jamais de reecriture d'un offset deja
   soumis (ring recycle seulement apres `release_frame_buffers` +
   fence du pool). Desactivee : comportement de la base, octets
   identiques.

## Resultats A/B (Harbor RADV, meme minute, charge ~45)

| variante | p50 draw | uniform sonde | readback FNV |
|---|---|---|---|
| varying, sonde | 8,66 us | 2,35 us/draw | b8d44cde73ae5ce5 |
| identical, sonde, reuse OFF | 11,37 us | 3,00 us/draw | b8d44cde73ae5ce5 |
| identical, sonde, reuse ON | 8,06 us | 1,54 us/draw | **b8d44cde73ae5ce5** |
| varying, sonde, reuse ON | 13,60 us | 4,68 us/draw | b8d44cde73ae5ce5 |
| identical, prod (sans sonde), reuse ON | 8,58 us | — | b8d44cde73ae5ce5 |

Lecture : la reutilisation gagne ~1,5 us/draw quand le contenu est
identique d'un draw a l'autre (53 706 hits / 71 424 blocs) et perd
~2,3 us/draw quand il varie (0 hit, copie cache systematique de
141,7 Mio). Elle n'est donc **pas activee par defaut** : en jeu, VP
constant bouge a chaque draw (matrices), le taux de hits serait
faible et le bilan negatif. Le `StageU` sans zero-fill, lui, est
actif sans condition : il supprime le zero-fill des trous dans tous
les cas, a octets lies identiques.

Le banc `perf/const` (bef5f629) mesurait 5,2 us/draw en incluant un
submit par draw ; le banc de cette piste mesure le chemin reel
(sans submit par draw) : 2,3-3,0 us/draw. Les deux chiffres sont
coherents une fois le submit retire.

## Preuve d'identite des octets

Meme readback FNV `b8d44cde73ae5ce5` (1280x720, 1 377 772 octets non
nuls) dans les 5 variantes, reutilisation OFF et ON comprises.
`skipped=0`, aucune erreur WebGPU. Aucun draw supprime/fusionne,
aucune condition par jeu : runtime seulement.

## Blocages rencontres (bac partage avec perf/mirror, perf/bench)

- `/workspace/repo` du bac ecrase par un voisin pendant la session
  (md5 `3c65c3d0`, `g_stageu_zero_done`) : arbre isole dans
  `/workspace/uniform`, md5 verifies a chaque transfert.
- L'arbre 04734e67 ne compilait pas hors Windows (`HMODULE`,
  `BOOL`, `INT_MIN` non gardes) : corrections portables bornees
  dans `wgpu_backend.cpp` (gardes `_WIN32`, `<climits>`, `<mutex>`),
  effet nul sous Windows/UWP.
- Charge du bac ~45 (autres agents) : les µs/draw mesures sont des
  ordres de grandeur, pas des valeurs console ; l'A/B reste valide
  (meme minute, meme machine, meme GPU).
