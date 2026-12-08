# Journal des essais -- portage Xbox du runtime

Une ligne par essai, du plus ancien au plus recent. Le guide dit **comment faire**
([README.md](README.md)) ; ce journal dit **ce qui a ete tente**, avec le resultat chiffre.

| quand | essai | resultat mesure | garde / annule |
|---|---|---|---|
| 2026-12-08 | Compiler les 158 unites de `runtime/src` pour Windows x64 (mingw 14.2) | 120 passent deja ; 38 echecs dont 21 fichiers de jobs SPU GoWA (en-tetes generes absents) et 2 du lanceur ImGui ; **15 ecarts reels dans 8 fichiers** | mesure gardee |
| 2026-12-08 | Ajouter `runtime/symbols.{h,cpp}` (dladdr POSIX / module+offset Windows) et y brancher codewatch, ppu_runtime, hostsleep | 4 fichiers compilent, 0 erreur Windows | **garde** |
| 2026-12-08 | `backtrace_port` : `CaptureStackBackTrace` sous Windows | compile, meme contrat (trames a partir de l'appel) | **garde** |
| 2026-12-08 | `cellFiber` : fibres Win32 (`CreateFiberEx`/`SwitchToFiber`, `FIBER_FLAG_FLOAT_SWITCH`) | compile ; `cellfiber_contract` passe sous Wine | **garde** |
| 2026-12-08 | SEH `__try` sous mingw | refus du compilateur ; garde `_MSC_VER` + repli | **garde** |
| 2026-12-08 | `std::quick_exit`, `localtime_r`, `path::c_str()`, `setenv` sous Windows | 4 corrections, chacune avec sa branche documentee | **garde** |
| 2026-12-08 | Table du lift : reference faible sous PE/COFF | 8 references non resolues ; macro `PS3BASE_WEAK_TABLE` + table vide de test | **garde** |
| 2026-12-08 | Lier `synchronization` pour `WaitOnAddress` | lien ok | **garde** |
| 2026-12-08 | Lier statiquement le runtime mingw (`-static`) | les binaires demarrent dans un prefix Wine nu (avant : statut `c0000135`) | **garde** |
| 2026-12-08 | `logical_cpus()` sous Wine | renvoyait 0 ; repli `GetActiveProcessorCount` -> 4 | **garde** |
| 2026-12-08 | Executer les 12 tests de plateforme sous Wine | **12/12 passent** (platform_contract 18 verifications) | mesure gardee |
| 2026-12-08 | Memes tests compiles nativement pour Linux, gcc 14 puis clang 19 | **12/12 passent** dans les deux cas | mesure gardee |
| 2026-12-08 | Construire le **runtime complet + le jeu** pour Windows x64 depuis Linux (mingw), avec le lift GTA (out-gta) | configuration OK ; 288 cibles, `ps3base.exe` de 93 Mo ; 8 ecarts Windows supplementaires corriges (table du lift absente, TLS inline de pgwrite, SEH, `long` 32 bits dans les stubs GoWA, `std::ostream` stubbe a tort, libs MF/DWM/D3DCompiler, `LPCWSTR` du lanceur) | **garde** |
| 2026-12-08 | Lancer ce binaire Windows sous Wine sur la RX 6600 (RADV) | demarre, monte le disque BLES02219, cree une chaine Vulkan 1219x686, **901 flips en 26 s (~35 img/s)**, 4000+ flips sur un run de 87 s | mesure gardee |
| 2026-12-08 | Comparer les images presentees des deux binaires (Windows sous Wine / Linux natif) dans le meme bac a sable | **les deux sont noires** (moyenne 0) jusqu'a 110 s, avec ou sans `GOWA_HEADLESS_SURFACE=1` : l'artefact est celui que `docs/perf/ESSAIS.md` decrit deja, pas une regression Windows | mesure gardee ; preuve visuelle non obtenue |
| 2026-12-08 | Piloter le binaire Windows sans manette (`PS3BASE_VPAD_SCRIPT`, XInput absent sous Wine) | implemente cote Windows (le script existait seulement via SDL) ; le script est lu, les appuis appliques ; la scene reste noire | **garde** |
| 2026-12-08 | Capturer l'image du binaire Windows sous Xvfb + lavapipe (`import -window root`) | ecran de chargement a 40 s, cinematique a 65 s, monde 3D a 90 s : **la preuve visuelle existe** ; a noter, `PS3BASE_DUMP_FRAMES` reste noir pour les deux binaires | **garde** |
| 2026-12-08 | Mesurer la cadence du binaire Windows sous Wine sur la RX 6600 (RADV) | 43,7 img/s de moyenne a 55 s (~49,6 locale), 31,7 img/s a 125 s, 3961 flips en 124,8 s | mesure gardee |
| 2026-12-08 | Sonder wgpu-native avant de porter le rendu (`tools/xbox/probes/wgpu_probe.c`) | **Vulkan natif : PASS** (`pixel0 = 25 204 51 255`, la couleur demandee) ; **D3D12 sous Wine + vkd3d-proton 2.14 et 3.2 : adaptateur enumere puis `Parent device is lost`**, vkd3d n'arrivant pas a compiler son shader interne | mesure gardee ; le chemin D3D12 demande un Windows ou la console pour etre valide |
| 2026-12-08 | Chercher pourquoi le peripherique D3D12 tombe sous Wine | `wgpuInstanceWaitAny` panique dans la release v29 (contourne), `WINEDLLOVERRIDES` doit nommer `d3d12` **et** `d3d12core`, et la panne restante est dans vkd3d apres la detection « AMDGPU broken kernel » (kernel 6.14.11) | pieges documentes |
| 2026-12-08 | Faire tourner `makeappx.exe` (SDK BuildTools) sous Wine pour fabriquer un MSIX depuis Linux | l'outil demarre et affiche sa banniere, puis sort en code 1 : Wine 10 laisse `Rtl*GenericTableAvl` en **stub** | mesure gardee : paquet Linux a retenter avec un Wine plus recent ou un Windows |
| 2026-12-08 | Chercher une sortie D3D12 sous Wine (vkd3d 2.12/2.14/3.2, options `skip_driver_workarounds`, `single_queue`) | echec identique dans tous les cas : compilation du shader interne de vkd3d (`vkd3d result -3`) | **annule** : D3D12 se validera sur Windows/console |
| 2026-12-08 | Revalider le jeu sous Wine 11 (le bac a sable a ete mis a jour depuis Wine 10) | jeu en partie, capture d'une scene complete ; aucune regression | mesure gardee |
| 2026-12-08 | Rejouer le guide sur Minecraft jusqu'au binaire Windows | **build-mc/ps3base.exe de 126 302 007 octets** apres trois ecarts : lift ancien inconciliable avec le runtime (`bc_cond_at`), table de secours des symboles optionnels en « tout ou rien », chemins d'ELF du garde-fou d'exports | **garde** : le guide vaut pour un second jeu |
| 2026-12-08 | Corriger le garde-fou des tables optionnelles (definitions par table) et revalider GTA | `image_fallback.cpp` garde chaque table par un drapeau pose par CMake quand le lift la porte | correction |
| 2026-12-08 | Lancer le binaire Windows de Minecraft sous Wine (bonus de l'essai a blanc) | monte `BLES01976 01.00`, chaine Vulkan RADV, **flip 1 a 11 s**, `cellAudio` a 63 s ; il manquait seulement `bin/mc/mc.elf` au premier essai | mesure gardee |
| 2026-12-08 | Reprendre le constat D3D12 sous Wine, sans forcer vkd3d-proton | **la chaine complete marche** : adaptateur D3D12, peripherique, clear relu, puis **200 images presentees** sur une fenetre Win32 (6 formats, 3 modes de presentation), capture a l'appui | **garde** : le chemin console se developpe sous Wine |
| 2026-12-08 | Integrer le backend wgpu (explore/rR2) dans le binaire Windows | compile, se lie en statique, et **cree un peripherique D3D12 dans le processus du jeu sous Wine** (`wgpu: device ready beside the Vulkan renderer`, adaptateur annonce par le d3d12 de Wine) | **garde** ; reste les 26 accroches de tirage du renderer |
| 2026-12-08 | Choisir explicitement l'API wgpu (`PS3BASE_WGPU_BACKEND`) | sans la variable, wgpu prend Vulkan sous Wine : l'essai mesurait la mauvaise API ; avec `d3d12`, le peripherique se cree et le jeu continue | correction |
| 2026-12-08 | Porter les 26 accroches du renderer (patch explore/rR2) et lancer le miroir en D3D12 | le binaire se lie, le miroir fait les clears et televerse les textures (`mirror tex unit 0: 307200 bytes 640x480`), mais **tous les pipelines sont refuses** par le FXC de Wine (E5017 resource array) | **partiel** : geometrie non visible, cause identifiee hors du port |
| 2026-12-08 | Ajouter un talon pour construire sans la release wgpu-native | `wgpu_backend_stub.cpp`, garde par `#if !defined(PS3BASE_HAVE_WGPU)` ; le backend est garde par `#if defined(...)`. Les deux chemins compilent (verifie) | correction |
| 2026-12-08 | Lancer le miroir sur le backend **Vulkan** de wgpu | pipelines crees, tirages rejoues, captures correctes (logo Rockstar) : la couche miroir fonctionne | **garde** |
| 2026-12-08 | Lever le refus de pipeline en D3D12 | `WGPU_DX12_COMPILER=dxc` + dxcompiler.dll/dxil.dll leve E5017 ; refus suivant `Unsupported builtin PointSize`, corrige dans le decompilateur ; **0 pipeline refuse** ensuite, mais blocage du jeu vers 17 s | partiel |
| 2026-12-08 | Empaqueter / deployer sur la console | **non fait** : pas de Windows SDK ni de console disponible | en attente |
