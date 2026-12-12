# bindlayout `4ac42364` — audit avant A/B Xbox (revue, aucun merge)

Parent `b410ec28` ; sur les 3 fichiers, diff octet-identique à
`b410ec28..adcdfdcb` (re-vérifié). Hors périmètre exclus : `CMakeLists`,
`tests/pipekey_roundtrip` (copie de `PipeKey` restée à l'ancien layout),
`RAPPORT-FINAL.md` (supprimé côté `adcdfdcb`). Feature d'origine :
`c2e78fce` (squashée dans combine-v3) + correctifs `adcdfdcb`.

## Hunks réels (`wgpu_backend.cpp`, lignes @`4ac42364`)

- L621–628 `Device` : variantes `bind_layouts`/`pipe_layouts` par masque,
  `curr_layout{,_mask}`, compteurs.
- L652–656 + L683/L694 `PipeKey` : `layout_mask` occupe le padding de queue
  (96 o inchangés) ; `==`/fold/`canon_padding` mis à jour.
- L2269/2271 : `reflected_layout_mask` + `layout_variants_on`
  (`PS3BASE_WGPU_LEGACY_LAYOUT`).
- L2348–2395 **réflexion SPIR-V** : `op/wc` corrigés (adc), deux passes
  `OpDecorate` 33/34 + `OpVariable` 59 sc 0/2, masque 20 b
  (VS 16–19/80–83, FS 32–47/96–111).
- L2410–2486 `set_curr_layout`/`make_mask_layouts` : layout variante
  (4 uniforms + paires déclarées, 1D unité FS 7), cache par masque,
  repli legacy si refus.
- L2569–2580 + L2509 : masque réfléchi (cache par hash) dans `PipeKey` et fold.
- L2595/2602/2621 + L2976–2988 : tout chemin pose `curr_layout` ;
  `rp.layout` variante — deux pipelines même état, masques≠ ⇒ layouts≠.
- L5366–5381 `bind_for` : paires non déclarées sautées (44→~14,8).
- L5462/5482/5485/5518 : compteurs, garde `BgKey`, mot masque dans clé BG,
  `bg.layout=curr_layout`.
- L417–424 `BgKey v[56]` : 44+4+ring+masque=50 ≤ 56 (adc corrige le smash).
- `draw_capture.h/.cpp` L43–61 : compteurs `[10..14]` seulement.

Hors bindlayout dans le paquet mesuré vs `0db9c388` (base RADV/D3D12) :
`guard_sampled_before_draw` régresse au code pré-fix (itération+invalidation
de map, le bug corrigé dans la base). À exclure du binaire Xbox.

## Cas limites

Sur-échantillonnage d'une unité absente du masque : **perte silencieuse**
(entrée dummy jamais liée ; rendu magenta sans erreur). Scénarios : unité
déclarée mais optimisée hors SPIR-V, variable morte, `DescriptorSet≠0`,
`OpDecorate` après `OpVariable` (sybil FFFFFFFE), `bound` tronqué, SPIR-V
cache fichier d'une autre version. Cube/3D/shadow : réflexion ignore la
dimension, layout force 2D sauf FS7=1D comme legacy — identique, mais un
`textureCube` lié 2D échoue aux deux variantes.

Unité déclarée non alimentée (`texture_mask`/`pixels` nuls, target-backed
absent) : même entrée dummy qu'en legacy sur les paires présentes — sûr.
Tex/samplers : paire indivisible (bit = tex+sampler) ; vues/samplers des
paires conservées octet-identiques (`add_pair` inchangé).

`BgKey` : mot masque `|1<<40` seulement si `BG_CACHE` ; cache OFF, aucun
risque de collision inter-layouts (groupes frais par draw). Cache ON +
`hasDynamicOffset` posé à la création du layout — cohérent des deux côtés.
Pipeline cache/pipeplan : `sizeof(PipeKey)` inchangé, mais champ réutilisé :
un plan `b410` lu par `4ac` donne `layout_mask=0` (legacy) — drain crée
alors des pipelines legacy, jamais invalides. Purger le plan avant A/B.

## 44 → 14,8 entrées : où passent les 29 ?

4 uniforms toujours ; disparaissent les 2 entrées dummy par unité FS non
déclarée (et VS non déclarées, toujours dummy en legacy) : jamais lues par
le shader généré (`used_tex_`/`textures_`, mêmes bits que la réflexion).
Aucune vue réelle n'est omise **si** la réflexion voit tout ce que le
shader lit. Risque résiduel : élimination glslang d'une variable déclarée
en GLSL mais morte en SPIR-V — le shader ne la lit pas non plus, donc sûr ;
le danger est inverse (réflexion aveugle : §cas limites).

## D3D12 vs RADV : pourquoi les étages diffèrent

wgpu-hal D3D12 `create_bind_group` (trunk) : pour chaque entrée, copie du
handle SRV, et **un buffer d'index samplers alloué+mappé+copié par groupe**
+ `descriptor::upload` vers le heap GPU. Coût ≈ linéaire en entrées, et
surtout proportionnel au volume de descripteurs touchés par draw chaud
(cache BG : 961 misses/10 000 en D3D12 vs 321 en RADV). Vulkan/RADV :
`vkUpdateDescriptorSets` écrit les handles déjà créés — moins sensible au
nombre d'entrées dummy. En D3D12 le gain sort donc en `units/upload`
(moins de vues `upload_texture`/créations par draw sur unités non lues :
1 021 599→282 891 µs/8 419 appels) ; en RADV il sort en `create`
(13 741→7 366 µs). Le `set` D3D12 est inchangé : `set_bind_group` ne fait
que poser des handles racine.

## Vérifier sur Xbox avant de conclure

1. 0 erreur de validation, logs `bindlayout: variante … refusée` absents.
2. Readback/FNV identique A/B (PPM) sur capture complète, pas menu seul.
3. `bgentries/draw` ≈ 14,8 et `layouts_created` stable (pas de churn).
4. Aucune passe/world magenta nouvelle (unités omises visibles en `units`).
5. Pipeplan purgé des deux côtés ; `legacy` vs `variante` même commande.
6. Binaire sans le hunk `guard_sampled_before_draw` régressé.

**Verdict : sûr pour A/B** (correctif non requis pour la mesure), à
condition des garde-fous 1–6. Le risque « texture silencieusement omise »
existe en théorie (réflexion aveugle) mais est borné par la preuve
pixel-identique RADV+D3D12 déjà obtenue ; le seul correctif requis avant
déploiement est d'exclure le hunk `guard_*` du paquet Xbox.
