# bindlayout — référence unique

Consolidé 2026-12-12 (`perf/bindlayout-clean` @ `6613a56c`, parent
`0db9c388`, 3 fichiers GPU). Résultat console : session Xbox en cours.
| mesure | Δ apparié µs/draw | source |
|---|---|---|
| RADV rejeu p50 | **−1,3 [−2,4 ; −0,6]** (10/12) | `ARBITRAGE` |
| RADV rejeu total | **−3,3** [−5,7 ; −1,3] | `ARBITRAGE` |
| RADV monde mirror | **−2,43** ; p50 **−2,1** | `WORLD` |
| D3D12 virtio p50 | **13→7** (−6,0) ; `stage_draw` **−6,08** | `CLEAN-D3D12` |
| GPU-PV p50 | **9→4** ; `stage_draw` **−5,5** | `WINREPLAY-GPUPV` |
| chunk × bindlayout | **400 optimal**, interaction nulle | `CHUNK-D3D12` |
| pipelines / masques | **aucun churn** (68=68 ; 21 v 19), **4 masques** | `PIPELINES` |
| gain × cache BG | **indépendant** (amplifié OFF) | `BGCACHE` |
| lv2 / guard | **0 ligne** `lv2/`, guard restauré | `CLEAN` |
| artefact | md5 **`587b4646…`**, 63 689 728 o | `IDENTITY` |

**Rejetés.** `MEASURE.md` (12,62→3,20 ; p50 −2,83) : campagne charge
53–76 sans sha256 ni ABBA — bandeau en tête, voir `ARBITRAGE`
(« BASE76 tient ; MEASURE rejetée »). Paquet contaminé `4ac42364`
(`object.h` + guard pré-fix) : tout Δ issu de `4ac42364` est écarté
(`D3D12.md`, `BASE76.md`) ; remesures propres : `CLEAN-D3D12`,
`ARBITRAGE`. Le gain survit au nettoyage. Entrées 44,0 → **14,8/draw**.
