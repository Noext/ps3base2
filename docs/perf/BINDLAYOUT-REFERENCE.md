# bindlayout — référence unique (perf-draws)

État des lieux consolidé le 2026-12-12. Seuls ces chiffres font foi ;
`BINDLAYOUT-MEASURE.md` et tout chiffre du paquet `4ac42364` sont
**rejetés** (voir §2). Résultat console : session Xbox **en cours**,
hors périmètre.

## 1. Table de référence

| mesure | config | Δ apparié (µs/draw) | source |
|---|---|---|---|
| RADV rejeu, p50 | Linux, clean | **−1,3 [−2,4 ; −0,6]** (10/12) | `ARBITRAGE` |
| RADV rejeu, total | Linux, clean | **−3,3** [−5,7 ; −1,3] | `ARBITRAGE` |
| RADV monde, mirror | monde Linux | **−2,43** (−10 %) ; p50 **−2,1** | `WORLD` |
| D3D12 virtio, p50 | A 12–13 → B 6–7 | **13→7** (−6,0) | `CLEAN-D3D12`, `BGCACHE` |
| D3D12 virtio, `stage_draw` | clean | **−6,08** [−8,59 ; −5,74] | `CLEAN-D3D12` |
| GPU-PV, p50 | A 9→B 4 | **9→4** (−56 %), `stage_draw` **−5,5** | `WINREPLAY-GPUPV` |
| chunk × bindlayout | D3D12 virtio | **400 optimal**, interaction nulle | `CHUNK-D3D12` |
| churn pipelines | D3D12 + monde | **aucun** (68=68 ; 21 vs 19), **4 masques** | `PIPELINES` |
| gain × cache BG | D3D12, ON/OFF | **indépendant du cache** (amplifié OFF) | `BGCACHE` |
| lv2 / guard | diff clean | **0 ligne** `lv2/`, guard restauré | `CLEAN`, `IDENTITY` |
| artefact DLL | `bindlayout-clean-1435` | md5 **`587b4646…`**, 63 689 728 o | `CLEAN`, `IDENTITY` |

Branche : `perf/bindlayout-clean` @ `6613a56c` (parent `0db9c388`),
3 fichiers GPU, 279+/19−. Entrées 44,0 → **14,8/draw**.

## 2. Chiffres rejetés

- **`BINDLAYOUT-MEASURE.md`** : `stage_bind` 12,62→3,20, p50 −2,83,
  `stage_draw` −12,41 — campagne charge 53–76 sans sha256 ni paires
  ABBA ; gonfle A. Réf. : `ARBITRAGE` (« BASE76 tient ; MEASURE
  rejetée »), `BASE76` (stage_bind 3,60→2,44).
- **Paquet `4ac42364`** (`perf/bl76-bindlayout`, parent `b410ec28`) :
  tout Δ issu de ce paquet (contaminé `object.h` + guard pré-fix) est
  écarté. `D3D12.md` (p50 12→6) et `BASE76.md` (−1,80) datent de ce
  paquet ; remesurés propres : `CLEAN-D3D12` (−6,0, clean `1d33c005…`),
  `ARBITRAGE`. Le gain survit au nettoyage (−6,08 `stage_draw`).
