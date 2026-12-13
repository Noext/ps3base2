# FRUSTUM-FEASIBILITY — cull exact image identique sur `76ae9448` (analyse, aucun run)

## Informations par draw au moment du draw (`rsx_renderer.cpp` / `wgpu_backend.cpp`)

| Info | Où | Disponible pour le cull ? |
|---|---|---|
| `vcount=vmax-vmin+1`, `index_count`, `vmin/vmax` | `rsx:3502,3438` | oui, exacts |
| Indices expandés `idx_out` (ring `ib.ptr`, biais `vmin`) | `rsx:3963-3967,4225,4314` | oui : `win.indices/index_count/base_vertex=-vmin` |
| Vertices décodés `vdata[16]` float4, `vstrides[]` | `rsx:3724,3797-3837` | oui, **déjà en ring** par slot lu par le VP ; `vdata[0]` null si slot 0 constant/edge-compute |
| Slot position | `vp->inputs` (`rsx:3750`, `vp_decompiler.cpp:159`) | **jamais garanti = 0** : les sons `TEXT/LOGO` lisent `v3` (`GOWA_VP_DEBUG=4`), `drawgroups` l'a supposé |
| Matrice VP 264 | `g_vp_constants[264*4]` (`rsx:4040`) | oui, lue par la sonde `tri0` ; mais position ≠ slot 0 |
| `vs.scale/offset` (`VIEWPORT_SCALE/OFFSET`) | `rsx:3662-3663` | oui |
| Scissor RSX `[x0..x1)×[y0..y1)`, vide⇒skip | `rsx:3504-3507` | oui, déjà testé |
| Cible `w×h` (`SURFACE_CLIP_*>>16`) | `rsx:3404,4142` | oui |

Côté wgpu, `DrawInputs` porte `vertex[16]/vertex_count/indices/base_vertex/uniform[0]=g_vp_constants/uniform[1]=&vs/viewport[4]/scissor[4]/target_w×h` (`wgpu_backend.h:71-249`, remplis `rsx:4267-4568`), mais `wgpu::draw` **n'applique ni viewport ni scissor** (`wgpu_backend.cpp:4567-4578`, décision mesurée : l'échelle 480→720 appartient au presenter). Le cull doit donc vivre dans `rsx::draw()` avant la construction `win`/`wgpu::draw`, ou tester contre `win.viewport/scissor` calculés — jamais contre l'état wgpu appliqué.

## Pourquoi `d_unk=100 %`

La sonde (`drawgroups-wt/rsx_renderer.cpp:4030-4046`) exige `vdata[0] && vstrides[0]==16` : or slot 0 est constant sur ce titre (`rsx:3916`, « attr 0 is constant ») ⇒ `vstrides[0]==0`, `vdata[0]` = 1 constante immédiate ou `nullptr` (edge-compute) ⇒ classe inconnue systématique. Le `w` VP-264 du 1ᵉʳ sommet est donc inopérant, pas absent.

## Test exact possible ?

Oui, sans coût significatif, **à condition de trouver le vrai slot position** : pour chaque `vp->inputs` lu, transformer les sommets attendus en clip par les constantes VP (264) — ou, plus robuste et indépendant du slot, calculer le bbox écran des positions brutes des slots lus par le VP puis appliquer `vs.scale/offset` seulement si le VP est une simple échelle (cas `tri0`, `rsx:4039-4052`). Le test conservateur correct : bbox clip-space `[-w,w]³` (6 plans, `x+w≥0` etc.) sur **tous** les sommets indexés ; rejet seulement si **tous** hors d'un même plan (aucun faux négatif) ⇒ image identique garantie, y compris points/lignes (prim 1-4 : un point hors champ ne produit aucun pixel).

Où : après décodage `vdata[]` (`rsx:3839-3845`, déjà en ring, cache chaud) et avant `DrawInputs`/`wgpu::draw` (`rsx:4254`) — idéalement avant le bind textures (`rsx:3522`) : le gain inclut alors bind+uploads. Coût : min/max + 6 plans ≈ 12-20 flops/sommet ; à 86 sommets/draw en moyenne (`DRAW-COUNT-REDUCTION.md`), ~0,1-0,3 µs/draw scalaire (≈0,05-0,3 ms/image à 512-1061 draws/image), contre ~24 µs/draw mesurés (`DRAWGROUPS-VERDICT.md` : `v1+v2` 59,6 % des draws, 50,3 % du temps, 7,345 ms/image ; coût moyen 28,5 µs/draw).

## Gain potentiel (hypothèse 30-50 % hors champ, à vérifier)

| Hors-champ | ms/image retirées* | `draw` résiduel |
|---:|---:|---:|
| 30 % | ≈3,7 ms | 14,6→10,9 ms |
| 50 % | ≈6,2 ms | 14,6→8,4 ms |

\* au coût moyen des `v1+v2` (24,1 µs/draw) ; borne, pas mesure. Sur `≥3 vb` (seuil 50 ms, `VB-DIST.md`) : −3,7…−6,2 ms/image déplace la queue des images 44-50 ms sous le seuil ; l'effet exact dépend de la distribution p95/p99 (à mesurer par session, pas déductible des seules moyennes).

## Conclusion

`frustumcull` **faisable image identique** : rejet conservateur (tous sommets hors d'un plan) ⇒ pixels inchangés, aucun garde-fou visuel. Prérequis unique : identifier le slot position réel (`vp->inputs`, pas slot 0) ou tester tous les slots lus. Coût CPU ≈0,1-0,3 ms/image, largement couvert dès les premiers % retirés. Variante : `PS3BASE_FRUSTUMCULL=0` = historique ; jamais filtrer blend/cible principale/prepass. Prochaine mesure : sonde « vrai slot position » (compte les slots lus + bbox écran) avant tout run de rendu.
