# DLL Xbox UWP depuis `unifie`

## La couture : un profil par paquet, aucun réglage de jeu dans le code commun

`CMakeLists.txt` (lignes 1830-1850) :

```cmake
set(PS3BASE_UWP_PROFILE "gta" CACHE STRING "Game profile compiled into the UWP DLL (gta|lego)")
set(PS3BASE_UWP_TITLE_ID "BLES02219" CACHE STRING "Title id of the game packaged as UWP")
target_compile_definitions(ps3base_uwp PRIVATE PS3BASE_UWP=1
    PS3BASE_UWP_PROFILE="${PS3BASE_UWP_PROFILE}"
    PS3BASE_UWP_TITLE_ID="${PS3BASE_UWP_TITLE_ID}")
if(PS3BASE_UWP_PROFILE STREQUAL "gta")
    target_sources(ps3base_uwp PRIVATE runtime/src/game/profile_gta.cpp)   # + PS3BASE_PROFILE_GTA=1
elseif(PS3BASE_UWP_PROFILE STREQUAL "lego")
    target_sources(ps3base_uwp PRIVATE runtime/src/game/profile_lego.cpp)  # + PS3BASE_PROFILE_LEGO=1
else()
    message(FATAL_ERROR "PS3BASE_UWP_PROFILE must be gta or lego")
endif()
```

et ligne 206, les deux profils sont retirés du GLOB partagé :

```cmake
list(REMOVE_ITEM GOWA_RUNTIME_SOURCES ".../runtime/src/game/profile_gta.cpp" ".../runtime/src/game/profile_lego.cpp")
```

Preuve sur les deux configurations, dans `unif-xl` :

```
$ grep -c 'profile_gta.cpp' /workspace/uwp-build/build.ninja     -> 3
$ grep -c 'profile_lego.cpp' /workspace/uwp-build/build.ninja    -> 0
$ grep -o 'PS3BASE_UWP_PROFILE=[^ ]*' /workspace/uwp-build/build.ninja | head -1  -> PS3BASE_UWP_PROFILE=\"gta\"
$ grep -o 'PS3BASE_UWP_TITLE_ID=[^ ]*' ... | head -1              -> PS3BASE_UWP_TITLE_ID=\"BLES02219\"
$ grep -c 'profile_gta.cpp\|profile_lego.cpp' /workspace/build-rc2/build.ninja    -> 0
```

Le build PC ne compile donc aucun profil, et le paquet UWP en compile exactement
un, choisi par `PS3BASE_UWP_PROFILE`. C'est ce que « un réglage de jeu passe par
son profil » veut dire ici : rien de GTA n'est appliqué à LEGO ni au PC.

## Ce qui manquait, et qui est réglé

Le lien vers wgpu n'avait pas de bibliothèque d'importation Windows : le drop du
dépôt (`third_party/wgpu-native/lib/libwgpu_native.a` / `.so`) est de l'ELF
Linux. La DLL `wgpu_native.dll` du Windows VM a servi de source :

```
x86_64-w64-mingw32-gendef wgpu_native.dll -o wgpu_native.def
x86_64-w64-mingw32-dlltool -d wgpu_native.def -l libwgpu_native.dll.a -D wgpu_native.dll
```

avec les en-têtes de `gta-xbox-runtime/third_party/wgpu-native/include/`.
`PS3BASE_UWP_PROFILE`/`PS3BASE_UWP_TITLE_ID` sont lus par
`runtime/src/platform/uwp_entry.cpp`, qui s'en sert pour nommer l'image invitée
et pour trouver `/dev_hdd0/game/<id>`.

## Le piège `WGPU_DIR` (corrigé)

Ligne canonique : `-DWGPU_DIR=/workspace/wgpu-hdr`. Le configure doit afficher
exactement `-- WebGPU backend: wgpu-native at /workspace/wgpu-hdr` ; toute autre
bannière signifie que le backend n'est pas celui-là.

`disabled … (stub)` : la DLL se charge, l'invité démarre, **écran noir avec le
son**, et zéro ligne `wgpu` dans `gowa.log`.

Contrôle d'une seconde sur toute DLL :
```
$ objdump -p fichier.dll | grep -c 'DLL Name: wgpu_native.dll'
1
```
Un `0` est un stub, il faut `>= 1`. Et `WGPU_DIR` est **en cache** : un `-B`
réutilisé garde la mauvaise valeur, donc le passer à chaque configure.

Le premier configure Windows a été lancé sans `-DWGPU_DIR`, donc avec le défaut
`third_party/wgpu-native`. Ce dossier n'existait pas dans l'arbre de build : le
CMake prenait sa branche `else()`, compilait `wgpu_backend_stub.cpp` et
annonçait `WebGPU backend disabled (stub)`. L'exe aurait démarré, chargé le
disque, et n'aurait **rien rendu** — sans erreur, sans message.

Deux corrections, mesurées :

```
$ cp -a /workspace/wgpu/{include,lib,libwgpu_native.dll.a,wgpu_native.dll} \
        /workspace/unifie/third_party/wgpu-native/
$ cmake ... -DWGPU_DIR=/workspace/unifie/third_party/wgpu-native
$ grep -o 'PS3BASE_HAVE_WGPU' /workspace/win-build/build.ninja | head -1
PS3BASE_HAVE_WGPU
$ grep -c 'wgpu_backend.cpp' /workspace/win-build/build.ninja
5
```

`PS3BASE_HAVE_WGPU` défini et le vrai backend dans la cible : c'est la
différence entre un exe qui rend et un exe qui ne rend pas. Le même contrôle
doit être fait sur le build UWP — il imprime `WebGPU backend: wgpu-native at`
dans le configure quand il est correct.

## Le DLL est construit

Sandbox `unif-uwp-xl` (xlarge, dédiée à ce build — deux builds sur une sandbox se
ralentissent, mesuré à 56 compilateurs pour 16 cœurs) :

```
cmake -S /workspace/unifie -B /workspace/uwp-build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DPS3BASE_BUILD_UWP_DLL=ON \
  -DPS3BASE_UWP_PROFILE=gta -DPS3BASE_UWP_TITLE_ID=BLES02219 \
  -DWGPU_DIR=/workspace/unifie/third_party/wgpu-native \
  -DPS3BASE_GENERATED_DIR=/workspace/gta-src/out-gta/ppu \
  -DGOWA_SPU_GENERATED_DIR=/workspace/gta-src/out-gta/spu \
  -DPS3BASE_SPU_NATIVE_GEN_DIR=/workspace/gta-src/out-gta/gen/spu
```

Sortie :

```
-- WebGPU backend: wgpu-native at /workspace/unifie/third_party/wgpu-native
BUILD_EXIT=0
$ file ps3base_uwp.dll
ps3base_uwp.dll: PE32+ executable for MS Windows 5.02 (DLL), x86-64, 19 sections
$ x86_64-w64-mingw32-objdump -p ps3base_uwp.dll | grep -ci wgpu_native
1
$ x86_64-w64-mingw32-nm ps3base_uwp.dll | grep -c GtaProfile
7
596 045 317 o avec les symboles de débogage, 67 781 131 o après
`--strip-debug`.
```

L'import de `wgpu_native.dll` et les sept symboles de `GtaProfile` prouvent les
deux choses qui comptent : le backend WebGPU est le vrai (pas le stub), et le
profil compilé est celui de GTA — pas de réglage LEGO ni commun.

### Le défaut de portabilité trouvé par ce build

`runtime/src/hle/cellRtc.cpp` appelait `timegm` et `gmtime_r`, qui sont POSIX :
MinGW déclare `_mkgmtime` et `gmtime_s`, et le configure UWP s'est arrêté sur
`cellRtc.cpp:142`, `:164`, `:168`. C'est la même classe que `__declspec` et
`THREAD_PRIORITY_HIGHEST` : du code qui n'avait jamais été compilé ailleurs que
sur Linux. Corrigé par trois lignes sous `#if defined(_WIN32)`, sémantique
inchangée (UTC, sans fuseau hôte).
