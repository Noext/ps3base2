# Leviers mirror Xbox

Budget : mirror 16–18 µs/draw ; 30 fps stable à 1 207 draws ≤14,3 ; 60 fps ≤2,6–3,9.

> **Renvois vérification.** Chunk : `CHUNK-VERIFY.md` (`03984f89`) — table
> `CHUNKPOST.md` non vérifiable (bandeau en tête de `CHUNKPOST.md`, ne pas
> citer 18,4→11,3 ni « 400–800 ») ; vrai gain D3D12 chunk 150 = −7 à −8 %
> `stage_draw` (pas −9 %). `before` : `BEFORE-BREAKDOWN.md` (`49927c2f`) —
> mesuré dans `rsx_renderer` `_rd_t0`→`_rd_t1` ; réf. bind textures 3,19 +
> vertices 1,73 µs/draw, Σ 6,21. Cible `before` = bind de textures, pas
> `vtxcache`.

| Levier | Poste | Mesuré | Borne | Preuve | Risque | État |
|---|---|---|---|---|---|---|
| **Bindlayout 44→14,8 (`6613a56c`)** | création | RADV p50 −1,3 [−2,4 ; −0,6], total −3,3 ; D3D12 p50 13→7, `stage_draw` −6,08 ; GPU-PV p50 9→4, `stage_draw` −5,5 ; monde mirror −2,43 | — | RADV + D3D12 virtio + GPU-PV | Faible (0 lv2, guard restauré) | **Validé RADV/D3D12/GPU-PV ; session Xbox en cours** |
| Chunk 150 (D3D12) / 400–800 (RADV non vérifié) | 6,66 | D3D12 150 : −7 à −8 % `stage_draw` ; RADV `CHUNKPOST.md` non vérifiable (`CHUNK-VERIFY.md`) ; ×bindlayout : **400 optimal**, interaction nulle (`BINDLAYOUT-CHUNK-D3D12.md`) | ~3 | VM D3D12 + repro RADV | Élevé à 0 | Prototype |
| Cache bind-group | bind_for 6,1 | rejeu 33,0→12,2 ; gain bindlayout **indépendant du cache** (amplifié OFF, `BINDLAYOUT-BGCACHE.md`) | 2,0–5,0 | Linux+VM | Moyen | Prototype |
| Units sans maps | 1,18 | — | 0,8–2,2 | Aucune | Moyen-élevé | Idée |
| Uniforms exacts/réuse | 2,30 | RADV 2,73→0,19 si hits | 0,3–1,2 | Linux | Moyen | Prototype OFF |
| Base76 combinée | mirror | Linux 1,71×, VM 2,18× | — | Xbox nul | — | Mesuré Xbox |
| `before` bind textures (`BEFORE-BREAKDOWN.md`) | 3,19 (réf.) | Σ 6,21→7,71 base76 ; lectures cumulées [6,7)→[9,10) | ~1,5 | Xbox (phases) | Faible | À mesurer |
| Vslots/memo | bind+vert 1,40 | RADV 8,42→4,13 | 0,2–1,0 | Linux | Faible | Prototype |
| Tail/blend memo | 6,04* | — | 0–0,8 | Aucune | Faible | Idée |
| PipeKey/index/alloc | 0,11 | 4 148→68/10 k | ~0 | Linux+VM | Faible | Fait |

*Inclut bind_for, non additionnable aux lignes 2–5.

Bindlayout en tête : validé RADV/D3D12/GPU-PV (`BINDLAYOUT-REFERENCE.md`), artefact md5 `587b4646…`, session Xbox en cours — seul levier avec Δ apparié négatif sur les trois cibles hors console.
Seul le chunk peut franchir le seuil 30 fps stable, mais sa loi D3D12 n'est prouvée qu'en VM (−7 à −8 %, `CHUNK-VERIFY.md`) : mesure console d'abord (`XBOX-CHUNK150-PROTOCOL.md`, session non lancée).
Aucun levier n'est prouvé gagnant sur Xbox (base76 neutre : draws +12 %, `present` déjà 0,00 ms).
Ordre : bindlayout Xbox (en cours), chunk 400 console, bind textures du `before` (`BEFORE-BREAKDOWN.md`), puis cache-bind/units/uniforms en A/B Xbox ; 60 fps hors portée sans refonte.
