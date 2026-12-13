# FRUSTUM-FEASIBILITY — cull exact sur `76ae9448` (analyse, aucun run)

## Disponible par draw

`vcount/index_count/vmin` (`rsx:3502`), indices expandés `idx_out` en ring (`rsx:3967`), vertices décodés `vdata[16]` float4 déjà en ring (`rsx:3797-3837`), constantes VP 264 (`rsx:4040`), `vs.scale/offset` (`rsx:3662`), scissor déjà testé si vide (`rsx:3504-3507`), cible `w×h` (`rsx:3404`). Côté wgpu, `DrawInputs` porte tout (`wgpu_backend.h:71-249`) mais `wgpu::draw` n'applique ni viewport ni scissor (`wgpu_backend.cpp:4567`) : le cull doit vivre dans `rsx::draw()` avant `win`/`wgpu::draw`.

## Pourquoi `d_unk=100 %`

La sonde exige `vdata[0] && vstrides[0]==16`. Or slot 0 est constant sur ce titre (`rsx:3916`) : `vstrides[0]==0`, donc classe inconnue systématique. Le slot position n'est **jamais garanti = 0** (`vp->inputs`, `rsx:3750` ; les textes lisent `v3`).

## Test exact ?

Oui, conservateur : bbox clip `[-w,w]³` sur tous les sommets indexés, rejet seulement si tous hors d'un même plan ⇒ aucun faux négatif, image identique (points/lignes inclus). Placement : après décodage (`rsx:3845`, cache chaud), avant bind textures (`rsx:3522`) pour économiser bind+uploads. Coût ≈12-20 flops/sommet, ~0,1-0,3 µs/draw à 86 sommets moyens, soit 0,05-0,3 ms/image — négligeable devant ~24 µs/draw.

| Hors-champ supposé | Gain borné* | `draw` |
|---:|---:|---:|
| 30 % | ≈3,7 ms/img | 14,6→10,9 ms |
| 50 % | ≈6,2 ms/img | 14,6→8,4 ms |

\* au coût `v1+v2` (59,6 % des draws, 7,345 ms/img, `DRAWGROUPS-VERDICT.md`) ; hypothèse, pas mesure. Sur `≥3 vb` (seuil 50 ms) : −3,7…−6,2 ms/img pousse la queue 44-50 ms sous le seuil ; effet exact à mesurer en session.

## Conclusion

`frustumcull` faisable image identique, coût ≈0,1-0,3 ms/img. Prérequis : vrai slot position (`vp->inputs`, pas slot 0). `PS3BASE_FRUSTUMCULL=0` = historique ; jamais filtrer blend/cible principale/prepass. Prochaine mesure : sonde slot-position avant tout run.
