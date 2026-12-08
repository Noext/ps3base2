# Pieges rencontres

Une entree par probleme reel : le **symptome** (ce qu'on lit), la **cause**, la **solution**.
Alimente au fil de l'eau ; chaque ligne a ete vue, pas supposee.

## Build Windows (mingw)

### `undefined reference to image::images` (ou `ppu::hook_flags`)
- Symptome : le lien echoue sur les tables du lift, alors que le fichier qui les definit est
  dans le lien.
- Cause : ces symboles sont declares `__attribute__((weak))` pour qu'un test puisse se lier
  sans code recompile. ELF resout la reference faible a zero ; **PE/COFF ne sait pas faire
  ca** : mingw emet une reference externe et un « weak external » que le linker ne lie pas.
- Solution : `runtime/include/runtime/image.h` definit `PS3BASE_WEAK_TABLE` vide sous
  Windows ; un binaire sans lift fournit alors une table vide explicite
  (`tests/platform_image_table.cpp`). Meme chose pour `ppu::hook_flags`.

### `.debug_info` : `undefined reference` alors que le code se lie
- Symptome : seules les references de la section de debogage apparaissent.
- Cause : meme symboles faibles, mais vus par les informations DWARF.
- Solution : la table est **forte** sous Windows (voir ci-dessus) ; le probleme disparait.
  (Piste intermediaire, insuffisante : compiler ce fichier en `-g0`.)

### `undefined reference to WaitOnAddress` / `WakeByAddress*`
- Cause : ces fonctions vivent dans `synchronization.lib` dans le SDK Windows, pas dans
  `kernel32.lib`.
- Solution : lier `synchronization` (fait dans la cible `PS3BASE_PLATFORM_ONLY`).

### Un build Windows complet est tres lent alors que la machine annonce 4 cœurs
- Symptome : 20 a 40 minutes pour une vingtaine de fichiers du lift.
- Cause : l'hote est partage (charge 17-21 sur 4 cœurs mesures) ; chaque `cc1plus` n'obtient
  qu'un quart de cœur.
- Solutions, dans cet ordre : `-DPS3BASE_GENERATED_OPT=-O0` pour obtenir un premier binaire
  fonctionnel (mesure : 5 s par fichier du lift a pleine vitesse, 12 s en `-O1`, ~2 s de plus
  par fichier et par point d'optimisation), `-DCMAKE_BUILD_TYPE=Release` (pas d'informations
  de debogage), et reserver `sandbox_measure_claim` aux mesures de cadence, pas aux builds.
### `err:module:import_dll Library libwinpthread-1.dll ... not found`, statut `c0000135`
- Symptome : le `.exe` ne demarre pas sous Wine, sans aucune sortie du programme.
- Cause : mingw lie dynamiquement sa bibliotheque C++ par defaut ; un prefix Wine nu n'a pas
  ces DLL.
- Solution : `set(CMAKE_EXE_LINKER_FLAGS_INIT "-static")` dans le fichier de chaine d'outils.
  Un paquet de console ne peut de toute facon pas compter sur des DLL exterieures.

### `fatal error: execinfo.h` / `dlfcn.h` / `ucontext.h`
- Cause : en-tetes POSIX.
- Solution : `backtrace_port.cpp` (CaptureStackBackTrace), `symbols.cpp` (module + offset),
  `cellFiber.cpp` (fibres Win32).

### `error: expected 'catch' before '__except'`
- Cause : `__try`/`__except` sont du SEH MSVC ; mingw-GCC ne les implemente pas.
- Solution : garde `#if defined(_MSC_VER)`, repli sans filet pour mingw. Le build console est
  MSVC et garde la protection.

### `'quick_exit' is not a member of 'std'`
- Cause : libstdc++ de mingw ne declare pas `std::quick_exit`.
- Solution : `ExitProcess(code)` sous mingw, meme effet observable (arret immediat, code de
  sortie conserve, pas de destructeurs).

### `'localtime_r' was not declared`
- Cause : le CRT Windows n'a pas `localtime_r` ; il a `localtime_s`, arguments inverses.
- Solution : un helper `local_time()` a **un seul endroit** (deux sites d'appel avaient
  divergé).

### `cannot convert 'const wchar_t*' to 'const char*'` sur `path::c_str()`
- Cause : `std::filesystem::path::value_type` est `wchar_t` sous Windows.
- Solution : `path().string()` avant l'appel C.

### `'setenv' was not declared in this scope`
- Cause : POSIX ; le CRT Windows a `_putenv_s`.
- Solution : `runtime/include/runtime/compat.h` fournit `setenv`/`unsetenv` pour Windows.

### `logical_cpus()` renvoie 0 sous Wine
- Symptome : `platform_contract` echoue sur « at least one CPU », sur une machine a 4 cœurs.
- Cause : `GetProcessAffinityMask` reussit mais renvoie un masque vide sous Wine.
- Solution : repli sur `GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)`, qui est aussi la
  bonne reponse sur une machine a plus de 64 cœurs.

## Execution sous Wine

### `err:winediag:nodrv_CreateWindow` / `XDG_RUNTIME_DIR is invalid`
- Ce n'est pas une erreur du programme : Wine n'a pas d'ecran. Sans fenetre il continue ;
  avec fenetre il faut `Xvfb`.

### `it looks like wine32 is missing`
- Bruit : les binaires sont x64. Ignorer, sauf si on veut lancer du 32 bits.

### Un programme D3D12 s'arrete a la creation du peripherique
- Cause : `d3d12.dll` de Wine est un talon.
- Solution : vkd3d-proton + `WINEDLLOVERRIDES="d3d12=n,b"`.

## Plateforme / conception

### `presenter.cpp` compile sous Windows mais n'ouvre aucune fenetre
- Cause : la branche SDL est sous `#ifndef _WIN32` ; le chemin Windows est un `CreateWindowExW`
  + `VK_KHR_win32_surface` (herite du port Windows d'origine), inutilisable en UWP.
- Solution pour l'UWP : `CoreWindow` + `CreateSwapChainForCoreWindow` (etape 4, non ecrite).

### Un jeu lit ses fichiers par `/dev_bdvd/...`
- Cause : c'est le chemin console, que le VFS traduit vers `PS3BASE_DISC_DIR` sous Linux.
- Sous UWP il n'y a pas de chemin arbitraire : le VFS doit pointer vers le paquet ou
  `ApplicationData`.

### Device Portal : `403 Forbidden: CSRF Token Invalid`
- Cause : les POST du portail exigent l'en-tete `X-CSRF-Token`, obtenu par
  `GET /api/auth/csrf-token` avec l'authentification Basic.
- Solution : `tools/xbox/deploy.sh` fait le GET d'abord ; sans jeton, rien ne passe.

### Installation du paquet : `0x80073CF0`
- Cause : la console ne fait pas confiance au certificat de signature.
- Solution : installer le certificat sur la console **avant** le paquet (Device Portal ->
  certificats, ou l'option du portail). Microsoft documente que le certificat accompagne le POST
  pour IoT et Windows Desktop, pas pour Xbox.

### wgpu ne peut pas presenter dans une application UWP
- Cause : `wgpu-hal` cree sa chaine D3D12 sur un HWND ; une application UWP a un `CoreWindow`
  (`CreateSwapChainForCoreWindow`). La PR `gfx-rs/wgpu#9214` « WinRT » a ete fermee sans fusion.
- Solutions : patcher la surface cote `wgpu-hal`, ou rendre hors ecran et copier dans la chaine
  UWP. A trancher par la mesure (voir le plan du cas GTA).

### SDL3 ne compile pas en UWP
- Cause : le backend WinRT/UWP a ete supprime de SDL3 en 2024 (PR #10731).
- Solution : couche fenetre/entrees UWP dediee (`CoreWindow`, `Windows.Gaming.Input`).

### `multiple definition of "TLS init function for …"`
- Symptome : au lien, une fonction d'initialisation TLS par unite de compilation pour la meme
  variable `inline thread_local`.
- Cause : COFF ne fusionne pas les initialisations TLS d'une variable `inline thread_local` a
  constructeur non trivial, contrairement a ELF (COMDAT).
- Solution : sous Windows, une **fonction** locale au fil (`t_stage_ref()`) au lieu de la
  variable ; l'acces s'integre au site d'appel. Voir `runtime/include/runtime/pgwrite.h`.

### `multiple definition of std::ostream::operator<<(int)`
- Cause : `gowa_stubs.cpp` declarait des talons pour `_ZNSolsEi`/`_ZNSolsEj`. Avec une
  libstdc++ **partagee**, le symbole de l'executable masque celui de la bibliotheque et le
  doublon est invisible ; en liaison statique il explose.
- Solution : supprimer ces talons. On ne stubbe jamais un operateur de la bibliotheque
  standard : s'il manque, c'est la bibliotheque qui manque a l'edition de liens.

### `undefined reference to anim::hooks(unsigned long long&)` (et 25 autres)
- Cause : les reecritures SPU de God of War sont absentes de ce disque, donc leurs fichiers ne
  sont pas compiles ; `gowa_stubs.cpp` les remplace, mais ses noms casses sont ceux de LP64
  (`unsigned long&`). Sous Windows x64, `long` fait 32 bits et `uint64_t&` se casse en `Ry`.
- Solution : une seconde serie de talons, noms **releves par `nm -u`** sur les objets qui les
  referencent, jamais recopies de memoire.

### `undefined reference to image::landmarks / function_spans / inline_hook_sites`
- Cause : le lift du jeu precede ces tables optionnelles ; sous ELF la declaration faible vaut
  zero, sous PE/COFF c'est une reference forte non resolue.
- Solution : CMake cherche les symboles dans `table.cpp` et, s'ils manquent, compile
  `runtime/src/image_fallback.cpp` (tables vides, compteurs a zero).

### `undefined reference to MFStartup`, `D3DCompile`, `DwmEnableBlurBehindWindow`
- Cause : bibliotheques Windows non listees (Media Foundation pour cellVdec, D3DCompiler pour
  le lanceur, DWM pour ses effets).
- Solution : `mfplat mfreadwrite mfuuid ksuser d3dcompiler dwmapi` en plus de
  `dbghelp winmm synchronization` (cible Windows de `CMakeLists.txt`).

### `cannot convert std::wstring to LPCWSTR` dans le lanceur
- Cause : `CreateWindowW(..., window_title_w(), ...)` ; la conversion implicite n'existe pas.
- Solution : `.c_str()`. Le fichier n'avait jamais ete compile sous Windows.


### `wgpuInstanceWaitAny` panique (`src/unimplemented.rs:233`, `panic_cannot_unwind`)
- Cause : la release wgpu-native v29 Windows GNU n'implemente pas l'attente bloquante.
- Solution : attendre avec `WGPUCallbackMode_AllowProcessEvents` + `wgpuInstanceProcessEvents`
  dans une boucle (le mode d'une boucle de jeu, de toute facon). Voir `tools/xbox/probes/`.

### `unimplemented function d3d12core.dll.D3D12GetInterface` sous Wine
- Cause : `WINEDLLOVERRIDES="d3d12=n,b"` seul laisse Wine charger **sa** `d3d12core.dll`.
- Solution : nommer les deux : `WINEDLLOVERRIDES="d3d12,d3d12core=n,b"`, avec les deux DLL de
  vkd3d-proton copiees dans `system32`.

### D3D12 sous Wine : `Parent device is lost` a la creation du peripherique
- Symptome : l'adaptateur D3D12 est enumere, puis wgpu rapporte `no device -- Parent device is
  lost` ; cote vkd3d `d3d12_pipeline_state_init_compute: ... hr 0x80070057`.
- Constat mesure (2026-12-08, vkd3d-proton 2.14 et 3.2, kernel 6.14.11, wine 10) : la
  compilation du shader interne de vkd3d echoue apres la detection « AMDGPU broken kernel ».
- A faire : essayer une autre version de Wine, un reglage `VKD3D_CONFIG` qui evite ce chemin, ou
  valider D3D12 sur un Windows / sur la console. **Ne pas** conclure que wgpu ne marche pas :
  la meme sonde passe en Vulkan et relit la couleur exacte.


### `makeappx.exe` sous Wine : banniere puis code 1, sans message
- Cause (mesure, Wine 10.0 Debian) : `makeappx` utilise l'API des tables AVL de ntdll, qui est
  un **stub** dans cette version :
  `fixme:ntdll:RtlInitializeGenericTableAvl ... stub`, `RtlInsertElementGenericTableAvl ... stub`.
- Consequence : un MSIX ne se fabrique pas avec le Wine de la distribution ; il faut un Wine
  plus recent, un Windows, ou un outil Linux alternatif.

### D3D12 sous Wine : `Parent device is lost` (suite)
- Detail mesure : vkd3d-proton 2.12, 2.14 et 3.2 echouent tous les trois ;
  `skip_driver_workarounds` supprime l'avertissement « AMDGPU broken kernel » (kernel 6.14.11,
  plage concernee 6.10.0 a 6.15.8) mais **pas** l'echec ; le message qui reste est
  `vkd3d_compile_shader_stage: Failed to compile shader, vkd3d result -3` suivi de
  `d3d12_pipeline_state_init_compute: Failed to create Vulkan compute pipeline, hr 0x80070057`.
- Ce n'est donc ni la sonde ni wgpu : la **couche** D3D12-sur-Vulkan echoue sur cet hote.
  Valider D3D12 sur Windows ou sur la console, et garder Wine pour Vulkan.


### `wine: could not load kernel32.dll, status c0000135`
- Cause : prefixe Wine **a moitie cree** (un premier lancement interrompu).
- Solution : recreer le prefixe proprement (`WINEPREFIX=... wineboot -u`, laisser finir) ou
  reutiliser un prefixe sain. Mesure : un prefixe neuf cree par un run tue en cours de route
  donne exactement cette erreur au lancement suivant.

### `loader: cannot read ./bin/<jeu>/<image>.elf`
- Cause : le runtime a besoin de l'**ELF d'origine** (l'image PS3), pas seulement du lift.
- Solution : le poser a l'emplacement attendu (`bin/<jeu>/<image>.elf`), comme `bin/gta/EBOOT.elf`
  pour GTA et `bin/mc/mc.elf` pour Minecraft.


### D3D12 sous Wine : utiliser le d3d12 **de Wine**, pas vkd3d-proton
- Mesure 2026-12-08 : sans `WINEDLLOVERRIDES`, wgpu-native obtient un adaptateur D3D12,
  un peripherique, fait un clear et **presente 200 images** sur une fenetre Win32
  (`surface: 6 formats, present modes 3`).
- Avec vkd3d-proton (2.12/2.14/3.2) force en natif : `Parent device is lost`.
- Consequence : le chemin D3D12 se developpe et se valide sous Wine ; la console utilisera de
  toute facon le vrai pilote D3D12.


### Miroir wgpu : `pipeline rejected ... E5017: Shader model 5.1+ resource array`
- Cause : sous Wine, wgpu compile le HLSL avec le `d3dcompiler_47.dll` **de Wine**, partiel, qui
  refuse les tableaux de ressources ; le meme code passe par DXC sur Windows.
- Constat : les clears et les televersements de texture du miroir fonctionnent, les pipelines non.
- A faire : DLL de compilation native dans le prefixe (d3dcompiler ou dxcompiler), ou HLSL sans
  tableaux de ressources. **Ne pas** conclure que le miroir est faux.


### Miroir wgpu en D3D12 : fournir DXC, et retirer PointSize
- `WGPU_DX12_COMPILER=dxc` + `dxcompiler.dll`/`dxil.dll` (NuGet `Microsoft.Direct3D.DXC`) a cote
  de l'executable : le FXC de Wine refuse les tableaux de ressources (E5017), DXC non.
- `HLSL: Custom("Unsupported builtin PointSize")` : naga refuse le builtin ; la cible wgpu du
  decompilateur de vertex n'emet plus `gl_PointSize`.
- Apres ces deux corrections : 0 pipeline refuse, mais blocage du jeu vers 17 s pendant les
  premiers tirages du miroir (a instruire).


### Miroir wgpu en D3D12 sous Wine : blocage apres quelques tirages
- Symptome : pipelines crees (0 refus avec DXC), 4 a 8 tirages rejoues, puis plus rien ; le chien
  de garde ecrit son `status:` a ~17 s et le journal s'arrete (main_thread bloquee en attente).
- Mesure : identique avec `PS3BASE_WGPU_TRIVIAL_FS=1` (4 tirages avant le blocage), donc ce n'est
  pas la compilation du fragment shader ; le backend **Vulkan** de wgpu, lui, va jusqu'au bout et
  rend une image correcte.
- Conclusion : impasse **de l'environnement** (d3d12 de Wine), pas du port ; a reprendre sur un
  Windows ou sur la console. Ne pas y consacrer d'autres tours sous Wine.


### Presenter avec wgpu sous Wine + lavapipe : la boucle s'arrete
- Symptome : `wgpu: presenting, surface format 27 (2 formats)` puis plus de flips vers 15 s.
- Cause : presenter sur lavapipe/Xvfb via Wine ne consomme pas les images.
- A faire : re-tester sur Windows (D3D12 + DXC) ou sur la console ; le chemin sans `PS3BASE_WGPU_PRESENT`
  reste sain (captures ecrites).


### `sh: .: <config>: not found` alors que le fichier est la
- Cause : en `sh` POSIX, `. fichier` sans barre oblique cherche dans `PATH`.
- Solution : resoudre le chemin en absolu avant de charger (fait dans les quatre scripts).


### Device Portal d'une Series X : les quatre pieges qui font perdre une soiree
- `GET /api/auth/csrf-token` repond **404** : le jeton est un cookie pose par
  `GET /api/app/packagemanager/packages`, et il faut l'envoyer en `Cookie:` **et** en
  `X-CSRF-Token:` — sinon 403 vide.
- Envoi de paquet : HTTP/2 + `Expect:` de curl -> 403 ; `--http1.1 -H 'Expect:'` -> 202.
- Un 202 ne veut pas dire « installe » : lire `/api/app/packagemanager/state`.
- `0x8007000B` : le `Publisher` du manifeste doit etre exactement le sujet du certificat.
- Lancement : `appid` = AUMID **base64** en parametre d'URL, corps vide ; un exe Win32 ne se
  lance pas dans un paquet UWP (`400 Failed to launch the application.`, -2147219190).


### La capture d'ecran n'est pas a /api/resourcemanager/screenshot
- `/api/resourcemanager/screenshot` -> **404**.
- `GET /ext/screenshot` (et `?download=true`) -> **200**, PNG 1920x1080 de l'ecran affiche.
- L'application doit etre au premier plan ; Dev Home affiche les comptes du proprietaire, donc ne
  pas garder une telle capture dans un depot.

