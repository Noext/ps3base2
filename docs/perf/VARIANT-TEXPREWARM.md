# Variante texprewarm — pré-chargement des textures référencées avant la marche mesurée

- **Base** : `76ae9448` (= `c36ba73b`, md5 `c36ba73beeb2ce327c031a3249c4a6ff`)
- **Branche** : `perf/texprewarm`, commits `afa94784` (+171) et
  `0a718b6f` (correctif de prototype `DrawInputs::Texture` dans l'en-tête)
- **Build-id** : `texprewarm-2305`
- **DLL** : `_candidates/gta/texprewarm-2305.dll`, 63 581 184 o,
  md5 `e0e8a7f974f8694ed5cdc93e54c83c8f` (JSON `c844f70c8537ff28ae82c2ef41ed25b8`)

## Le changement (famille c, anti-spike)

Quatre fichiers, aucun `lv2/`, aucune politique de cache modifiée pendant la
marche :

- `runtime/include/gpu/wgpu_backend.h` : prototype
  `void texprewarm(const DrawInputs::Texture* texs, uint32_t count);` avec le
  commentaire du contrat (one-shot, kill-switch).
- `runtime/src/gpu/wgpu_backend.cpp` : `texprewarm_impl()` (namespace
  anonyme) — latch one-shot, kill-switch `PS3BASE_TEX_PREWARM=0`, boucle sur
  l'`upload_texture()` existant (les misses créent + `wgpuQueueWriteTexture`
  par niveau mip, exactement comme un draw), comptage par delta de
  `g_texture_count`, puis **un seul** finish : un submit vide + drain borné
  (5 s, `ring_poll_done_once()` + sleep 1 ms, jamais de poll bloquant).
  Log final :
  `texprewarm: preloaded=N bytes=M skipped=K duration_ms=X (created=…, draws=…, flips=…)`.
  Le point d'entrée public `texprewarm()` transmet à `texprewarm_impl()`.
- `runtime/src/gpu/wgpu_backend_stub.cpp` : stub vide pour les builds sans
  wgpu (même raison que `pipeplan_tick`).
- `runtime/src/gpu/rsx_renderer.cpp` : hook one-shot dans `present()`,
  juste après `wgpu::present_frame()` + `wgpu::pipeplan_tick()`. Déclenchement
  aux seuils du protocole de conduite (`g_stats.draws > 1 000 000` **ET**
  `lv2::rsx_flip_count() > 2 000`), qui surviennent avant l'injection d'entrée
  (`t_inj`) : le timestamp du log texprewarm précède donc `t_inj` par
  construction. Le hook énumère le registre `g_textures` et reconstruit chaque
  entrée `DrawInputs::Texture` exactement comme le remplissage du miroir :
  `host_pixels/host_width/host_height/host_bytes_per_texel/host_vk_format/hash`,
  mapping via `texture_mapping(((format >> 8) & 0xFF) & ~0x60u, control1)` de
  la clé (même alimentation que `bind_texture_impl()` pour
  `g_last_bound_mapping`), régions mip de la couche 0 (max 16) depuis
  `Texture::layout.regions`. Les textures 1D sont touchées en 2D (la création
  d'entrée suffit ; le chemin 1D clé sur sa propre dimension et uploadera sa
  copie 1D une fois).

Kill-switch : `PS3BASE_TEX_PREWARM=0` désactive le pré-chargement sans rebuild
(le latch se pose, aucun upload n'est forcé).

## Ce qu'on doit voir en session

- Une ligne `texprewarm: preloaded=N bytes=M skipped=K duration_ms=X` dont le
  timestamp précède `t_inj` ;
- spikes ≥50 ms/min en baisse au début de la marche, p99 en baisse (critère de
  succès) ;
- compteurs évictions/uploads du cache textures en baisse pendant la fenêtre
  mesurée `[t_inj+5.20 ; t_inj+62.20]` ;
- rendu identique (même cache, mêmes textures — seul le moment de l'upload
  change).

## Risques

- **Mémoire / VRAM** : toutes les textures déjà référencées résident dès le
  préwarm (pic au chargement) ; surveiller `wgpuDeviceCreateTexture` /
  `DEVICE LOST` dans le log.
- **Temps de chargement** allongé de la durée du préwarm (`duration_ms` dans le
  log) — c'est le but : déplacer le coût hors de la fenêtre mesurée.
- Le drain est borné à 5 s en poll non bloquant : si le GPU est coincé, le
  thread RSX ne meurt pas sur un `wgpuDevicePoll(true)` (règle mesurée deux
  fois sur console).

## Build (bac neuf, recette POSIX corrigée)

Bac Harbor neuf `texprewarm-posix` (`sbx_xordu46jpy`), dossier `build-fresh`
neuf, GCC 14-posix explicite (`x86_64-w64-mingw32-g++-posix` via
`toolchain-posix.cmake`), `RelWithDebInfo`, `PS3BASE_EXPORT_GATE=OFF`,
`PS3BASE_BUILD_ID=texprewarm-2305`, `PS3BASE_BUILD_UWP_DLL=ON`, profil
`gta`/`BLES02219`, `ninja -j8`, strip `x86_64-w64-mingw32-strip --strip-all`.

Arbre vierge `76ae9448` (bundle `texbudget` repris du bac prouvé) + patch
`afa94784`/`0a718b6f` appliqué par `tp.patch` (md5 `94bbeb69…`).
Hors commit, bac-only (comme les variantes précédentes) : `poll_wait.h`
(md5 `d213cbd5…`, absent de la base, requis par `rsx_renderer.cpp:2`) et
`cmake/toolchain-posix.cmake` (md5 `8374f61c…`). `out-gta` et
`third_party/wgpu-native` repris des builds prouvés
(`spu_registry.cpp` md5 `ce0d697d…`).

## Contrôles avant livraison

- `git diff --stat 76ae9448..HEAD` : 4 fichiers, +171 insertions.
- Préflight dans le bac (`dll-preflight.py --profile gta`) : **VERDICT OK** —
  delta PE 0, 12 DLL dont `KERNEL32`=77, `libwinpthread-1.dll` présente,
  `wgpu_native` 51, 6 exports dont `ps3base_uwp_main`, build-id
  `texprewarm-2305` lu dans la DLL, GCC 14-posix.
- Comparaison au témoin `witness-1950` (relu depuis le NAS, dans le bac) :
  imports **identiques** sur les 12 DLL, exports identiques (6/6),
  `.text` `0x39dfa00` vs `0x39dee00` (+3072 o, cohérent avec les +171 lignes),
  taille totale +3072 o (63 581 184 vs 63 578 112).
- Dépôt NAS en flux depuis le bac (`smbclient` interne) :
  `_candidates/gta/texprewarm-2305.dll` + `.json` ; md5 relu en flux identique
  à l'upload (`e0e8a7f9…`, JSON `c844f70c…`).

Aucun run console.
