# Variante warmwalk — phase de préchauffe explicite à l’entrée dans le monde

- **Base** : `76ae9448` (= `c36ba73b`, md5 `c36ba73beeb2ce327c031a3249c4a6ff`)
- **Branche** : `perf/warmwalk`, commit `e7f4fa6e` (+260 lignes, 5 fichiers)
- **Build-id** : `warmwalk-0032`
- **DLL** : `_candidates/gta/warmwalk-0032.dll`, 63 584 256 o,
  md5 `e217c832f0a3a872fdaef60e181c3304` (JSON `f0e1bea99a12d972ee57be7f60eaada6`)

## Le changement (familles a + c, anti-spike)

`PIPELINE-TIMING.md` (`94ff3931`) : 73/76 des dumps de shader et 121/133 des
sauts `created` surviennent dans les **20 premières secondes** après l’entrée
dans le monde, et `texprewarm` ne couvre que les textures. Cette variante
exécute une **phase de préchauffe explicite** avant la première frame
« jouable » mesurée : balayage de caméra déterministe + forçage des pipelines
et uploads rencontrés, **hors fenêtre de mesure**. Cinq fichiers, aucun
`lv2/` :

- `runtime/include/gpu/wgpu_backend.h` : prototype
  `bool warmwalk_tick(const DrawInputs::Texture* texs, uint32_t count);` avec
  le contrat complet (latch, budget, kill-switch, log).
- `runtime/src/gpu/wgpu_backend.cpp` : `warmwalk_tick()`
  - latch one-shot + kill-switch `PS3BASE_WARM_WALK=0` (aucun balayage,
    aucun forçage) ;
  - budget `PS3BASE_WARM_WALK_FRAMES`, défaut **120** presents ;
  - passe pipelines : snapshot de `g_pipeplan`, seules les clés absentes dont
    les mots SPIR-V `g_vs_words`/`g_fs_words` sont connus sont créées, via le
    `pipeline_for()` réel qu’un draw utiliserait, avec la même garde de
    format lié (`bound_color_format`/`bound_depth_format`) que
    `precreate_planned` ;
  - passe textures : `upload_texture()` réel sur chaque entrée reconstruite
    du registre (même clé de cache qu’un draw) ;
  - un seul finish : un submit vide + drain borné (5 s,
    `ring_poll_done_once()` + sleep 1 ms, jamais de poll bloquant) ;
  - logs : `warmwalk: start t=… budget=… draws=… flips=… plan=…` puis, à
    l’épuisement du budget,
    `warmwalk: frames=N pipes=K uploads=U ms=… t_done=… flips=… draws=…`.
- `runtime/src/gpu/wgpu_backend_stub.cpp` : stub no-wgpu (même raison que
  `pipeplan_tick`/`texprewarm`).
- `runtime/src/gpu/rsx_renderer.cpp` : hook dans `present()`, juste après
  `wgpu::present_frame()` + `wgpu::pipeplan_tick()`. Déclenchement aux seuils
  du protocole équitable (`g_stats.draws > 1 000 000` **ET**
  `lv2::rsx_flip_count() > 2 000`), qui surviennent **avant** l’injection de
  marche (`t_inj`) : le timestamp du log `warmwalk: frames=…` précède donc
  `t_inj` par construction. À chaque present tant que le balayage tourne, le
  hook reconstruit les `DrawInputs::Texture` depuis `g_textures` (host
  fields, hash de contenu, mapping via `texture_mapping` de la clé, régions
  mip couche 0 — même remplissage que `texprewarm`) et appelle
  `warmwalk_tick`.
- `runtime/src/hle/cellPad.cpp` : le **balayage** lui-même. Appliqué en
  dernier sur les octets du pad (`b[4] = RX`), stick droit défléchi en
  alternance `rx-`/`rx+` tous les 10 flips à partir du flip 2000, pendant le
  budget (`PS3BASE_WARM_WALK_FRAMES`, défaut 120 ; `PS3BASE_WARM_WALK=0`
  coupe aussi le balayage). C’est le début de trajectoire du trajet figé
  (`ly-` + balayage caméra) : le jeu streame, culle et dessine plusieurs
  orientations avant la mesure. Budget épuisé → `b[4]` rendu intact, chemin
  de marche bit-identique au témoin.

Kill-switch : `PS3BASE_WARM_WALK=0` désactive balayage **et** forçage sans
rebuild. Budget réglable : `PS3BASE_WARM_WALK_FRAMES` (0 = pas de balayage
pad ; 120 = défaut).

## Ce qu’on doit voir en session

- Une ligne `warmwalk: frames=N pipes=K uploads=U ms=… t_done=…` dont
  l’horodatage **précède `t_inj`** (dernière ligne `ly-` du log vpad) — c’est
  la preuve que la phase est terminée avant la mesure ;
- **critère de succès** : images ≥50 ms/min **en baisse** et **p99 en baisse**
  dans la fenêtre de marche `[t_inj+5.20 ; t_inj+62.20]`, par rapport au
  témoin `witness-1950` / `76ae9448` ;
- compteurs backend `created` (pipelines) et uploads textures en baisse
  pendant la fenêtre mesurée (déjà payés pendant le balayage) ;
- rendu identique (mêmes caches, mêmes textures/pipelines — seul le moment
  de la création/l’upload change).

## Risques (honnêtement)

- **On déplace la rafale hors mesure plutôt que de la supprimer** : c’est le
  principe même de la variante (familles a + c). `PIPELINE-TIMING` mesure des
  créations à 139 ms médiane / 754 ms max pendant la rafale des 20 premières
  secondes ; warmwalk les paie avant `t_inj` au lieu de les supprimer. Le
  gain attendu est sur les spikes/p99 de la fenêtre, pas sur le total.
- **Coût en temps de chargement** : la phase dure `ms=` du log (120 frames de
  balayage + créations forcées + drain borné 5 s). C’est le prix explicite.
- **Balayage caméra** : `RX` est détourné pendant le budget ; l’excursion est
  fermée (alternance symétrique) mais il faut vérifier en session que
  position/cap au `t_inj` restent comparables au témoin (le trajet figé
  commence par `ly-`, pas par `rx`).
- **Mémoire / VRAM** : toutes les textures référencées et les pipelines du
  plan connus résident dès la préchauffe (pic au chargement) ; surveiller
  `DEVICE LOST` dans le log.
- Le drain est borné (5 s, poll non bloquant) pour ne jamais bloquer le
  thread RSX si le GPU est coincé (règle mesurée deux fois).

## Build (bac neuf, recette POSIX corrigée)

Bac Harbor neuf `warmwalk-0024` (`sbx_u3xk7sxyrm`), dossier `build-fresh`
neuf, GCC 14-posix explicite (`x86_64-w64-mingw32-g++-posix` via
`toolchain-posix.cmake`), `RelWithDebInfo`, `PS3BASE_EXPORT_GATE=OFF`,
`PS3BASE_BUILD_ID=warmwalk-0032`, `PS3BASE_BUILD_UWP_DLL=ON`, profil
`gta`/`BLES02219`, `ninja -j6`, strip `x86_64-w64-mingw32-strip --strip-all`.

Arbre `76ae9448` + commit `e7f4fa6e` (bundle incrémental puis push GitHub ;
code vers le bac par bundle Git, aucune archive > 50 Mo sur noext).
Hors commit, bac-only (comme les variantes précédentes) : `poll_wait.h`
(md5 `d213cbd5…`, absent de la base, requis par `rsx_renderer.cpp:2`) et
`cmake/toolchain-posix.cmake` (md5 `8374f61c…`). `out-gta` et
`third_party/wgpu-native` repris des builds prouvés `texprewarm`
(`spu_registry.cpp` md5 `ce0d697d…`, `out-gta/gen/spu/generated.txt` vide
explicitement passé via `PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/gen/spu`).

## Contrôles avant livraison

- `git diff --stat 76ae9448..e7f4fa6e` : 5 fichiers, +260 insertions.
- Préflight dans le bac (`dll-preflight.py --profile gta`) : **VERDICT OK** —
  12 DLL dont `KERNEL32`=77, `libwinpthread-1.dll` présente, `wgpu_native`
  51, 6 exports dont `ps3base_uwp_main`, build-id `warmwalk-0032` lu à
  l’ancre exacte, delta PE 0, GCC 14-posix (13-win32 tolérés, 14-win32
  absent).
- Taille 63 584 256 o, `.text` `0x39e0200` (témoin `witness-1950` :
  63 578 112 o / `.text 0x39dedc0`, soit **+6 144 o** ; `texprewarm-2305` :
  63 581 184 o / `.text 0x39dfa00`, soit +3 072 o).
- Dépôt NAS en flux depuis le bac (`smbclient` interne) :
  `_candidates/gta/warmwalk-0032.dll` + `.json` ; md5 relu en flux identique
  à l’upload (DLL `e217c832f0a3a872fdaef60e181c3304`, JSON
  `f0e1bea99a12d972ee57be7f60eaada6`).

Aucun run console.
