# VARIANT-PRESENTMODE — mode de présentation et nombre d'images paramétrables (BUILD only, aucun run)

Branche `perf/presentmode` depuis `76ae9448` (base qui marche `c36ba73b`).
Commit levier : `d785c146` ; fix cast `WGPUNativeSType` : `b2c2b742`.
Artefact livré :
`_candidates/gta/presentmode-0012.dll` (67 834 391 o, md5 relu en flux
`fb2680f6cc7b189468cdcc0a5f836bde`) + `.json` compagnon. Préflight gta :
**OK** (12 DLL == référence, `KERNEL32=77`, posix, wgpu 51, 6 exports,
build-id `presentmode-0012` lu à l'ancre exacte, queue COFF seule admise).
`.text` brut : 60 683 776 o (0x39df600 ; référence locale non strippée
61 527 552 o — le delta est le strip `--strip-debug`, comme pour le
témoin `witness-1950` : 63 578 112 o, md5
`078a9bb5926204a7d0c6e8a62d18beab`).

## Question

La famille b (« swapchain pleine ») : rendre le mode de présentation et le
nombre d'images paramétrables au lieu du `Fifo`/`BufferCount=2` codés en
dur, journaliser les attentes de présentation, et mesurer en session si
les images ≥ 50 ms tombent.

## Levier réel sur console : la coquille, pas la surface wgpu

Le chemin de présentation vivant sur console est la **coquille D3D11**
(`panel_dx.cpp`, compilée dans `Grove.exe`) :

- `ps3base_uwp_gpu_preinit` n'est jamais appelé (`if (false && preinit)`
  dans `our_app.cpp`, commenté « preinit disabled for good:
  wgpuSurfaceConfigure crashes inside our wgpu build on a SwapChainPanel »)
  → `gpu::wgpu::set_panel` jamais exécuté → la surface wgpu du backend
  n'existe pas sur console. Les logs le confirment : `presenting, surface`
  = 0, `surface from panel` = 0, `device ready` = 1.
- `panel_dx` crée le swapchain de composition (`FLIP_SEQUENTIAL`) et boucle
  sur `Present1(1, 0, &pp)` sans trame nouvelle toutes les 2 ms.

Le patch touche donc **les deux chemins** :

1. **Coquille** (`panel_dx.cpp`) — levier vivant :
   - `PS3BASE_PRESENT_MODE` : `0` → comportement historique exact
     (SyncInterval 1, 2 buffers) ; `fifo` → SyncInterval 1 ; défaut /
     autre → Immediate (SyncInterval 0).
   - `PS3BASE_PRESENT_IMAGES` : `BufferCount` borné [2, 4], défaut 2.
   - Lecture une fois (`presentmode_read_env`), avant `BufferCount`.
   - Log `presentmode: requested=… got=… images=N (dx)` une fois
     (`grove_log_appdata`).
   - Attente `Present1` chronométrée (`g_last_present_wait_us` autour de
     chaque appel, aux deux sites), ring 600 dans `present_loop`, log
     `present_wait_us p50=… p95=… max=… n=…` 1×/s. Le commentaire
     historique (l.693-695) rappelle pourquoi SyncInterval 0 avait été
     abandonné (« three frames presented, then the loop stopped ») —
     d'où le défaut Immediate **paramétrable** avec kill-switch `0`, à
     valider en session (risque tearing).
2. **Backend wgpu** (`wgpu_backend.cpp`, PC/Wine) — inerte sur console,
   explicitement marqué inerte dans les commentaires :
   - Sélection depuis `caps.presentModes` (vérifiés dans l'en-tête réel du
     drop : `Fifo=1`, `FifoRelaxed=2`, `Immediate=3`, `Mailbox=4`) :
     Immediate > Mailbox > Fifo ; `0`/`fifo` → Fifo historique.
   - Nombre d'images : l'en-tête n'a **pas** de `desiredImageCount` et
     `WGPUSurfaceCapabilities` ne porte aucun min/max → on utilise
     `WGPUSurfaceConfigurationExtras.desiredMaximumFrameLatency` (chaîné
     dans `cfg.nextInChain`), borné [2, 4] depuis
     `PS3BASE_PRESENT_IMAGES`, 2 si kill-switch.
   - Log `presentmode: requested=… got=… images=N` sur stderr ; attente
     mesurée autour de `wgpuSurfacePresent`, p50/p95/max sur fenêtre 600
     (1×/s, `LOG_INFO("wgpu", …)`).
   - Le `sType` de l'extras est un `WGPUNativeSType` (0x30008) : cast
     `static_cast<WGPUSType>(…)` comme à la ligne 2982 du même fichier —
     premier build refusé sans cast (`cannot convert WGPUNativeSType to
     WGPUSType`), corrigé par `b2c2b742` sans toucher à autre chose.
3. **Settings** (`settings.cpp`) : options avancées `present_mode`
   (`PS3BASE_PRESENT_MODE`, choix `0/fifo/immediate`, défaut `""`) et
   `present_images` (`PS3BASE_PRESENT_IMAGES`, défaut `2`) pour la
   persistance `settings.ini` + propagation env.

## Critère session (pas cette tâche — aucun run, aucune console)

- Images ≥ 50 ms par minute en baisse, et p99 en baisse.
- Captures t0/t30/t60 **obligatoires** (risque tearing avec Immediate) +
  verdict de fidélité, à produire par la session.
- Kill-switch de repli immédiat : `PS3BASE_PRESENT_MODE=0`.

## Build (bac neuf POSIX, recette corrigée)

Bac Harbor neuf `gta-presentmode-0005` (`sbx_mjl35nlmww`, xlarge), build
neuf `/workspace/probe/build` : toolchain posix explicite
(`cmake/toolchain-posix.cmake` repris du témoin, md5
`8374f61cf2478746facd2f32c396f67d` ; `poll_wait.h` md5
`d213cbd5ed18a964b744462d52d482e3`, build-local), `PS3BASE_BUILD_UWP_DLL=ON`,
`PS3BASE_EXPORT_GATE=OFF`, `PS3BASE_BUILD_ID=presentmode-0012`, profil gta
`BLES02219`, tables `out-gta`, drop wgpu repris du bac témoin
`witness-posix` par lien Harbor signé (md5 `out-gta` `52a00fa9…`, wgpu
`49529c48…`), cible `ps3base_uwp` seule, `-j8`, strip `--strip-debug`
(queue COFF seule admise — `--strip-all` aurait touché le delta PE).

Le code est arrivé dans le bac par bundle Git incrémental
(`76ae9448..d785c146`, 5 215 o, transféré par lien Harbor signé PUT) puis
`git apply` ; le fix cast a suivi le même chemin (patch complet
`67639f08…`). Aucun serveur HTTP sur noext, aucun fichier > 50 Mo dans
`/tmp` à aucun moment. Dépôt NAS par `smbclient` **dans le bac** vers
`_candidates/gta/` (auth reprise du bac témoin
`frames-timeline-build/xbox-smb-rw.auth` par lien signé, jamais exposée) :
`put` puis relecture intégrale en flux (`get /dev/stdout | md5sum`) —
DLL `fb2680f6…` bac = NAS = JSON ; JSON relu conforme (1 977 o).

## Coquille (`Grove.exe`) — reconstruite et déposée

`panel_dx.cpp` est compilé dans `Grove.exe` (clang `--driver-mode=cl`,
lld-link, arbre xwin `$XWIN`, `$WGPU_DIR`), pas dans la DLL : le levier
coquille ne prend effet qu'avec une coquille reconstruite. Aucun arbre
xwin n'existait dans les bacs sondés (`witness-posix`, `unif-uwp-xl`,
`lego-xl`, `gta-nopace-2342`) → provisionné dans le bac neuf :
`rustup stable` (Debian rustc 1.85 < 1.88 requis par xwin récent) +
`cargo install xwin 0.10.0` + `xwin --accept-license splat --output
/workspace/xwin` (SDK 10.0.26100, 631 Mo). xwin 0.10 met les headers
winrt en minuscules : symlinks de casse Windows créés dans l'arbre
(`Windows.Foundation.Collections.h` etc., ~2 200 liens) — sans toucher
au code du dépôt. Build : `GROVE_BUILD_ID=presentmode-0012
tools/xbox/build-shell.sh` → `Grove-presentmode-0012.exe` (296 960 o,
md5 `fa0ce0c4def14dcd971fc8a228b050e7`, build-id et chaînes
`presentmode:`/`present_wait_us`/`PS3BASE_PRESENT_*` vérifiés dans le
binaire ; référence NAS `gta-unif/Grove.exe` : 295 424 o). Déposée dans
`_candidates/gta/` par `smbclient` dans le bac, md5 relu en flux
conforme, + `.json` compagnon.

Le couple livré est donc : `presentmode-0012.dll` (backend wgpu inerte
sur console + settings) **et** `Grove-presentmode-0012.exe` (levier
coquille vivant). Tester la DLL avec l'ancienne coquille ne mesure que
le chemin wgpu.

Aucun run, aucune console.
