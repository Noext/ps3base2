# bindlayout `4ac42364` — audit pré-A/B Xbox

Parent `b410ec28` ; diff 3 fichiers octet-identique à `b410ec28..adcdfdcb`.
Hors périmètre : `CMakeLists`, `pipekey_roundtrip` (copie `PipeKey` périmée),
`RAPPORT-FINAL.md`. Origine : `c2e78fce` + correctifs `adcdfdcb`.

## Hunks réels (`wgpu_backend.cpp`)

- L621–628 `Device` : `bind/pipe_layouts` par masque, `curr_layout`, compteurs.
- L652,683,694 `PipeKey.layout_mask` dans le padding de queue (96 o) ; `==`/fold/`canon`.
- L2348–2395 `reflected_layout_mask` : `OpDecorate` 33/34 + `OpVariable` 59,
  masque 20 b (VS 16–19/80–83, FS 32–47/96–111) ; illisible → 0 = legacy.
- L2410–2486 `set_curr_layout`/`make_mask_layouts` : 4 uniforms + paires
  déclarées, cache par masque, repli legacy si refus ; 1D pour FS7.
- L2569–2580,2509 masque réfléchi (cache par hash) dans `PipeKey` + fold.
- L2595,2602,2621,2976–2988 : tout chemin pose `curr_layout` ; `rp.layout` variante.
- L5366–5381 `bind_for` saute les paires non déclarées.
- L5462,5482,5485,5518 : mot masque dans clé BG ; garde `v[56]` (44+4+ring+masque=50).
- `draw_capture` : compteurs `[10..14]` seulement.

## 44 → 14,8 : quelles entrées disparaissent ?

Les 4 uniforms restent. Disparaissent : 2 entrées dummy par unité non
déclarée, jamais lues (`used_tex_` = mêmes bits que la réflexion).
Vues/samplers conservés identiques (`add_pair` inchangé).

## Cas limites

- **Unité échantillonnée hors masque** (variable morte éliminée,
  `DescriptorSet≠0`, `bound` tronqué, sybil `FFFFFFFE`) : dummy jamais lié,
  magenta silencieux, 0 erreur. Seul risque réel.
- Déclarée non alimentée : même dummy legacy — sûr.
- Cube/3D/shadow : dimension ignorée, 2D sauf FS7 — identique legacy.
- `BG_CACHE` OFF : groupes frais, aucune collision ; ON : clé+masque,
  `hasDynamicOffset` cohérent. Pipeplan `b410` lu → masque 0 legacy, sain ;
  purger avant A/B.

## D3D12 vs RADV

wgpu-hal D3D12 `create_bind_group` copie les handles SRV, alloue/map un
buffer d'index samplers par groupe et uploade vers le heap GPU : coût
∝ entrées. Vulkan : `vkUpdateDescriptorSets` écrit des handles existants.
D3D12 chaud (961 misses/10 000 vs 321 RADV) : gain en `units/upload`
(vues non lues évitées) ; RADV : gain en `create`.

Hors bindlayout (paquet vs `0db9c388`) : `guard_sampled_before_draw`
restauré pré-fix (itération + invalidation de map) — exclure du binaire Xbox.

**Xbox** : 0 erreur validation, FNV/PPM identique, `bgentries≈14,8`,
layouts stables, aucune passe magenta nouvelle, plan purgé.

**Verdict : sûr pour A/B.** Correctif avant déploiement : retirer `guard_*`.
