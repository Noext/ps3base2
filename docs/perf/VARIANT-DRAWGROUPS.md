# VARIANT-DRAWGROUPS — instrumenter les draws par taille/distance (mesure seule, aucun run)

Préalable de `STRATEGY-DRAWS.md` (`9e904ab6`) : « instrumenter draws/image par
distance et taille » avant de choisir entre (a) culling agressif, (b)
LOD/batching lointain, (c) fréquence réduite des objets lointains. Gains de
ces pistes = hypothèses chiffrées, pas des mesures
(`DRAWSAVING-SIM` `b3662e5f` : 1049 draws/image en médiane A1, −27…−35 %
méd. pour tenir 33,4 ms ; cumul coût/draw connu 11,4 ms ≪ 530,8 ms requis).

## Ce que cette variante mesure

Branche `perf/drawgroups` depuis `76ae9448` (`= c36ba73b`), un seul fichier
touché : `runtime/src/gpu/rsx_renderer.cpp` (+79 lignes, hook `poll_wait.h`
build-local md5 `d213cbd5`, même provenance que le témoin — requis par
`rsx_renderer.cpp:2`, absent de `76ae9448`). Aucun changement de rendu :
compteurs uniquement, jamais de branche qui saute/retarde un draw.

- **Taille** : `vcount = vmax - vmin + 1`, déjà calculé dans `draw()`
  (même définition que `g_stats.draws`/`g_stats.vertices`). Tranches :
  v1 <16, v2 16–63, v3 64–255, v4 256–1024, v5 >1024 sommets.
- **Distance** : `w` clip-space du premier sommet indexé, calculé depuis les
  constantes VP 264 (`m[3],m[7],m[11],m[15]`) — même lecture que le sonde
  `tri0` existante, sans division. Tranches : `d_lt1` (<1), `d_1_10` (1–10),
  `d_10_100` (10–100), `d_gt100` (>100), `d_unk` (inconnu : `vdata[0]` absent,
  `idx_out[0]` invalide/RESTART, constantes VP nulles, `w` non fini ou ≤0).
  `w` clip ≈ profondeur caméra : proxy de distance lisible sans accès au
  modèle Monde (le modèle n'est pas matérialisé dans `draw()`).
- **Temps CPU cumulé par tranche** : `vus*` par taille, `dus_*` par distance,
  mesurés par `ticks()` (`__rdtsc`) enclos à `draw()` (entrée → sortie
  réussie uniquement ; les `skip()` ne sont pas classés). Fenêtre de 60
  `present()` : ligne `drawgroups:` unique, remise à zéro après émission :
  `drawgroups: v1=… v2=… v3=… v4=… v5=… draws=… d_lt1=… … vus1=… … total_us=…`

## Objectif — trancher entre les trois pistes

La question n'est pas « combien de draws » (1049/img connu) mais **quelle
fraction des draws ET du temps CPU vient des petits draws lointains** —
ceux que LOD ou fréquence réduite pourraient supprimer sans toucher au
proche regardé :

| Observation (session) | Lecture | Piste retenue |
|---|---|---|
| Petits (v1+v2) lointains (`d_10_100`+`d_gt100`) = part dominante des DRAWS mais part faible du TEMPS (`vus1+vus2`, `dus_10_100+gt100` ≪ `total_us`) | Coût fixe/draw domine déjà là où il est le moins cher ; supprimer ces draws ne rend pas les 530 ms | (a) culling seulement si hors-champ prouvé ; sinon objectif à revoir (décision produit) |
| Petits lointains = part dominante des draws ET du temps | Le coût/draw est plat : retirer −30 % de draws rend ~−30 % du temps draw | (b) LOD/batching lointain ou (c) 1/N si le pop est acceptable ; (a) si occlusion réelle |
| `d_unk` ou v4/v5 dominants | Distance non lisible sur cette voie (`w`/VP 264) ou gros draws dominants | Pas de LOD par distance sur ce proxy ; re-mesurer par empreinte écran (aire) avant tout choix |
| Queue p99 tirée par des fenêtres `v5`/gros draws | Le levier nombre ne suffit pas sur la queue | Hybride (a)+(c) borné, ou revoir le modèle `gap ≈ a + b·draws` (R²=0,09) |

Seuils de lecture (à appliquer par fenêtre stable, hors boot) : part
`nus1+nus2`/`total_us` et part draws petits lointains rapportées au
`renderer per frame` de la même fenêtre (contrôle de cohérence :
`draws` drawgroups ≈ `g_stats.draws` de la fenêtre ; `total_us` ≈ temps
draw CPU). Si `d_unk` > 50 % des draws, la dimension distance est réfutée
sur ce proxy — ne pas conclure sur (b)/(c) par distance.

Décision produit superviseur/Maxime inchangée (`STRATEGY-DRAWS`) : budget
visuel (seuil de distance, saccade) arbitré par elle, aucune piste
implémentée sans cette mesure.

## Build livré (bac neuf POSIX, recette témoin corrigée)

Bac Harbor **neuf** `gta-drawgroups-0147` (`sbx_ydzsr75vqr`, xlarge, POSIX),
clone `git` direct de `perf/drawgroups` @`ffbb96b6` depuis GitHub (aucun
bundle/archive sur noext ; `out-gta` + `wgpu-native` repris du bac témoin
`witness-posix` par lien signé `gridanchor-inputs.tgz`, md5
`6e97f80530e6937401de45eafb77879d` vérifié des deux côtés).
Recette témoin : `cmake/toolchain-posix.cmake` (GCC 14-posix explicite),
`RelWithDebInfo`, `PS3BASE_BUILD_UWP_DLL=ON`, `PS3BASE_EXPORT_GATE=OFF`,
`PS3BASE_UWP_PROFILE=gta`, `PS3BASE_UWP_TITLE_ID=BLES02219`,
`GENERATED_DIR=out-gta/ppu`, `SPU_NATIVE_GEN_DIR=out-gta/gen/spu`,
`GOWA_SPU_GENERATED_DIR=out-gta/spu`, `WGPU_DIR=third_party/wgpu-native`,
cible `ps3base_uwp` seule, `-j8`,
`x86_64-w64-mingw32-strip --strip-all`,
`PS3BASE_BUILD_ID=drawgroups-0152`. Artefact :
`_candidates/gta/drawgroups-0152.dll` (md5
`1714f97595c0b38bb1ab0f0424cb112c` relu en flux NAS = bac, 63 580 160 o)
+ `.json` (`fields_to_extract`). Préflight `dll-preflight.py --profile gta`
**OK** (rc 0) : 12 DLL, `KERNEL32=77`, `libwinpthread-1=11`,
`wgpu_native=51`, exports 6/6, delta PE = 0, build-id lu à l'ancre
exacte. Chaînes binaires (bac et NAS relus en flux) : `drawgroups:` ×1
ASCII, `drawgroups-0152` ×1 ASCII. Aucun run console dans cette livraison.
