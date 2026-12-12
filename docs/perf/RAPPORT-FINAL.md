# Rapport final — perf-draws (RSX → WebGPU)

Objectif : coût/draw RSX → WebGPU (réf. console : 19 µs, cible ≤9,5), sans draw
supprimé/fusionné ni condition par jeu. Base `04734e67`.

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

## 4. Combinaison (`perf/combine-v3`, tête `adddf98a`)

v1→v2→v3 (+7 646/−796, 26 fichiers) : capture/rejeu ; mirror+audits ; passes
(`62d95df3`) ; bind ; index ; vtxcache ; alloc ; pipe ; pipekeyfix ; vslots ;
memset ; uniform ; texupload **restreint** (`aacd4f32`) ; callcount (`adddf98a`,
MinGW link OK). Exclus : multithread, state/const/hash/decode, élan. « ctest
142/142 » (`03ef456e`, 37 commits avant tête) : build/ctest/check sur
`adddf98a` **à compléter**.

## 5. Mesure finale

<<A/B LINUX>> — à compléter : même bac/minute, cache ON (OFF 2aire),
`perf_draws_ab.sh` base vs `adddf98a` : p50/p95, ratio, appels/image, PPM id.

<<A/B D3D12>> — à compléter : VM Windows, même capture, cache ON/OFF : p50/p95,
`bind cost create`, appels/image.

## 6. Limites et reproductibilité

Frames limitées (1 163, max 1 397) ; charges 22–90 → écarts appariés seuls
valides ; VM partagée → A/B, pas absolus ; Xbox non utilisée. Piège :
`wgpuInstanceWaitAny` absent (panic) → `ProcessEvents`.

```sh
./perf_draws_ab.sh --out /workspace/ab-base-cand --capture /workspace/capture-cutscene.gta \
  --reps 5 --cycles 6 --alternate --ref base \
  --bin base=/workspace/ps3base-base --bin cand=/workspace/ps3base-v3
# PS3BASE_WGPU_BG_CACHE=1 (réf.) / absent (OFF)
```
