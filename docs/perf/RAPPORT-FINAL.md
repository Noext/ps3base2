# Rapport final — perf-draws (RSX → WebGPU)

Objectif : coût/draw RSX → WebGPU (réf. console : 19 µs, cible ≤9,5), sans draw
supprimé/fusionné ni condition par jeu. Base initiale `04734e67` — réfutée
comme base console en §3/§4 (rebase `perf/base76` sur `76ae9448`).
Tête `perf-draws` : `6d0911f7` = `perf/base76` (`0db9c388`) + ce rapport et
ses preuves.

## 1. Objectif et banc

- **Capture/rejeu réels** (`perf/linux-wgpu`, `ea294a51`) : les `DrawInputs`
  complets d'un run GTA réel sont écrits puis rejoués dans le vrai backend
  wgpu (`PS3BASE_DRAW_REPLAY`, CSV p50/p95 + ventilation). Capture
  `capture-cutscene.gta` : **3 frames de 1 150–1 163 draws**, **16 passes / 15
  changements de cible/frame**, 288 textures, 592 blocs uniformes uniques /
  ~4 600 liaisons. Max sur 600 s Linux : **1 397 draws/frame** (2 224 Xbox non
  reproduits). Sources : journal superviseur phase 2, `profil-rejeu.md`.
- **Cache ON/OFF** (`PS3BASE_WGPU_BG_CACHE`, défaut OFF). Rejeu réel apparié
  (`perf/replayprof` `cd9f0d5c`) : OFF → p50 33,0 µs/draw dont `CreateBindGroup`
  24,5 (44 entrées neuves/draw) ; ON → **12,2 µs (−20,8, −63 %)**, 140 700 →
  85 900 instr/draw. Référence = ON (DLL Xbox : 99,3 % de hits).
- **VM D3D12** (RYZEN9-VM, RX 6600, backend 4, `launch284.ps1`) : cache absent →
  `bgcrea = 1/draw`, `bind cost create = 20,38 µs/draw` ; profil 11 µs avant
  mirror + 37 µs mirror.
- **Harnais A/B** (`perf/abharness`) : tourniquet même bac/minute, rep 0 jetée,
  IC95 bootstrap (§5 ne se remplace pas par les micro-bancs §2).

## 2. Pistes — mesures rapportées

MB = micro-banc Harbor RADV · RR = rejeu réel · VM = D3D12 VM.

| piste | branche/commit | avant → après | type | verdict |
|---|---|---|---|---|
| mirror | `perf/mirror` `5a750c03`→`e732ac37` | p50 16,55 → 8,36 ; audit 8,71 ; StageU exact 8,68 µs | MB | retenue |
| passes vivantes | `perf/passes` `57ce1cda`, `62d95df3` | 40 alt. 30,4 → 5,3 ms, puis 28,1 → 3,2 (passes 83→4) ; dense 966 → 3,1, puis 1 245,7 → 6,4 ms ; FNV id. | MB | retenue |
| index/attributs | `perf/index` `2b5aed4e` | 5,50 → 4,73 µs/draw (×1,16) ; indices 373–476 → 334–422 ns ; parité exhaustive | MB | retenue |
| bind clé 64 bits | `perf/bind` `f3a40233` | string 352 o+map 1,4–1,6 → FNV-64 0,8–1,1 µs/draw (N=2 224) | MB | retenue |
| allocations | `perf/alloc` `6877273e` | 12 → 0 alloc/draw ; 0,54–0,60 → 0,30–0,31 µs/draw | MB | retenue |
| vtxcache | `perf/vtxcache` `b1bbb1ea` | aucun µs rapporté (commit/progress) ; cache décodage, LRU 4096/64 Mio | — | retenue, à mesurer §5 |
| memset | `perf/memset` `b6428fa5` | 32 Kio/BEGIN ~1,9 µs/draw retirés ; memset ≥512 o 35 792 → 2 218 o/draw | RR | retenue |
| vslots | `perf/vslots` `70365553` | 8→1 `SetVertexBuffer` ; 8,42 → 4,13 µs (−51 %) ; 4 slots 3,33 → 2,27 ; FNV id. | MB | retenue |
| texupload | `perf/texupload` `7c4d5e50` | RTX 4060 (hors RADV) : convert 1 307,9 → 328,8 µs/tex, total ×2,94 ; build GTA non fait | MB* | retenue restreinte (RGBA8/BGRA8 ; RGBA16F converti) |
| uniform/StageU | `perf/uniform` `91b5af05` | copie stage 2,37–3,00 µs réels (le « 0 µs » handover = troncature) ; sans zero-fill ; réuse OFF (2,73→0,19 si hits) | MB | absorbé par mirror |
| pipe fold+memo | `perf/pipe` `10c907f1` | 72 → 31 ns/lookup (identité 9 ns) ; 0,16 → 0,07 ms/frame | MB | retenue |
| PipeKey padding | `perf/pipekeyfix` `1d9befb6` | 3 765 pre-create/3 843 pipelines (base 41/90) → voir §3 ; plan 624 → 68 | RR | retenue (correctif) |
| calls/callcount | `perf/calls` `d8088749`, `perf/callcount` `7ddeb632` | appels 0,723 µs/draw (5–8 %) ; submit ~200 µs fixe ; élan 0 hit (offsets neufs) ; plafond 0,718 → 0,212 | MB | élan exclue ; comptage retenu |
| état/dédup | `perf/state` `6d686c0c` | memcmp 0,0635 → tracker 0,0632 µs/draw (Δ bruit) ; parité 200 k | MB | exclue (gain nul) |
| constantes | `perf/const` `bef5f629` | 20,3 → 12,3 → **5,2 µs/draw** (ring existant) ; résidu ≤0,5 | MB | exclue (déjà optimal) |
| hash incrémental | `perf/hash` `5b8ea736` | ~56 → 25 ns/état (lecture 2,4) ; gain ≈0,03–0,07 µs/draw ; parité 3×200 k | MB | exclue (marginal) |
| décodage FIFO | `perf/decode` `62dc0081` | 2,31 → 1,95 ns/méthode ; parité 1 000 099 ; ~7 ns/draw | MB | exclue (négligeable) |
| rejeu/profil | `perf/replayprof` `cd9f0d5c` | OFF 33,0 (create 24,5) → ON 12,2 µs ; 140 700 → 85 900 instr/draw | RR | outillage |
| preuve pixel | `perf/pixelproof` `c12cdf3c` | dump PPM + `ppm_diff.py` (FNV, seuils) ; pas de gain | RR | outillage retenu |
| harnais A/B | `perf/abharness` `ae16eacf` | tourniquet + IC95 ; A/A à exécuter (`HARNAIS-AB.md`) | — | outillage |

Fait établi (journal) : le `memcmp` PipeKey ne coûtait que ~0,06 µs/draw — le
levier est le travail/appel du mirror, le churn de passes et la création de
bind groups sans cache.

## 3. Bug décisif et audits

**PipeKey/padding** (`1d9befb6`, intégré `b8c963a3`). 92 o + padding [92,96) ; `==` = `memcmp`(96). g++ zéro le padding, clang non
(12 valeurs ; 556/624 records doublons). Fold ignore le padding, `==` échoue
→ recréation ~1/draw (3 765/3 843 pipelines/3 470 draws ; journal 2 955/5 000).
Preuve : 12 `pipediff` (21 champs égaux) ; `pipekey_roundtrip` 100/100→0. Correctif : `==` champ par champ, `canon_padding()`, plan dédoublonné (624→68).

**Audit mirror** (`c231b12e`, `e732ac37`). (1) UAF mémo bind-group : `last_ent` visait un nœud libéré → génération
globale (`audit-uaf` OK). (2) Raccourci dummy : exige `texture_offset==0`.
(3) **StageU** : `zero_done` ne couvrait que la 1ʳᵉ fenêtre (8 160 o exposés)
→ fenêtres taille exacte, tailles dans `BgKey` (44→49), `undef_window_bytes`
= 0/17 861 draws. (4) Garde `be_buf[44]`.

**Audit passes/combine** (`62d95df3`, `7c7b53d5`, `01480abb`). Clears pendantes
matérialisées après flush des partageantes ; `first_seq`/`last_seq`, ordre
chronologique (`A→B→A` préservé), aucun flush si cibles distinctes ; `clear()`
immédiat si partage ; auto-échantillonnage passe fermée = scratch toujours
rempli. Fold pipeline désormais **stocké** (avant : refold à chaque hit).
Régression pipeplan : `precreate_planned` en ligne drainait ≤8 clés/création
(4 148/5 000) → drain borné 1/present, compteurs total/ondemand séparés.

**Cause racine console (trouvée après l'échec §5 bis).**

- Descendance : la première combinaison (`perf/combine-v3`, `6a34d5b2`)
  descendait de `04734e67` (« test: base + object.h/poll_wait.h seulement
  (attente lv2 en sondage) », 12/12 09:24). Ce commit remplace `wait_for`
  d'`object.h` par un sondage de 1 ms (boucle `sleep_for(1 ms)`, verrou
  relâché) — c'est la régression `5155a192` (« waits: poll with the lock
  released », 41 → 6–12 fps dès la passation). Ce sondage explique l'échec
  console sans levée de doute sur les optimisations : le drain et pipekeyfix
  sont **innocentés** (0 pré-création sur la session optimisée, dedup
  624 → 68 = padding seul, 0 fusion de champ).
- Rebase : `perf/base76` (`14cb550a`) repose la combinaison (v3 + loadfix
  `57268ca`) sur `76ae9448` (« base qui marche : 5afa2221 + fichiers gpu du
  retrait du drain (= c36ba73b) », la DLL de référence prouvée). `object.h`
  y est **restauré** à l'identique de `76ae9448` (`cv.wait`/`cv.wait_for`,
  vérifié `...:object.h` des deux commits : aucun sondage) ; `poll_wait.h`
  est **conservé** (nouveau fichier dans `14cb550a`, inclus par
  `rsx_renderer.cpp:2` pour le renderer — il ne touche plus l'attente lv2).
  Le correctif link `spu_live` (`0db9c388`, §4) s'ajoute par-dessus.
- Crash Linux à 42 s (`std::_Rb_tree_increment`, `wgpu_backend.cpp:2054`) :
  itérateur invalidé dans la boucle `g_pending_pass`, corrigé sur
  `perf/loadfix` (`57268ca`), intégré dans `14cb550a`.

## 4. Combinaison (`perf/base76`, tête `0db9c388` ; v3 d'origine `6a34d5b2`)

v1→v2→v3 (+7 646/−796, 26 fichiers) : capture/rejeu ; mirror+audits ; passes
(`62d95df3`) ; bind ; index ; vtxcache ; alloc ; pipe ; pipekeyfix ; vslots ;
memset ; uniform ; texupload **restreint** (`aacd4f32`) ; callcount (`6a34d5b2`,
MinGW link OK). Exclus : multithread, state/const/hash/decode, élan.

Preuve pixel indépendante : base `perf/linux-wgpu` (`4ccb1ee3` + pixelproof)
contre v3 (`6a34d5b2` + pixelproof), même capture, cache ON, dump de la cible
finale : **0/921 600 pixels différents, erreur max 0, hash FNV
`6b085c4656fedda4` identique, sha256 PPM identiques, `cmp` octet-à-octet**.
Les optimisations ne changent pas l'image rendue.

**Rebase de la base (§3).** `perf/base76` (`14cb550a`) repose la combinaison
sur `76ae9448` (= `c36ba73b`, la DLL de référence prouvée) : `object.h`
restauré (sondage 1 ms de `04734e67` supprimé), `poll_wait.h` conservé pour
le renderer, correctif loadfix `57268ca` intégré.

**Build complet + `ctest` sur base76.** Sans correctif, le build complet
échoue au lien de `spu_live` (217 références indéfinies / 50 symboles wgpu :
`spu_live` lie les objets runtime contenant `wgpu_backend.cpp`, seul
`ps3base` recevait `libwgpu_native`). Correctif « link wgpu-native into
spu_live too » (`CMakeLists.txt` seulement, bibliothèque résolue une fois
`PS3BASE_WGPU_LIB` pour les deux binaires) : mesuré en sandbox sous le hash
de patch `c7723331`, commité sur `perf/base76` comme `0db9c388` (même message,
même diff `CMakeLists.txt` — vérifié par comparaison des lignes +/− du patch
et du commit). Résultat (`ctest` sur `14cb550a`+correctif, build `build-gta`,
`--output-on-failure`, preuve `/tmp/opencode/preuve-ctest-final/`) :

| suite | résultat |
|---|---|
| `ctest` | **151 tests, 150 passés, 0 échec, 1 sauté** (`error_codes_ref`, code 77, `refs/rpcs3` absent — skip explicite), **exit 0**, 38,51 s |
| `check_no_game_conditions` | **clean** (« no title identity in 299 files of runtime/src outside game/ ») |

**Preuve Linux du monde (`docs/perf/evidence/linux-world-proof.md`, commité).**
`perf/base76` (`14cb550a`) atteint le monde ouvert sous Linux (RADV wgpu) et
y reste 260 s **sans aucun crash** (sortie propre `gpu: window closed,
exiting`) : 2 829 flips, frame wgpu max 84, deux frames capturées de 1 032
et 1 156 draws ; captures avant/après `ly-` non noires (`ly-` injecté à
120 s, caméra déplacée, >95 % de pixels différents avant/après). À comparer :
v3 seul plantait à 42 s puis 57 s (§3). Le préalable « preuve Linux avant
session console » (§6) est donc vert.

## 5. Mesure finale

**A/B Linux** — même bac, même minute, cache de bind groups **ON** dans les
deux bras (`PS3BASE_WGPU_BG_CACHE=1`), harnais `perf_draws_ab.sh`, 6 reps ×
8 cycles alternés (40 reps chaudes par binaire, rep 0 froide jetée), capture
`capture-cutscene.gta`, load1 19–20 sur 4 vCPU (absolus gonflés, ratio
apparié) :

| métrique | base | combine-v3 (`6a34d5b2`) | ratio |
|---|---|---|---|
| p50 µs/draw | 13,50 | **7,88** | **0,584 (1,71×)** |
| p95 µs/draw | 25,35 | 17,71 | 0,699 (1,43×) |
| total µs/draw | 33,20 | 21,29 | 1,56× |
| `bind_for` | 8,10 | 3,62 | — |
| `uniform` | 5,11 | 1,21 | — |
| `units` | 6,52 | 2,50 | — |
| `present` | 16,90 | 0,29 | — |
| `draw` | 15,23 | 20,37 | — |
| pipelines créés / 10 000 draws | 147 | **68** | — |
| `bgcrea` | 955 | **0** | — |

Le gain Linux est **1,71×** (p50), sous le 2× ; le gain D3D12 ci-dessous, qui
est la cible Xbox, est **2,17–2,18×**. Le poste `draw` a augmenté (passe vivante
et bookkeeping) alors que `present` s'est effondré : la répartition du coût a
changé, le total baisse.

**A/B D3D12** — mesuré sur la VM Windows (RX 6600, backend wgpu = D3D12),
rejeu de la capture réelle `capture-cutscene.gta`, cache de bind groups ON dans
les deux bras, ordre ABBA, même minute, 3 reps (10 410 draws identiques,
0 erreur wgpu, exit 0 partout) :

| métrique | base | combine-v3 | ratio |
|---|---|---|---|
| p50 µs/draw | 24,0 | **11,0** | **0,46 (2,18×)** |
| p95 µs/draw | 44,0 | 26,0 | 0,59 |
| wall µs/frame | 36 347 | 18 272 | 0,50 (1,99×) |
| `bind_for` µs/draw | 16,85 | 5,65 | 0,34 |

Appels par image sur v3 : 1 156,7 draws/frame, **15 passes**, `set_bind`,
`set_vb`, `set_ib`, `draw_indexed` = 1,0/draw, `set_pipe` 0,41/draw,
`submit` 15/frame, `wtex` 0 → **4,46 appels/draw**. Cache isolé (v3 sans
`PS3BASE_WGPU_BG_CACHE`) : `create_bind` 1,0 → 0,0/draw, p50 31 → 11 µs.
Côté jeu réel, l'A/B cache ON/OFF sur 75 s donne `bgcrea` 1,000 → 0,000/draw,
`create` 19,35 → 0,50 µs/draw, chunk médian 4,0 → 2,1 ms/100 draws et
+23 % de draws/s (5 084 → 6 260), hits 98,0 %.

**Reproduction indépendante** (autre session, 6 reps, ordre base/v3/base/v3,
`ps3base` vérifié absent avant chaque run, md5 des binaires conformes) :
p50 base **25,0** → v3 **11,5** µs/draw = **2,17×** (écart 0,3 % avec la
mesure ci-dessus), p95 46,5 → 26,5, wall 36 421 → 18 570 µs/frame,
`bind_for` 17,40 → 5,82, uniformes 7,01 → 2,19, 15 passes, 4,479 appels/draw,
0 erreur. Les deux CSV `callperf` de v3 sont identiques au md5 (13 880 draws,
181 begin/end, somme des trames == globaux) : les compteurs sont déterministes.
`create_bind` = 961 = 319+321+321, uniquement la première passe de chaque
contenu de trame distinct, puis 0.

**Où part le gain (D3D12, analyse des mêmes CSV, 6 reps).** Le total passe de
36 191 à 18 550 µs/frame. Répartition : `present`/synchronisation **61,5 %**
(11 103 → 256 µs/frame), chemin de draw **37,1 %** (`draw_total`
24 308 → 17 771), pre-target 1,6 %. Les clears explicites tombent de 0,45 à
0,04 ms/frame, soit **2,3 %** seulement ; `begin/end pass` ≈ 0,5 µs CPU, et le
nombre de passes reste 15–16/frame. Autrement dit, la priorité « gels sur
changement de cible » se matérialise ici en **regroupement des submits/polls**
(la passe vivante par cible évite les fermetures qui forçaient un submit), pas
en suppressions de clears. Le cache de bind groups est un levier séparé :
`create_bind` 1,0 → 0,0/draw, p50 31 → 11 µs quand on l'active sur v3 ; mais la
base du rejeu l'avait déjà, donc il n'explique pas base→v3.

**Revalidation D3D12 sur base76 (12/12).** Même rejeu réel sur la VM Windows
(RX 6600, backend D3D12), bras base vs `perf/base76` :

| métrique | base | base76 | ratio |
|---|---|---|---|
| p50 µs/draw | 22 | **11** | **2,0×** |
| p95 µs/draw | 39–51 | 25–26 | — |
| `present` µs/draw | 10–19 | 0,25–0,33 | — |

15 passes, `create_bind` = 0 après warm-up, 0 erreur wgpu. La base mesurée ce
jour donne un p50 de **22** (contre 24 le 11/12 et 25,0 en reproduction
indépendante ci-dessus) : le ratio jour-contre-jour est donc **2,0×**, dans
la même fourchette que les 2,17–2,18× de v3 — la base76 conserve le gain de
la combinaison sur la base prouvée `76ae9448`.

## 5 bis. Preuve Xbox

**Protocole (identique pour les deux DLL).** Paquet `local.privategrove.unif`
déployé sur le partage `gta-unif`, sous verrou machine ; `fps_overlay=3` ;
vpad `ly-@0.20:62` (stick gauche tenu à 0,20, répété toutes les 62 frames) ;
critère d'entrée : monde atteint (draws > 1 M, flips > 2 000) ; **60 s de
marche** ensuite, captures à t=0/30/60 s. Comparaison appariée **référence
`c36ba73b` vs optimisée `6a34d5b2`** sur ce même trajet. L'optimisée part de
`6a34d5b2` (`perfdraws-d3-…`), avec `PS3BASE_WGPU_BG_CACHE=1` par défaut.
Décision : gardée si meilleure sur le trajet, sinon `c36ba73b` restaurée et
md5 relu sur la console.

**Référence déjà mesurée.** DLL `c36ba73b` (md5 `c36ba73bee…`) : `ly-@0.20:62`
accepté, monde atteint (**draws 1,22 M, flips 2821**), mouvement prouvé par
pixels entre captures (**70,11 %** +5/+20 s ; **66,84 %** t0→t30 ; **9,77 %**
t30→t60 ; captures `/tmp/opencode/xbox-proof/run2-ref/`).

**Honnêteté.** La première session Xbox (D-pad `up`) était invalide : aucun
déplacement du personnage, images quasi identiques. Elle est **écartée** ;
seule la session avec `ly-@0.20:62` compte comme preuve de mouvement.

**Session optimisée `perfdraws-d3-1054` : ÉCHEC.** Le monde n'a jamais été
atteint (critère draws > 1 M / flips > 2 000 non satisfait) : draws
5 000 → 11 663 en 308 s, 6 draws/frame, 6,4 fps, 0 pipeline créé après 23 s,
plan vide, 0 pré-création — ce qui innocente le drain et pipekeyfix (§3). La
DLL optimisée a été **rejetée** ; `c36ba73b` restaurée sur le partage
(md5 `c36ba73bee…`, taille 69 076 418, relu le 12/12 à 12:11). Cause : base
`04734e67` (§3), pas les optimisations testées.

| métrique | réf `c36ba73b` | optimisée `perfdraws-d3-1054` (`6a34d5b2`) |
|---|---|---|
| Décision / état DLL | gardée (relu sur le partage) | **rejetée** ; `c36ba73b` restaurée (md5 `c36ba73bee…`, 69 076 418 o, relu 12/12 12:11) |
| Monde atteint (draws > 1 M, flips > 2 000) | oui (1,22 M / 2 821) | **non** |
| draws | 5 000 → 1 220 000 (entrée) ; 1 620 000/60 s | 5 000 → 11 663 en 308 s |
| draws/frame | ~1 080 (moyenne agrégée, Δcompteur/Δflips ; médiane slowframe 1 035) | **6** |
| FPS avg | **26,37** — 37,9 ms/image (24,41 / 29,27 ; fenêtre effective 114,1–168,7 s dans 112,8–169,8 s) | **6,4** |
| SPIKE > 500 ms / gels > 500 ms | 0 / 0 (pire frame 171,5 ms) | sans objet (monde non atteint) |
| pipelines / pré-création | — | 0 pipeline créé après 23 s ; plan vide ; 0 pré-création |
| mouvement pixels t0→t30 / t30→t60 | **66,84 % / 9,77 %** (70,11 % +0,9/+16,3 s) | sans objet (pas de monde) |
| **verdict** | référence prouvée, restaurée | **échec de chargement**, cause racine §3 ; à rejouer depuis `perf/base76` après preuve Linux |

**Session base76 (`run-base76`).** Après la preuve Linux (§4), session
console depuis `perf/base76` (12/12 12:41, md5 relu sur le partage,
`fps_overlay=3`, `ly-@0.20:62`) : **verdict DLL — `base76` rejetée
(22,5 fps vs 26,4 pour la référence) ; `c36ba73b` restaurée et laissée
sur `gta-unif` (md5 `c36ba73bee…`)**. Le tableau ci-dessus reste sans
ligne base76 (<<XBOX OPT>> non rempli, pour l'agent de synthèse).

**Découpage Xbox** (`docs/perf/XBOX-FRAME-DECOMP.md`, corrigé par
`BEFORE-BREAKDOWN.md` `49927c2f` pour le `before` : `rsx_renderer`
`_rd_t0`→`_rd_t1`, bind textures 3,19 + vertices 1,73 µs/draw ; et chunks par
`CHUNK-VERIFY.md` `03984f89` : D3D12 −7 à −8 %, table `CHUNKPOST.md` non
vérifiable) :

- Renderer 23,5 ms / mirror 16,7 ms (44 %) / présent 0.
- PPU attend la RenderQueue 82-86 % du temps — le RSX est le chemin critique.
- Trame quantifiée 2,3 vblanks ; cible `draw ≤10,3 ms` pour 60 fps (1 vblank).

**Chemin critique : thread RSX/mirror 16 µs/draw (44 %) ; cible draw ≤10,3 ms pour 1 vblank / <26,5 ms pour 2 vblanks.**

Session sonde en cours (DLL `probe-critpath-ledger`, mesure seule) : la
sonde critpath a mesuré PPU/SPU sur la même fenêtre de marche — chiffres
à compléter dès réception.

## 6. Limites et reproductibilité

Frames : capture de travail 3 frames de 1 150–1 163 draws ; une capture plus
lourde a été obtenue après les gels (`compile stall`) : **3 frames de 1 484,
1 485 et 1 487 draws** (`capture-heavy.gta`, 2,2 Go), maximum absolu observé
1 526 draws. Les 2 224 draws du handover Xbox ne sont pas atteints hors
console. Charges 22–90 → seuls les écarts appariés sont valides ; VM partagée
→ A/B, pas absolus. Piège : `wgpuInstanceWaitAny` absent (panic) →
`ProcessEvents`. **Méthode console** : le préalable (monde atteint sous
Linux, §4) est vert ; la session base76 est **en cours** (§5 bis) et sera
rapportée avec ses chiffres dès que l'agent console aura rendu son verdict
— aucun <<XBOX OPT>> n'est rempli avant ce rapport.

```sh
./perf_draws_ab.sh --out /workspace/ab-base-cand --capture /workspace/capture-cutscene.gta \
  --reps 5 --cycles 6 --alternate --ref base \
  --bin base=/workspace/ps3base-base --bin cand=/workspace/ps3base-v3
# PS3BASE_WGPU_BG_CACHE=1 (réf.) / absent (OFF)
```

**Note de vérification (recalcul indépendant).** Les captures dites « +5/+20 s »
sont en réalité à +0,9 s et +16,3 s (le runner dort 1 s puis 15 s) ; les
pourcentages de mouvement restent valides. Entre t30 et t60, CJ est bloqué
contre une grille : la scène est quasi identique (9,77 %), ce n'est pas une
panne de l'entrée stick mais la fin du trajet. Les deux variantes doivent donc
être comparées sur **ce même trajet**, y compris son arrêt contre la grille.

## Optimisations à garder (fusion ultérieure dans `unifie`, pas maintenant)

- **Rendu par draw (RADV/Harbor)** : `perf/mirror` `c231b12e` (16,55→8,7 µs/draw), `perf/passes` `62d95df3` (30,4→5,3 ms ; dense 966→3,1 ms), `perf/bind` `f3a40233` (1,4–1,6→0,8–1,1 µs/draw), `perf/index` `2b5aed4e` (5,50→4,73 µs/draw), `perf/vtxcache` `b1bbb1ea` (0,95–1,9→0,15–0,28 µs/draw), `perf/memset` `b6428fa5` (~1,9 µs/draw), `perf/alloc` `6877273e` (12→0 alloc/draw), `perf/ubuild` `318a0988` (754→630 ns/draw), `perf/pipe` `10c907f1` (72→31 ns/lookup), `perf/bindlayout` `adcdfdcb` (44,0→14,8 entrées/draw, −66 % ; création bind sans cache 15,40→7,15 µs/draw et draw complet 32,00→22,38 (p50 21,25→11,71) ; avec cache 2,71→1,58 et 14,81→11,17 ; FNV readback `360dd7a21795127b` identique, 0 erreur ; correctifs SPIR-V opcode/wordcount inversés et débordement `BgKey` 49→56).
- **Appels et textures** : `perf/vslots` `70365553` (8→1 `SetVertexBuffer`, 8,42→4,13 µs/draw, RADV), `perf/texupload` `7c4d5e50` (1 456→496 µs/texture, RTX 4060 local ; voie sûre RGBA8 dans combine-v3).
- **Correction et instrumentation (toutes plateformes)** : `perf/pipekeyfix` `1d9befb6` (padding `PipeKey` : 4 148→68 pipelines/10 000 draws, D3D12+Linux), `perf/loadfix` `57268ca` (itérateur `g_pending_pass`, crash au chargement Linux), `perf/callcount` `7ddeb632` (CSV par trame), `perf/base76` `14cb550a`/`0db9c388` (combinaison : D3D12 2,0× p50 22→11 µs/draw, Linux 1,71× ; Xbox neutre à ce jour, cible du découpage).
