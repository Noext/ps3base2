# Porter un jeu PS3 deja porte sous Linux vers la Xbox Series X

> ## REGLE ABSOLUE (console 192.168.100.6)
>
> **`local.privategrove.shell` (affiché « Grove shell »), actuellement en 0.8.282.0, est la
> RÉFÉRENCE QUI MARCHE. Interdiction totale d'y toucher** : aucune mise à jour, aucune
> désinstallation, **aucune écriture dans son `LocalState`**, aucun lancement par un agent.
>
> Tous les essais se font **uniquement** sur `local.privategrove.unif` (« GTA unifié »),
> enregistré depuis le partage `\\192.168.100.100\xbox-dev\gta-unif`. Un essai = remplacer
> `ps3base_uwp.dll` dans ce partage, puis relancer ce paquet-là.
>
> Cette règle doit figurer dans **chaque prompt de sous-agent** qui touche la console.
> Elle est écrite ici, en tête du guide, pour qu'aucun agent ne la découvre trop tard :
> la 0.8.282 n'est pas un paquet de test, c'est l'étalon de comparaison.

Ce guide s'adresse a quelqu'un -- ou a un agent -- qui n'a jamais fait de portage Xbox et qui
**part d'un titre deja jouable sous Linux avec ce runtime** (ps3base). L'exemple de bout en
bout est *GTA San Andreas* (PS3), mais rien ici ne lui est propre : ce qui depend du jeu est
dans **un fichier de configuration** (section [Ce qui depend du jeu](#ce-qui-depend-du-jeu)),
et le journal du cas GTA est dans le depot du port, pas ici.

Etat du guide : ecrit le 2026-12-08 sur la base d'un portage en cours. Les etapes 0 a 3 sont
**verifiees** sur ce runtime ; les etapes 4 a 6 decrivent le travail restant et disent
explicitement ce qui n'a pas encore ete execute. Chaque affirmation mesuree a une commande
et une sortie attendue.

---

## 1. Ce que produit ce guide, et ce qu'il ne fait pas

Le portage se fait en cinq couches. Une seule est propre au jeu :

| Couche | Qui la fournit | Change d'un jeu a l'autre ? |
|---|---|---|
| Code PPU recompile en x86-64 | le lift du jeu (depot du port) | oui, par le lift |
| Runtime PS3 (LV2, HLE, RSX) | ps3base | non |
| **Couche plateforme Windows/UWP** | ps3base (`runtime/src`, `runtime/include`) | **non** |
| Rendu sur la console (D3D12) | ps3base (backend graphique) | non |
| Paquet, configuration, donnees | **depot du jeu** + `tools/xbox/` | **oui** |

Ce guide ne remplace pas le guide de portage PS3 (lift, HLE, renderer) : il commence quand le
jeu **tourne deja sous Linux**. Si ce n'est pas le cas, finir cela d'abord : la Xbox ne
corrige aucun bug du jeu.

## 2. Prerequis

### 2.1 La machine Linux (celle qui compile)

Verifie avec, le 2026-12-08, sur Debian 13 :

| outil | version exacte verifiee | installation |
|---|---|---|
| clang / clang++ | 18.1.3 | `apt install clang lld` |
| cmake | 3.28.3 (minimum requis : 3.28) | `apt install cmake` |
| ninja | 1.11+ | `apt install ninja-build` |
| python3 | 3.12 | `apt install python3` |
| pkg-config | 1.8+ | `apt install pkg-config` |
| SDL3 | 3.2.31 (Linux seulement) | `apt install libsdl3-dev` |
| en-tetes Vulkan | 1.3+ | `apt install libvulkan-dev vulkan-tools mesa-vulkan-drivers` |
| **g++-mingw-w64 (posix)** | 14.2.0 | `apt install g++-mingw-w64-x86-64-posix` |
| **wine64** | 10.0 et 11.0 verifies | `apt install wine64`, ou le depot WineHQ pour 11 |
| **vkd3d-proton** | 2.14 ou plus recent | voir section 4.2 |

La variante `-posix` de mingw est obligatoire : la variante `-win32` n'a pas de `std::thread`,
et le runtime en utilise partout.

### 2.2 La machine Windows (celle qui signe et empaquette)

La couche UWP **ne se compile pas avec mingw** : il faut l'ABI MSVC et C++/WinRT.

```powershell
winget install Microsoft.VisualStudio.2022.BuildTools
# Dans le programme d'installation, cocher :
#   Developpement Desktop en C++
#   Outils de build universels Windows (C++/WinRT, SDK UWP)
#   Windows 10/11 SDK (10.0.22621.0 ou plus recent)
```

Verification :

```powershell
makepkg --help 2>$null; where.exe makeappx.exe signtool.exe cl.exe
```

On doit voir trois chemins sous `Windows Kits\10\bin\...`. Si `cl.exe` manque, c'est que la
charge de travail C++ n'a pas ete cochee.

### 2.3 Le compte et la console (ce que seul le proprietaire peut faire)

*Console deja activee en mode developpeur* : sauter les etapes 1 a 4, passer par *Xbox Dev Mode*
-> **Switch and restart**, puis reprendre a l'etape 5.

1. **Compte Partner Center** de developpeur d'application (gratuit) : <https://partner.microsoft.com>.
   *Si vous en avez deja un*, ne le recreez pas : verifiez-le (2.3.1). Un compte incomplet se
   reconnait a une chose precise, et les liens d'activation ne marchent alors pas.
2. Sur la console : installer **Xbox Dev Mode** (Store), la lancer, noter le code.
3. Sur <https://partner.microsoft.com/xboxconfig/devices>, saisir le code, accepter.
4. Relancer *Xbox Dev Mode* -> **Switch and restart** : la console demarre en mode developpeur.
   En mode developpeur, les jeux du commerce ne demarrent plus (retour par *Dev Home* ->
   *Leave Dev Mode*).
5. Sur la console, **Dev Home** -> onglet **Home** -> sous **Remote Access**, **Remote Access
   Settings** -> cocher **Enable Xbox Device Portal** -> sous **Authentication**, **Set username
   and password**, puis **Save**. Noter ensuite l'**URL** affichee sous **Remote Access** dans
   l'onglet Home : c'est `https://<ip>:11443` (port 11443 documente cote GDK et Edge ; le
   certificat est auto-signe, d'ou l'avertissement du navigateur).
6. Placer la console et la machine de compilation sur le meme reseau, et s'assurer que le port
   **11443** est joignable depuis le poste.

Retour au mode commercial : **Dev Home** -> sous **Quick Actions**, **Leave Dev Mode**.

Sources : [activation](https://learn.microsoft.com/en-us/windows/uwp/xbox-apps/devkit-activation)
(nom de l'application, *Switch and restart*, *Leave Dev Mode*),
[Device Portal](https://learn.microsoft.com/en-us/windows/uwp/xbox-apps/device-portal-xbox)
(libelles du portail et de l'authentification),
[ports GDK](https://learn.microsoft.com/en-us/gaming/gdk/docs/gdk-dev/console-dev/dev-kits/settings/configure-dev-network?view=gdk-2604)
(11443) et [debogage Edge sur Xbox](https://learn.microsoft.com/en-us/microsoft-edge/webview2/how-to/remote-debugging-xbox)
(`https://<System IP>:11443`).

### 2.3.1 Verifier un compte Partner Center existant (avant d'en creer un)

La documentation officielle donne un **signe unique** qui distingue un compte complet d'un compte
a moitie inscrit : une fois connecte a Partner Center, la barre de navigation de gauche montre
plusieurs sections, et la page **Overview** propose **Create a new app**. Si l'une des deux
manque, le compte n'est pas completement enregistre comme compte de developpeur d'application, et
les liens d'activation du mode developpeur ne fonctionnent pas (c'est la documentation qui le dit,
pas une deduction).

A verifier, dans l'ordre :

1. se connecter a <https://partner.microsoft.com> avec le compte en question ;
2. verifier que la console d'administration s'ouvre (pas un ecran d'inscription) et que le
   programme affiche est bien celui de **developpeur d'application** ;
3. verifier la presence de **Create a new app** sur *Overview* et de plusieurs sections a gauche ;
4. ouvrir <https://partner.microsoft.com/xboxconfig/devices> : c'est la page qui enregistre une
   console et qui indique combien d'activations sont utilisees.

Sur le nombre de consoles : la documentation dit « **a limited number of activations**
associated with your account » sans publier de chiffre, et c'est Partner Center qui affiche
l'activation consommee. Le chiffre se lit donc **sur cette page**, pas dans ce guide ; ne pas
s'y fier de memoire.

Source unique de cette section :
[Xbox Developer Mode activation](https://learn.microsoft.com/en-us/windows/uwp/xbox-apps/devkit-activation)
(mise a jour 2023-09-23).

### 2.4 Qui fait quoi

| tache | qui |
|---|---|
| lift et build Linux du jeu | l'agent |
| ecriture de la couche plateforme, des scripts, du paquet | l'agent |
| compte Partner Center, activation du mode developpeur | **le proprietaire** |
| identifiants du Device Portal (nom + mot de passe) | **le proprietaire** |
| copie des fichiers du jeu sur la console | **le proprietaire** (accompagne) |
| execution du jeu et mesure sur la console | l'agent, avec le proprietaire devant l'ecran |

---

## 3. Etape 0 -- le jeu tourne deja sous Linux

Rien ne commence avant. Le critere est mecanique, pas declaratif :

```sh
cd /chemin/vers/le/depot-du-jeu
tools/build.sh                      # ou la commande du port
tools/play.sh                       # doit afficher le jeu
```

Ce qu'on doit voir : le jeu demarre, l'image avance, le compteur de flips augmente dans le
journal. Si ce n'est pas le cas, ce guide ne s'applique pas encore.

## 4. Etape 1 -- le socle plateforme, sur Linux

Le runtime a une **cible de test qui ne depend d'aucun jeu** : c'est elle qui dit si la couche
plateforme fonctionne sur une machine, avant de toucher a Windows.

```sh
cd /chemin/vers/ps3base
cmake -B build-platform -G Ninja -DPS3BASE_PLATFORM_ONLY=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-platform -j 4
ctest --test-dir build-platform --output-on-failure
```

Ce qu'on doit voir : `100% tests passed`, et en particulier

```
platform_contract ........ Passed   (memoire virtuelle, reveil sur adresse, horloge,
                                      sommeil, identifiants et noms de fils, cœurs)
cellfiber_contract ....... Passed   (les fibres invitees demarrent et rendent la main)
```

Si `platform_contract` echoue, la plateforme est en cause, pas le jeu : c'est la seule
regression qu'on puisse attribuer sans ambiguite.

## 5. Etape 2 -- la couche plateforme, pour Windows x64

C'est ici qu'on decouvre -- et corrige -- ce que le runtime suppose de POSIX. La cible est la
meme, avec un fichier de chaine d'outils :

```sh
cmake -B build-win -G Ninja -DPS3BASE_PLATFORM_ONLY=ON \
      -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/toolchain-mingw64.cmake" \
      -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-win -j 4
```

Ce qu'on doit voir : la configuration annonce

```
PS3BASE_PLATFORM_ONLY: platform core and Windows tests only
-- Configuring done
-- Generating done
```

puis douze executables `.exe` dans `build-win/`. Aucune erreur n'est acceptable : les messages
du type `undefined reference to image::images` ou `WaitOnAddress` sont des problemes de
plateforme, pas du jeu.

Pourquoi mingw ici et MSVC plus tard : mingw compile **hors de Windows**, donc il peut
tourner dans un bac a sable, dans la meme image que le reste ; il attrape les erreurs
d'API Windows (types, en-tetes, bibliotheques). Ce qu'il ne peut pas faire : l'ABI MSVC,
donc pas l'UWP. La regle est : **mingw est une porte, MSVC est la livraison**.

### 5.1 Ce que la couche plateforme remplace, et pourquoi

| POSIX | Windows | fichier |
|---|---|---|
| `mmap`/`mprotect` | `VirtualAlloc`/`VirtualProtect` | `runtime/src/host.cpp` |
| `futex` | `WaitOnAddress`/`WakeByAddress*` | `runtime/src/host.cpp` |
| `pthread_setaffinity_np` | `SetThreadAffinityMask` | `runtime/src/host.cpp` |
| `pthread_setname_np` | `SetThreadDescription` | `runtime/src/host.cpp` |
| `dladdr` | `GetModuleHandleExW` + nom de module | `runtime/src/symbols.cpp` |
| `backtrace(3)` | `CaptureStackBackTrace` | `runtime/src/backtrace_port.cpp` |
| signaux + `ucontext` | handler d'exceptions vectorise | `runtime/src/crash.cpp` |
| `ucontext` (fibres) | `CreateFiberEx`/`SwitchToFiber` | `runtime/src/hle/cellFiber.cpp` |
| `localtime_r`, `setenv`, `quick_exit` | `localtime_s`, `_putenv_s`, `ExitProcess` | divers |

La memoire invitee (4 Gio d'espace d'adressage PS3) est reservee et non commitee sur les deux
systemes : `VirtualAlloc(MEM_RESERVE)` puis `MEM_COMMIT` a la demande, exactement ce que
`mmap(PROT_NONE)` + `mprotect` fait sous Linux. Les protections de page servent au mode
d'observation du renderer (voir `runtime/src/memory.cpp`) : elles existent aussi sous Windows
(`PAGE_READONLY`/`PAGE_NOACCESS`).

### 6.0 Le bac a sable Harbor

Les builds et les executions de jeu se font dans un **bac a sable Harbor** : une Debian 13
jetable, sur le reseau, ou l'on peut installer les outils et compiler sans occuper la machine
de travail. Les outils sont des fonctions MCP (`harbor__*`) ; les memes commandes valent pour
un humain avec `ssh`.

```text
sandbox_create({ name: "xbox-port", gpu: true })      -> id, ip
sandbox_exec({ sandbox: "xbox-port", command: "...", detached: true })
sandbox_command({ sandbox: "xbox-port", commandId: "..." })
sandbox_fetch({ sandbox: "xbox-port", url: "http://<lan>/src.tgz", path: "/workspace/src.tgz" })
sandbox_delete({ sandbox: "xbox-port" })              -> a la fin, toujours
```

`gpu: true` donne une carte AMD (RX 6600) et un ecran virtuel (`DISPLAY=:0`), necessaires des
que le jeu tourne. Pour compiler seulement, `gpu: false` suffit et laisse la carte aux autres.

Le transfert de sources se fait **par le reseau**, pas par la conversation : on sert le
dossier sur la machine de travail (`python3 -m http.server 8911 --bind 0.0.0.0`) et le bac a
sable le telecharge lui-meme (`sandbox_fetch`) ; les fichiers modifies ensuite passent par un
petit `tar` et `sandbox_fetch`.

Un build qui depasse la minute se lance en **detache** et se releve avec `sandbox_command` :
un appel synchrone est coupe a 290 s.

### 5.2 Le runtime complet, jeu compris, pour Windows

La porte de plateforme ne compile pas le jeu. Pour un binaire Windows qui lance reellement le
titre, il faut le lift du jeu (produit par SON depot) et les trois repertoires generes :

```sh
cmake -B build-win -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/toolchain-mingw64.cmake" \
      -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DPS3BASE_GENERATED_DIR="$LIFT/ppu" \
      -DGOWA_SPU_GENERATED_DIR="$LIFT/spu" \
      -DPS3BASE_SPU_NATIVE_GEN_DIR="$LIFT/spu_native"
cmake --build build-win -j 4 --target ps3base
```

Ce qu'on doit voir : `-- Configuring done`, puis `build-win/ps3base.exe` apres compilation.
Le filtrage `--target ps3base` compte : sans lui, la configuration construit aussi les
executables de test, qui n'ont pas tous de sens sur Windows.

Ce que la configuration Windows **ne fait pas** : SDL (le presenter Windows cree sa fenetre
Win32 et sa surface `VK_KHR_win32_surface` ; SDL n'est lie que hors Windows), FFmpeg, DLSS et
Streamline (facultatifs, annonces absents a la configuration).

### 5.4 Verifier wgpu et D3D12 **avant** de porter le rendu (mesure 2026-12-08)

Le rendu est la partie qui coute des semaines ; la question qui la commande tient en un
programme de 150 lignes, fourni dans `tools/xbox/probes/` : creer une instance wgpu,
demander un adaptateur, creer un peripherique, faire un clear 4x4, relire les pixels.

```sh
cd tools/xbox/probes
# Windows (release GNU de wgpu-native), sous Wine ou sur Windows
x86_64-w64-mingw32-gcc -O2 -o probe.exe wgpu_probe.c -Iinclude -Llib -lwgpu_native \
    -lws2_32 -luserenv -lbcrypt -lntdll -lole32 -loleaut32
WINEDLLOVERRIDES="d3d12,d3d12core=n,b" wine probe.exe
```

Resultat mesure sur cette machine :

| chemin | resultat |
|---|---|
| wgpu-native **Vulkan**, Linux natif | **PASS** : `adapter: backend=6 vendor=radv`, `device ok`, `pixel0 = 25 204 51 255` |
| wgpu-native **D3D12**, Windows sous Wine + vkd3d-proton 2.14 puis 3.2 | adaptateur enumere (`backend=4`), puis `FAIL: no device -- Parent device is lost` ; cote vkd3d : `d3d12_pipeline_state_init_compute: ... hr 0x80070057` |

Conclusion pour un portage : **le code wgpu est bon** (la sonde passe en Vulkan et relit la
couleur exacte) ; c'est le couple Wine + vkd3d-proton qui refuse le peripherique D3D12 ici. Ce
n'est pas une raison d'abandonner D3D12 (la console en a besoin), mais c'est une raison de ne
pas batir le plan de mesure sur Wine pour ce chemin : prevoir un Windows (ou la console) pour
valider D3D12, et garder Wine pour Vulkan.

### 5.4.1 Correction mesuree : D3D12 marche sous Wine, avec le **d3d12 de Wine**

Le constat « D3D12 KO sous Wine » du 2026-12-08 etait **faux dans sa conclusion** : il valait pour
vkd3d-proton charge a la place du d3d12 de Wine. Mesure refaite sans aucun
`WINEDLLOVERRIDES` (donc d3d12 **builtin** de Wine 11, qui s'appuie sur son propre portage de
vkd3d) :

```
$ cd tools/xbox/probes && wine probe.exe            # offscreen
adapter: backend=4 vendor=9.21.13.9135
device ok
pixel0 = 26 204 51 255 (attendu ~25 204 51 255)
PASS: D3D12 render+readback works
```

Et surtout, la **chaine complete de presentation**, avec `wgpu_present.c` (fenetre Win32,
`WGPUSurfaceSourceWindowsHWND`, chaine de permutation, 200 images presentees) :

```
wine present.exe
surface: 6 formats, using 28; present modes 3
PASS: presented 200 frames through the surface
```

![Chaine de permutation wgpu en D3D12 sous Wine](../images/wgpu-present-d3d12.png)

Donc, sous Wine, D3D12 se developpe et se **voit** : c'est ce qui rend le chemin console
travaillable avant d'avoir la console. Deux regles :

- **ne pas** forcer `d3d12` en natif : vkd3d-proton echoue (`Parent device is lost`) ;
- activer le mode evenementiel (`WGPUCallbackMode_AllowProcessEvents`), `wgpuInstanceWaitAny`
  n'etant pas implemente dans la release v29.

Deux pieges deja payes, ecrits dans `tools/xbox/probes/README.md` : `wgpuInstanceWaitAny`
panique dans la release v29 (utiliser `WGPUCallbackMode_AllowProcessEvents`), et
`WINEDLLOVERRIDES` doit nommer `d3d12` **et** `d3d12core`.

### 5.5 Le backend wgpu est dans le binaire Windows (mesure 2026-12-08)

Le miroir wgpu de `explore/rR2` est desormais **compile et lie dans le binaire Windows** du
runtime, et il **demarre un peripherique D3D12 dans le processus du jeu** :

```sh
cmake -B build-win -DWGPU_DIR=$PWD/third_party/wgpu-native ...   # release wgpu-native v29.0.1.1
PS3BASE_WGPU=1 PS3BASE_WGPU_BACKEND=d3d12 wine ps3base.exe --no-launcher
```

```
wgpu: adapter 'ATI Radeon HD 5600 Series' vendor '9.21.10.1280'
wgpu: target resize 1 -> 1280x720 (had 0x0)
wgpu: device ready beside the Vulkan renderer
```

(Le nom d'adaptateur est celui que le d3d12 **de Wine** annonce ; le vrai pilote de la console
en donnera un autre. Les deux chemins tournent en meme temps : le presenter Vulkan continue
d'afficher le jeu, wgpu est inerte jusqu'a ce que le renderer l'appelle.)

Points mesures au passage :

- `PS3BASE_WGPU_BACKEND=d3d12|vulkan` a ete ajoute parce que sans lui wgpu choisit **Vulkan**
  sous Wine : un essai cense mesurer l'API de la console mesurait l'autre ;
- le drapeau de compilation doit etre pose sur **les deux** cibles CMake (`ps3base_runtime` et
  `ps3base`) : `main.cpp` appartient a l'executable, et sans le define l'appel est compile sans
  un mot, ce qui ressemble a « le backend ne demarre pas » ;
- la release wgpu-native vit dans `third_party/wgpu-native` (ignoree par git) : les en-tetes
  suffisent a compiler, la bibliotheque se lie en statique ;
- le lien statique de la bibliotheque Rust ajoute ~15 Mo au binaire et plusieurs minutes de lien
  avec mingw (a prevoir dans les delais).

### 5.6 Le miroir tourne, et bute sur le compilateur de shaders de Wine (mesure 2026-12-08)

Les 26 accroches du renderer ont ete portees (patch de `explore/rR2` applique : `rsx_renderer.cpp`,
`fp_decompiler`, `vp_decompiler`, `texture_decode`, plus `shader_compiler.{h,cpp}` qui compile le
GLSL en SPIR-V 1.5). Le binaire Windows se lie et, sous Wine :

```
wgpu: device ready beside the Vulkan renderer
wgpu: clear 1 mask 0xf1 color 0.00 0.00 0.00 0.00 depth 1.00 (draws 0)
wgpu: mirror tex unit 0: 307200 bytes 640x480
```

Le miroir execute donc les clears et televerse les textures. Mais **tous les pipelines sont
refuses** :

```
wgpu: pipeline rejected: Validation Error
  In wgpuDeviceCreateRenderPipeline
    Internal error in ShaderStages(FRAGMENT) shader: FXC D3DCompile error (Not implemented.
    (0x80004001)): <anonymous>:9:14: E5017: Aborting due to not yet implemented feature:
    Shader model 5.1+ resource array.
```

Diagnostic : wgpu compile le HLSL produit par naga avec **FXC** (`d3dcompiler_47.dll`), et sous
Wine ce DLL est l'implementation partielle de Wine, qui refuse les tableaux de ressources. Sur
Windows et sur la console, le meme chemin passe par DXIL/DXC (shader model 6) et n'a pas cette
limite. Pistes pour valider sous Wine : fournir un `d3dcompiler_47.dll` natif ou un
`dxcompiler.dll` dans le prefixe, ou produire du HLSL sans tableaux de ressources.

Etat resume a ce moment-la : **0 tirage rejoue, 954 pipelines ecartes**. La suite (5.7) montre
que ces rejets se levent avec DXC ; ce qui reste ensuite est un blocage different, et lui aussi
propre a l'environnement.

### 5.7 Le miroir dessine -- et D3D12 demande DXC (mesure 2026-12-08, suite)

Deux faits mesures, dans cet ordre.

**1. Le miroir rend une image correcte sur le backend Vulkan de wgpu.** Avec
`PS3BASE_WGPU=1 PS3BASE_WGPU_BACKEND=vulkan PS3BASE_WGPU_DUMP=100 PS3BASE_WGPU_DIR=...`, les
pipelines se creent, les tirages sont rejoues, et les captures
(`capture_ppm` du backend) montrent le logo Rockstar du demarrage. Les 26 accroches, le
decompilateur wgpu et le compilateur de shaders sont donc bons ; c'est la preuve que la couche
miroir fonctionne.

**2. Le chemin D3D12 demande DXC, pas FXC.** Le refus `E5017 ... resource array` du FXC de Wine
disparait quand on fournit `dxcompiler.dll` + `dxil.dll` et qu'on pose
`WGPU_DX12_COMPILER=dxc` (variable de wgpu-native v29 ; les DLL viennent du paquet NuGet
`Microsoft.Direct3D.DXC`, placees a cote de l'executable). Le refus suivant etait alors dans
naga :

```
Internal error in ShaderStages(VERTEX) shader: HLSL: Custom("Unsupported builtin PointSize")
```

Corrige cote decompilateur : la cible wgpu n'emet plus `gl_PointSize` (comme la cible WGSL le
faisait deja), ce qui est sans effet sur le chemin Vulkan.

**Etat suivant le correctif** : plus aucun pipeline refuse (0 rejet), mais le jeu se bloque vers
17 s, pendant que le miroir traite ses premiers tirages (le chien de garde du runtime ecrit son
`status:`). C'est le prochain point a instruire.

### 5.8 Compiler pour Windows sans Windows : clang-cl + xwin (mesure 2026-12-08)

Le paquet ne suffit pas a faire demarrer une application UWP, et un binaire Win32 ne se lance
pas sur la console (mesure : `400 Failed to launch the application.`, -2147219190). Il faut donc
compiler une **application UWP**, hors de Windows. La chaine existe :

```sh
# 1. le SDK et le CRT de Microsoft, telecharges une fois (Linux aussi)
cargo install xwin --locked
xwin --accept-license splat --output /workspace/xwin       # 631 Mo, ~3 min

# 2. compiler du code C++/WinRT avec clang-cl
X=/workspace/xwin
INC="/imsvc$X/crt/include /imsvc$X/sdk/include/ucrt /imsvc$X/sdk/include/shared \
     /imsvc$X/sdk/include/um /imsvc$X/sdk/include/cppwinrt"
clang --driver-mode=cl --target=x86_64-pc-windows-msvc /std:c++20 /EHsc \
      /D_WIN32_WINNT=0x0A00 $INC /c app_uwp.cpp /Fo:app_uwp.obj
```

Resultat mesure : `#include <winrt/Windows.UI.Xaml.Controls.h>`, `Windows.Gaming.Input` et
`Windows.UI.Xaml.Application` **compilent** contre ces en-tetes (seul `pads.Size()` demande un
contournement : type de retour deduit non defini avec clang). Les en-tetes de projection vivent
dans `$X/sdk/include/cppwinrt/winrt/`, et c'est ce dossier qui doit servir de racine a
`#include <winrt/...>` — pas `.../include/winrt`, qui contient les memes fichiers un cran plus
bas.

Ce qui **manque** pour que l'application demarre : le *module glue* (l'export de la fabrique
d'activation que le modele d'application appelle pour la classe nommee dans `EntryPoint`).
`cppwinrt.exe` le genere ; l'ecrire de memoire ne marche pas (essaye : `winrt::impl::factory`
n'existe pas). Deux voies : faire tourner `cppwinrt.exe` (application .NET, a essayer avec
`dotnet`), ou recopier la forme exacte depuis un modele de projet.

### 5.9 IDL -> winmd -> projections, sur Linux (mesure 2026-12-08)

Une application UWP a besoin d'une classe nommee par `EntryPoint`. Sans MSBuild ni Visual Studio, la
chaine se reconstitue piece par piece, et **elle avance** :

| etape | outil | etat mesure |
|---|---|---|
| SDK + CRT | `xwin splat` | 631 Mo, en-tetes et bibliotheques |
| compiler du C++/WinRT | `clang --driver-mode=cl --target=x86_64-pc-windows-msvc` | compile `SwapChainPanel`, `Gamepad`, `Application` |
| IDL -> `.winmd` | `midlrt.exe` du SDK, **sous Wine** | `App.winmd` 3 072 o + `App.h` 16 176 o |
| `.winmd` -> projections | `cppwinrt.exe`, **sous Wine** (PE natif i386, ni dotnet ni mono) | `winrt/impl/App.0.h` avec `winrt::App::App` et `IApp` |

Deux details qui coutent une heure chacun :

- `midlrt` **lance un preprocesseur C** meme quand on lui dit `/nocpp`, et il ne peut pas executer
  un script Linux depuis Wine (`MIDL1004`). La solution retenue : un `cl.exe` de 14 Ko compile avec
  mingw qui **recopie son dernier argument sur la sortie standard** (l'IDL n'a pas de macro).
- les arguments qui comptent : `/winrt /nomidl /winmd App.winmd /metadata_dir <dossier winmd>`,
  `/reference` pour **chaque** `.winmd` de contrat (sinon `unresolved type declaration`),
  `/I <sdk>/include/winrt` pour `winrtbase.idl`, `/cpp_cmd Z:\\...\\cl.exe`.

Ce qui reste ouvert : la **colle du composant** (`module.g.cpp`, l'export de la fabrique
d'activation). `cppwinrt -component -lib App` produit la projection mais pas ce fichier : il faut
trouver le bon jeu d'options (ou la bonne invocation) — c'est la derniere piece avant de pouvoir
compiler et lancer l'application.

### 5.10 Une application UWP compilee et installee depuis Linux (mesure 2026-12-08)

L'application existe et va jusqu'a la console. La chaine complete, telle qu'elle a ete
executee (bac a sable Debian, aucun Windows) :

```sh
# 1. IDL -> winmd (midlrt du SDK, sous Wine, avec le cl.exe de 14 Ko qui recopie l'IDL)
wine midlrt.exe /winrt /nologo /nomidl /winmd Grove.winmd \
     /metadata_dir Z:\\...\\ref\\netstandard2.0 \
     <un /reference par .winmd du dossier> /I Z:\\...\\sdk\\include\\winrt \
     /cpp_cmd Z:\\...\\cl.exe Grove.idl

# 2. winmd -> projection + colle du composant (cppwinrt.exe sous Wine)
wine cppwinrt.exe -input Grove.winmd -component Z:\\...\\i9 -name Grove \
     -output g9 -pch . <un -reference par .winmd>      # -> App.g.h, module.g.cpp, winrt/*

# 3. clang-cl + lld-link
clang --driver-mode=cl --target=x86_64-pc-windows-msvc -mcx16 /std:c++20 /EHsc \
      /imsvc<crt/include> /imsvc<sdk/include/{ucrt,shared,um,cppwinrt}> /c main.cpp
lld-link /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup /APPCONTAINER /MACHINE:X64 \
         /OUT:Grove.exe main.obj our_app.obj module.obj windowsapp.lib ucrt.lib ...
```

Resultat mesure : `Grove.exe` de **119 808 octets**, PE32+ x64, sous-systeme GUI, bit
**APPCONTAINER** pose, dont les seules dependances sont des `api-ms-win-*` (aucun
`vcruntime140.dll` : pas besoin de redistribuable). Empaquete (sans Windows : `makemsix` +
`osslsigncode`), il **s'installe sur la Series X** : `state` -> `Success`.

Ce que la console repond au lancement, et c'est un progres mesurable :

| avant (exe Win32 dans un paquet UWP) | maintenant (vraie application UWP) |
|---|---|
| `400 Failed to launch the application.` `-2147219190` | `400` **`0x8027025B`** `E_APPLICATION_ACTIVATION_EXEC_FAILURE` : « the app didn't start » |

Autrement dit : le modele d'application **reconnait** une application UWP et **lance le
processus**, qui meurt aussitot. Sous Wine, le meme binaire demarre et s'arrete sur
`RoGetActivationFactory(L"Windows.UI.Xaml.Application")` -> `0x80040154` (Wine n'a pas XAML), ce
qui montre au moins que le binaire se charge et s'execute.

Pistes, dans l'ordre : (1) l'application XAML doit fournir un `IXamlMetadataProvider` (le
`XamlTypeInfo` que le compilateur XAML genere) meme sans page ; (2) journaliser dans le dossier
local de l'application **avant** `Application::Start` pour voir jusqu'ou elle va ; (3) verifier
les dependances de framework du manifeste (`Microsoft.VCLibs` n'est pas necessaire ici).

Piege au passage : `/api/app/packagemanager/state` peut repondre **204** juste apres le 202 (la
consigne de deploiement n'existe pas encore). Un 204 n'est pas un echec : attendre et redemander.

### 5.11 `0x8027025B` : trois hypotheses testees, aucune ne suffit (mesure 2026-12-08)

L'application UWP s'installe et le modele d'application la lance, mais elle meurt avant d'ecrire
quoi que ce soit (son dossier local reste **vide** : le processus n'atteint meme pas `wWinMain`).
Trois causes plausibles ont ete testees une par une, sur la console, avec la meme reponse a chaque
fois : `0x8027025B` `E_APPLICATION_ACTIVATION_EXEC_FAILURE`. Cela vaut la peine de les noter,
parce que chacune **aurait pu** etre la bonne :

| hypothese | ce qui a ete fait | resultat |
|---|---|---|
| la fabrique d'activation n'est pas exportee | `lld-link /EXPORT:WINRT_GetActivationFactory /EXPORT:WINRT_CanUnloadNow` (le repertoire d'export est bien passe de `0x0` a `0x16ed0`) | meme code |
| dependance cachee au runtime MSVC | recompilation avec `/MT` et edition de liens avec `libcmt`/`libvcruntime`/`libucrt` : plus aucune reference a `VCRUNTIME140.dll` dans la table d'imports | meme code |
| famille d'appareil inadaptee | `<TargetDeviceFamily Name="Windows.Xbox">` au lieu de `Windows.Universal` | meme code |

Deux corrections **reelles** quand meme : `/APPCONTAINER` (sans lui, un binaire UWP ne demarre pas
dans le conteneur applicatif) et l'import `VCRUNTIME140` (absent de la console : la CRT doit etre
statique). Les deux restent dans la recette.

Ce que la litterature dit de `0x8027025B` : `E_APPLICATION_ACTIVATION_EXEC_FAILURE` — « the app
didn't start ». Autrement dit : le processus n'a pas pu etre cree. Les pistes qui restent, dans
l'ordre du moins couteux :

1. fournir un `IXamlMetadataProvider` (le `XamlTypeInfo` genere par le compilateur XAML), meme sans
   aucune page — une application XAML qui n'en a pas peut echouer a l'initialisation ;
2. declarer la dependance de framework `Microsoft.VCLibs.140.00.UWPDesktop` dans le manifeste (les
   applications C++ UWP empaquetees la portent presque toutes) ;
3. essayer le motif **`CoreApplication`/`IFrameworkView`** au lieu de `Application` XAML : si cette
   variante demarre, la responsabilite de XAML est ciblee ;
4. lire le journal d'evenements du modele d'application sur la console (pas expose par l'API du
   Device Portal a ce jour).

### 5.12 Le test qui tranche : sans XAML aussi, `0x8027025B` (mesure 2026-12-08)

Le processus n'existe pas (le dossier local de l'application reste vide), donc la question etait :
est-ce XAML, ou est-ce le paquet ? La reponse est tombee en construisant une **application
`CoreApplication`/`IFrameworkView`, sans une ligne de XAML** : elle s'installe, et le lancement
donne **exactement le meme code**, `0x8027025B`. XAML est donc hors de cause.

| variante testee | binaire | lancement |
|---|---|---|
| `Application` XAML + `SwapChainPanel` | 246 272 o | `0x8027025B` |
| `CoreApplication` + `IFrameworkView`, aucun XAML | 231 424 o | `0x8027025B` |

Le meme essai a revele deux defauts **reels** dans le PE, corriges depuis :

- la version de sous-systeme valait **0.0** (invalide ; lld-link ne la remplit pas par defaut). Corrige
  avec `/SUBSYSTEM:WINDOWS,6.02` ;
- aucun `resources.pri` dans le paquet (toutes les applications empaquetees en ont un). `makepri.exe`
  est present dans le SDK mais **ne tourne pas sous Wine** (`PRI222`, `0x80004001`) : c'est une
  piste ouverte, pas une conclusion.

Exports testes sans effet : `WINRT_GetActivationFactory`/`WINRT_CanUnloadNow`, puis leurs alias
`DllGetActivationFactory`/`DllCanUnloadNow`.

**Ou en est la question** : le paquet, le manifeste ou le binaire, pas le framework. Le prochain
test utile n'est plus une variante de notre code mais une **comparaison avec un paquet UWP
officiel** minimal (structure, manifeste, presence de `resources.pri`, drapeaux du PE) : la
difference designera la cause. Les paquets de test ont ete desinstalles de la console pour ne rien
y laisser qui ne demarre pas.

### 5.13 LA CAUSE : `init_apartment` avant `Run` (mesure 2026-12-08)

Une application UWP construite hors de Visual Studio demarrait en `0x8027025B` et le diagnostic a
demande trois techniques. Le resultat d'abord : **l'application demarre** (`launch=200`, processus
vivant, `View::Run` avec un `CoreWindow`), et la cause etait une seule ligne.

| ce qui etait ecrit | ce que le modele d'application en fait |
|---|---|
| `winrt::init_apartment(single_threaded)` puis `CoreApplication::Run(...)` | `Run` leve **`0x8001010E` RPC_E_WRONG_THREAD** : l'hote UWP installe lui-meme le thread, en **MTA** (le modele officiel porte `[Platform::MTAThread]`) |
| `winrt::init_apartment(multi_threaded)` puis `Run(...)` | **demarre** |

Les trois techniques de diagnostic, dans l'ordre ou elles ont servi :

1. **Une duree de vie artificielle** : `Sleep(8000)` au debut de `wWinMain`, puis lecture repetee de
   `/api/resourcemanager/processes`. Le processus est apparu (9 s) : il **etait** cree, contrairement
   a ce que laissait croire l'absence de journal. (« Une conclusion tiree de l'absence d'un journal
   est invalide tant qu'on n'a pas montre que le journal pouvait apparaitre. » — la lecon a coute
   deux tours.)
2. **La memoire comme canal de sortie** : `VirtualAlloc` d'1 Gio a chaque etape ; le portail expose
   `VirtualSize`, donc 1/2/3/4 Gio disent ou l'application s'est arretee. C'est ainsi qu'on a vu
   qu'elle atteignait `Run` puis levait une exception.
3. **Le journal dans `LocalState`**, ecrit via `ApplicationData::Current().LocalFolder()`, puis lu
   par `GET /api/filesystem/apps/file?knownfolderid=LocalAppData&packagefullname=<nom COMPLET avec
   version>&path=%5CLocalState&filename=grove-start.log`. Deux details qui font echouer la lecture :
   `packagefullname` veut le **nom complet avec la version** (pas le nom de famille), et `path` doit
   commencer par une barre oblique encodee. C'est ce journal qui a donne `0x8001010E`.

Note : le journal ecrit via `%LOCALAPPDATA%` ne produit rien dans le conteneur applicatif, et il le
fait **silencieusement** — d'ou l'interet du point 3.

### 5.14 La coquille XAML demarre, avec son `SwapChainPanel` (mesure 2026-12-08)

Le correctif MTA (5.13) applique a la coquille **XAML**, celle qui compte pour le rendu : elle
demarre et construit le panneau qui portera la surface wgpu.

```
install=202
launch=200
proc: Grove.exe (5308) vivant
log LocalState:
  OnLaunched entered
  SwapChainPanel constructed
  window activated with the panel as content
```

C'est la surface dont wgpu-native a besoin (`WGPUSurfaceSourceSwapChainPanel`, qui prend l'
`ISwapChainPanelNative` du panneau) : le chemin vers l'image du jeu est ouvert, il reste a le
brancher.

Piege au passage : aucun **arret** d'application n'a ete trouve par l'API de ce portail
(`DELETE /api/taskmanager/app?package=<nom de famille>` -> 400, `POST /api/resourcemanager/app` ->
404, avec le nom de famille comme avec le nom complet). Une application lancee se ferme a la
manette ; ce n'est pas bloquant, mais c'est a savoir avant de laisser tourner un essai.

### 5.15 wgpu-native ne se charge PAS dans un conteneur applicatif (mesure 2026-12-08)

Brancher wgpu sur le `SwapChainPanel` a bute sur un mur, et le mur est interessant : la DLL de
wgpu-native qui sert au binaire Win32 **ne peut pas etre chargee dans un conteneur applicatif**.

Les deux mesures qui l'etablissent :

| essai | resultat |
|---|---|
| la DLL est **importee** par l'executable (edition de liens contre `libwgpu_native.dll.a`) | l'application ne demarre plus : `0x8027025B`, aucun journal (le chargeur echoue avant `wWinMain`) |
| la DLL est seulement **presente** dans le paquet, chargee par `LoadLibraryW("wgpu_native.dll")` | l'application **demarre** (`launch=200`) et le journal dit `dll probe: wgpu_native.dll -> 126` |

`126` = `ERROR_MOD_NOT_FOUND` : un module **dependant** manque. La table d'imports de la DLL dit
lesquels, et ils sont tous du bureau :

```
api-ms-win-crt-private-l1-1-0.dll   (API set prive de l'UCRT, absent d'un conteneur)
opengl32.dll  gdi32.dll  setupapi.dll  USERENV.dll  user32.dll  ws2_32.dll
```

C'est la DLL GNU MinGW que le port utilise sous Wine. Conclusion pratique : **il faut une DLL
wgpu-native construite pour UWP**, avec le seul backend D3D12 (pas de GL, pas de fenetrage
bureau). C'est le prochain travail ; le reste de la chaine est en place.

Note : `/api/resourcemanager/screenshot` repond **404** sur cette console, mais `/ext/screenshot`
rend le PNG 1920x1080 de l'ecran (5.24) : c'est la preuve visuelle, et `deploy.sh --screenshot`
l'encapsule.

### 5.16 wgpu REND sur la console : surface, device, 60 images (mesure 2026-12-08)

La chaine de rendu complete fonctionne sur la Series X. Journal de l'application, tel qu'il est
revenu du `LocalState` :

```
window activated with the labelled grid
dll probe: wgpu_native.dll -> 0
gpu: ISwapChainPanelNative acquired
gpu: surface created from the panel
gpu: adapter acquired
gpu: device and queue acquired
gpu: surface configured 1280x720
gpu: render thread created
gpu: render thread started
gpu: 60 frames presented
```

### La DLL qu'il faut, et pourquoi

La DLL livree avec le binaire Win32 (build **MinGW**) ne se charge pas dans un conteneur
applicatif : `LoadLibrary` rendait **126** (`ERROR_MOD_NOT_FOUND`) a cause d'`
api-ms-win-crt-private-l1-1-0.dll` et de `opengl32`/`gdi32`/`setupapi`/`USERENV`. La DLL
reconstruite pour UWP n'importe plus que `kernel32, ntdll, api-ms-win-core-synch-l1-2-0, user32,
oleaut32, setupapi` — et elle se charge (`-> 0`).

```sh
git clone --depth 1 --branch v29.0.1.1 https://github.com/gfx-rs/wgpu-native.git
cd wgpu-native && git submodule update --init --recursive   # ffi/webgpu-headers est indispensable
rustup target add x86_64-pc-windows-msvc
export LIB="/workspace/xwin/crt/lib/x86_64;/workspace/xwin/sdk/lib/ucrt/x86_64;/workspace/xwin/sdk/lib/um/x86_64"
export CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_LINKER=lld-link
# bindgen lance clang en mode GNU : -isystem, pas -imsvc
export BINDGEN_EXTRA_CLANG_ARGS_x86_64_pc_windows_msvc="--target=x86_64-pc-windows-msvc \
  -isystem /workspace/xwin/crt/include -isystem /workspace/xwin/sdk/include/ucrt \
  -isystem /workspace/xwin/sdk/include/shared -isystem /workspace/xwin/sdk/include/um"
export RUSTFLAGS="-C target-feature=+crt-static"   # sinon VCRUNTIME140.dll, absent de la console
cargo build --release --target x86_64-pc-windows-msvc --no-default-features --features dx12,wgsl --lib
```

Puis une bibliotheque d'import pour l'edition de liens, a partir des exports de la DLL :

```sh
llvm-readobj --coff-exports wgpu_native.dll   # ou un parseur, cf. journal
llvm-dlltool-19 -m i386:x86-64 -d wgpu_native.def -l wgpu_native.lib
```

### Le code, cote application

```cpp
ISwapChainPanelNative* native_panel = nullptr;
winrt::get_unknown(panel)->QueryInterface(__uuidof(ISwapChainPanelNative),
                                          reinterpret_cast<void**>(&native_panel));
WGPUSurfaceSourceSwapChainPanel src{};
src.chain.sType = static_cast<WGPUSType>(WGPUSType_SurfaceSourceSwapChainPanel);
src.panelNative = native_panel;
WGPUSurfaceDescriptor surfDesc{};
surfDesc.nextInChain = &src.chain;
surface = wgpuInstanceCreateSurface(instance, &surfDesc);
```

Trois details qui coutent sinon une compilation : `sType` doit etre converti en `WGPUSType`
(`WGPUSType_SurfaceSourceSwapChainPanel` est un `WGPUNativeSType`), l'enum de succes s'appelle
`WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal`, et la demande d'adaptateur/peripherique doit
utiliser `WGPUCallbackMode_AllowProcessEvents` avec une boucle de `wgpuInstanceProcessEvents`
(`wgpuInstanceWaitAny` n'est pas implemente).

### 5.17 La manette, lue sur la console (mesure 2026-12-08)

Le journal de l'application, tel qu'il est revenu du `LocalState` :

```
pad: a gamepad was added
pad: boutons 0x00000000 LS 0.00/0.00  RS 0.00/0.00  G 0.00 D 0.00
pad: boutons 0x00000240 LS 0.12/-0.02 RS 0.03/-0.01  G 0.00 D 0.00
```

Les valeurs bougent quand la manette bouge : `Windows.Gaming.Input` fonctionne dans
l'application empaquetee.

### Le piege cppwinrt/clang, et ses deux contournements

Sous clang, les membres de projection qui ont un **type de retour deduit** ne sont pas
utilisables : `IVector::Append`, `IVectorView::Size`, `IVectorView::GetAt`. L'erreur est
« function 'Append' with deduced return type cannot be used before it is defined », et
`/Zc:twoPhase-` comme `-fdelayed-template-parsing` n'y changent rien (essayes). Deux
contournements qui marchent, tous deux mesures ici :

| besoin | contournement |
|---|---|
| ajouter un element a `Children()` | `children.as<IVector<UIElement>>()` puis `.Append(...)` sur l'interface **de base** |
| parcourir `Gamepad::Gamepads()` | soit l'**evenement** `GamepadAdded` (qui donne la manette directement), soit l'**ABI** : `abi_t<IVectorView<T>>->get_Size/GetAt` puis `T{ptr, take_ownership_from_abi}` |

Le second est utilise pour la premiere manette deja branchee, le premier pour celles qui
arrivent ensuite.

### 5.18 Une DLL MinGW SE CHARGE dans le conteneur (mesure 2026-12-08)

La conclusion tiree de wgpu-native etait trop large. Une DLL minuscule construite avec **mingw**,
la meme chaine que le binaire du jeu, se charge dans le conteneur applicatif :

```
dll probe: probe_mingw.dll (MinGW) -> 0     <<< se charge
dll probe: wgpu_native.dll -> 0              <<< la version reconstruite pour UWP
```

Cette DLL de 217 118 octets n'importe que `KERNEL32.dll` et `msvcrt.dll` — et `msvcrt` est
visible depuis le conteneur. Ce qui avait echoue (`126`) n'etait donc pas mingw mais les
**importations de la DLL wgpu d'origine** : `api-ms-win-crt-private-l1-1-0.dll` (API set prive de
l'UCRT) et des DLL de bureau (`opengl32`, `gdi32`, `setupapi`, `USERENV`).

Consequence pratique, et c'est elle qui commande le portage : **le runtime peut rester en mingw**,
a condition que sa table d'imports reste propre. A verifier avec
`llvm-readobj --coff-imports <dll>` avant chaque envoi : refuser `opengl32`, `gdi32`, `ws2_32`
selon l'usage, `api-ms-win-crt-private`, `VCRUNTIME140`.

### 5.19 Le runtime en DLL, entree C

Le shell (clang-cl, ABI MSVC) et le runtime (mingw, ABI GNU) ne partagent pas d'objets C++ : la
frontiere est donc un **symbole C**, charge par `LoadLibrary`/`GetProcAddress`.

```cmake
option(PS3BASE_BUILD_UWP_DLL "Build the runtime as a DLL the UWP shell loads" OFF)
if(PS3BASE_BUILD_UWP_DLL)
    add_library(ps3base_uwp SHARED runtime/src/platform/uwp_entry.cpp runtime/src/main.cpp ...)
    target_compile_definitions(ps3base_uwp PRIVATE PS3BASE_UWP=1 main=ps3base_main)
endif()
```

`runtime/src/platform/uwp_entry.cpp` exporte `ps3base_uwp_main(void* panel_native)` ; le
renommage de `main` par `-Dmain=ps3base_main` evite d'avoir deux entrees dans un binaire charge.
`panel_native` est l'`ISwapChainPanelNative` du panneau, garde en `void*` pour que ce fichier n'ait
aucun en-tete Windows.

### 5.20 LE RUNTIME TOURNE DANS L'APPLICATION, SUR LA CONSOLE (mesure 2026-12-08)

Le code du jeu lui-meme s'execute maintenant dans l'application empaquetee. Journal, tel quel :

```
runtime: ps3base_uwp.dll loaded
runtime: calling ps3base_uwp_main
runtime: ps3base_uwp_main entered, panel 0000000000000000
runtime: ps3base_main returned 1
```

`ps3base_main` rend **1** : il n'a pas trouve les fichiers du jeu (ils ne sont pas encore dans le
paquet, et `PS3BASE_DISC_DIR` n'est pas defini dans le conteneur). C'est attendu a ce stade : ce
qui est prouve, c'est que la DLL de 90 037 122 octets se charge, que son entree s'execute sur la
console et que le runtime demarre puis s'arrete proprement.

### Ce que le paquet doit contenir, et ce qu'il faut verifier

| fichier | taille | pourquoi |
|---|---|---|
| `Grove.exe` | 293 888 | la coquille (clang-cl) |
| `ps3base_uwp.dll` | 90 037 122 | le runtime + le jeu (mingw) |
| `wgpu_native.dll` | 5 223 936 | la DLL UWP (D3D12 seul) |
| `libwinpthread-1.dll` | 325 114 | mingw |
| `libgcc_s_seh-1.dll` | 954 773 | mingw |
| `libstdc++-6.dll` | 26 390 974 | mingw |

Table d'imports de `ps3base_uwp.dll`, verifiee avant envoi : `dbghelp, KERNEL32, MFPlat, msvcrt,
ole32, libwinpthread-1, api-ms-win-core-synch-l1-2-0, USER32, WINMM, libgcc_s_seh-1,
libstdc++-6, wgpu_native` — **aucune** des DLL refusees (`opengl32`, `gdi32`, `ws2_32`,
`api-ms-win-crt-private`, `VCRUNTIME140`).

Prochaines etapes, dans l'ordre : (1) router le journal du runtime vers un fichier lisible (il
ecrit sur `stderr`, qui n'existe pas dans une application empaquetee) ; (2) mettre les fichiers du
jeu dans le paquet et definir `PS3BASE_DISC_DIR` vers le dossier du paquet ; (3) viser l'ecran
titre.

### 5.21 Le journal du runtime sur la console, et ou il en est (mesure 2026-12-08)

`gowa.log` est ecrit dans le `LocalState` de l'application et se lit par l'API du portail. Son
contenu, tel quel :

```
I settings: applied: GOWA_TURBO=1 ... PS3BASE_PPU_START_GATE=1
I settings: environment overrides settings.ini: PS3BASE_DISC_DIR
I codewatch: 22703 legal call targets registered
W gpu: Vulkan loader not available, running headless
I main: GOWA-pc: 9 images, 22703 functions, 361 imports, 781 exports, root .
I vm: guest base 000001bde4000000 (backing: os)
I main: game profile: '(none)' -- generic runtime only
E loader: cannot read ./bin/gta/EBOOT.elf
```

Autrement dit : **la machine virtuelle du jeu se construit sur la console** (22703 fonctions, base
d'invite reservee), et l'arret est net et unique — les fichiers du jeu manquent.

Deux details qui ont demande une correction chacun :

- le journal etait ecrit dans le dossier courant (`gowa.log`), **lecture seule** dans une
  application empaquetee : la variable `PS3BASE_LOG_FILE` a ete ajoutee au runtime (generique, pas
  specifique au jeu) et pointe desormais vers `LocalState` ;
- `SetEnvironmentVariableW` ne suffit pas : `getenv()` lit la copie du **CRT**, donc l'entree de la
  DLL appelle aussi `_putenv_s`. Sans cela le runtime ne voyait rien et n'ecrivait aucun journal.

Ce qu'il reste pour l'ecran titre : mettre dans `LocalState` l'ELF du jeu (`bin/gta/EBOOT.elf`), le
profil (`PS3BASE_PROFILE=gta`), et les donnees du disque ; puis faire demarrer le runtime avec
`LocalState` comme dossier courant (`SetCurrentDirectoryW`) pour que ses chemins relatifs
tombent juste.

### 5.22 Le jeu BOOTE sur la console, jusqu'a l'execution invitée (mesure 2026-12-08)

Apres avoir depose dans `LocalState` l'ELF du jeu et `liblv2.elf`, et fait creer l'arborescence par
l'application elle-meme (l'API de dossiers du portail refuse de creer un dossier), le runtime va
beaucoup plus loin qu'aucun essai precedent :

```
I loader: loaded gta (bin/gta/EBOOT.elf) text 0x00010200-0x006fdb5c toc 0x007855e8 entry 0x0077b718
I loader: loaded liblv2 (out-gta/gen/reloc/liblv2.elf) text 0x30000000-0x30013b68 toc 0x3001c620
I ppu: thread 0x1000000 'main_thread' start entry opd 0x30013bd8
I memory: sys_memory_allocate(0x10000 flags 0x200) -> 0x10000000
E loader: cannot read .../out-gta/gen/reloc/libsysmodule.elf
E crash: exception 0xc0000005 at ... (guest 0x4) thread main_thread 0x1000000
```

Autrement dit : les deux ELF se chargent, **les threads PPU demarrent**, la mémoire invitée
s'alloue normalement, puis le runtime s'arrete sur `libsysmodule.elf` — le module suivant de la
liste — et le crash qui suit vient de la, pas d'autre chose.

### Ce que Maxime a demande de noter au plan

L'ecran reste orange, et c'est coherent : le runtime recoit le panneau mais `gpu: Vulkan loader
not available, running headless`. Le rendu du jeu n'est donc pas encore branche. Le plan doit
retenir, avant l'ecran titre : **faire dessiner le jeu par son backend wgpu/D3D12 dans le
`SwapChainPanel` du shell** (l'ancien chemin Vulkan n'existe pas sur la console), et non plus
seulement presenter un clear de test.

La plomberie est prete depuis ce tour : la coquille passe `winrt::get_unknown(panel)` a
`ps3base_uwp_main`, l'entree appelle `ps3base::uwp::set_swapchain_panel(panel)` et le backend wgpu
lit ce pointeur quand il construit sa surface (`WGPUSurfaceSourceSwapChainPanel`). Ce qui manque
est du cote runtime : le rendu autonome (le miroir consomme encore les donnees produites par le
chemin Vulkan).

### 5.23 Le jeu demarre et rend sa premiere image sur la console (mesure 2026-12-08)

Une fois les modules de relogement et les fichiers de donnees en place, le journal montre le
demarrage complet du jeu sur la Series X :

```
loader: loaded libsysmodule ... prx: load libsysmodule.sprx -> LLE
loader: loaded libgcm_sys / libsre / libfs
prx: started libusbd, librtc, libsysutil_game, libresc, libsysutil_savedata, libfiber, libsync2
rsx: local memory 0xf900000 bytes at 0xc0000000
rsx: null RSX FIFO thread started
cellAudio: WASAPI output opened, buffer 4800 frames
cellSysutil: cellVideoOutGetDeviceInfo -> 4 modes, first 1920x1080
gpu: display buffer 0: offset 0x6c0000 pitch 5120 1280x720
rsx: flip 1 (buffer 0) worst 0.0 ms
cellGame: cellGameBootCheck -> type 2
```

Autrement dit : mémoire invitée, modules, audio, RSX, tampons d'affichage 1280x720, **premier
flip**, et les threads du jeu (`file`, `TrophyThread`, `CdStream`, `textdb`) tournent. Le jeu
demande ensuite ses fichiers et s'arrete faute de les trouver :

```
fs: open '/dev_bdvd/PS3_GAME/USRDIR/PS3DataMain.obb' -> ENOENT
fs: open '/dev_bdvd/PS3_GAME/USRDIR/PS3Data.obb'    -> ENOENT
fs: open '/dev_bdvd/PS3_GAME/USRDIR/TEXT/PS3/AMERICAN.GXT' -> ENOENT
fs: open '/dev_bdvd/PS3_GAME/USRDIR/DVDFileLayout.txt' -> ENOENT
crash: exception 0xc0000005 ... (guest 0x0)
```

Ce qu'il reste a deposer : les deux grosses archives (`PS3DataMain.obb` 1 479 813 213 o,
`PS3Data.obb` 708 640 703 o) et le dossier `TEXT/` du disque. Le crash suit l'absence des donnees,
pas autre chose.

Note de methode : le chemin des donnees est `/dev_bdvd/<...>` cote invite, mappe sur
`<PS3BASE_DISC_DIR>/<...>` cote hote ; deposer les fichiers a plat dans `disc` ne suffit pas, il
faut l'arborescence `disc/PS3_GAME/USRDIR/`. Comme l'API de dossiers du portail refuse de creer un
dossier, c'est **l'application** qui cree l'arbre au demarrage (`disc\PS3_GAME\USRDIR`), et les
fichiers sont ensuite deposes par l'API fichiers.

### 5.24 Capturer l'ecran de la console (mesure 2026-12-08)

La preuve visuelle d'un essai est disponible par une adresse qui n'est pas celle qu'on essaie
naturellement :

```sh
curl -k -o shot.png https://<ip>:11443/ext/screenshot     # PNG 1920x1080 de l'ecran affiche
curl -k -o shot.png 'https://<ip>:11443/ext/screenshot?download=true'
```

`/api/resourcemanager/screenshot` repond **404** sur cette console ; `/ext/screenshot` repond **200**
et rend l'image entiere. Source : [WDP media capture API]
(https://learn.microsoft.com/en-us/windows/uwp/xbox-apps/wdp-media-capture-api).

`tools/xbox/deploy.sh --screenshot [--out shot.png]` l'encapsule. Deux precautions :

- l'application doit etre **au premier plan** : lancer, attendre quelques secondes, puis capturer ;
- l'ecran de Dev Home **montre les comptes du proprietaire** : une telle capture ne va pas dans un
  depot. Capturer l'application, pas l'accueil.

### 5.25 Le jeu TOURNE sur la console : 1021 images, aucun crash (mesure 2026-12-08)

Avec les deux grosses archives en place (`PS3Data.obb` 708 640 703 o et `PS3DataMain.obb`
1 479 813 213 o), le jeu ne se contente plus de demarrer : il **tourne**. Extrait du journal, 30 s
apres le lancement :

```
I rsx: flip 1021 (buffer 0) worst 42.4 ms, >50ms 0, >100ms 0
I rsx: fifo 5s: busy 28.7%, idle 71.3%, methods 25.5% (39k/s)
I rsx: fifo 5s packets: flip 25.4%, bulk 14k/s
I cellAudio: audio stats: 938 blocks, 134 late wakeups, 0 device underruns
I memory: sys_memory_allocate(0x100000) -> 0x42f00000 (used now 49 MiB)
```

**1021 flips en 30 s, soit ~34 images/s**, aucune ligne `crash`, audio sans sous-alimentation.
Le rendu, lui, reste « headless » : `gpu: Vulkan loader not available, running headless`. Ce que
montre l'ecran est donc le clear orange de wgpu (capture `captures/0006-console-jeu-en-cours.png`),
avec le libelle de la coquille — l'image du jeu n'est pas encore branchee dedans.

### Deposer les donnees : le portail accepte les gros fichiers

Mesure utile : `POST /api/filesystem/apps/file` accepte un fichier de **1 479 813 213 octets**
(reponse 200, 64 s depuis le reseau local). Deux details qui font gagner du temps :

- le transfert peut partir **directement de la machine qui heberge les donnees** (le bac a sable
  Harbor joint la console), au lieu de passer par le poste de developpement ;
- l'API **ne cree pas les dossiers** : c'est l'application qui cree `disc/PS3_GAME/USRDIR` a son
  demarrage, sinon l'envoi repond `500` (`File move failed`).

### 5.26 90 secondes sur la console : 3961 images, 289 Mo, aucun tirage (mesure 2026-12-08)

Apres 96 s d'execution continue :

```
I rsx: flip 3961 (buffer 0) worst 93.8 ms, >50ms 4, >100ms 0
I rsx: fifo 5s: busy 24.5%, idle 75.5%, methods 21.7% (39k/s)
I rsx: fifo 5s packets: draw 0.0% (0k/s) flip 21.6% (0k/s) bulk 13k/s
I main: pgw: 17597 host writes, 14928902 bytes, 0 staged for overlap
I savedata: load 'NPUB31790SETTINGS' -> no data
I fs: open 'PS3DataMain.obb' flags 00 -> 14
```

- **3961 images en 96 s, soit ~41 img/s**, aucun crash ;
- memoire de l'application **stable a 289 Mo** pendant tout l'essai — la limite de 1 Go du mode
  application n'est pas un probleme pour ce titre ;
- le jeu lit ses archives et ecrit en memoire (`pgw: 17597 host writes`), cherche ses sauvegardes
  (`no data`, normal au premier lancement) ;
- **`draw 0.0%`** : aucune geometrie n'est encore dessinee. Le jeu est dans sa phase de chargement,
  pas a l'ecran titre.

Une piste concrete dans le journal : le jeu demande des fichiers de shaders qui n'existent pas sur
le disque (`Shaders/4000031.vert`, `.pix`, ... -> `ENOENT`) ; ils voyagent normalement dans les
archives, et savoir si le jeu les attend ou les recompile est le prochain point a instruire.

C'est aussi le point ou le plan doit etre honnete : **le jeu tourne, il ne se voit pas**. Le
rendu reste `headless` (Vulkan absent) et la surface wgpu affiche encore le clear de la coquille.
Les deux chantiers qui restent sont donc (1) comprendre l'absence de tirages, (2) brancher le
backend wgpu du runtime sur le `SwapChainPanel` au lieu de son chemin Vulkan.

### 5.27 La cause de « 0 tirage » : l'epinglage des threads (mesure 2026-12-08)

Le jeu tournait mais ne dessinait rien (`draw 0.0% (0k/s)`), alors que la meme image sous Wine, y
compris **sans Vulkan**, dessine (`draw 0.0% (1k/s)`). La difference n'etait ni le disque (1145
`ENOENT` identiques des deux cotes) ni les fichiers : c'etait **l'epinglage des threads**.

Le runtime place ses threads d'invite sur des cœurs lus sur l'hote (`place: thread placement
'mode=mask;ppu:main_thread=c0;fifo=c1;...', cores [0,1] [2,3] [4,5] [6,7]`). Dans un conteneur
applicatif, les cœurs reellement utilisables sont un **sous-ensemble** : epingler un thread sur un
cœur que le conteneur ne possede pas le laisse affame.

Mesure, avec `GOWA_PLACE=off` dans la meme application sur la console :

```
I rsx: fifo 5s packets: draw 0.0% (1k/s) flip 0.1% (0k/s) bulk 17k/s other 30k/s
I rsx: flip 1621 (buffer 0) worst 22.0 ms, >50ms 0, >100ms 0
```

**Les tirages apparaissent** (1k/s, comme la reference Wine) et la cadence monte a ~41 img/s sans
pas de plus de 50 ms. L'entree UWP desactive donc l'epinglage par defaut (`GOWA_PLACE=off` si la
variable n'est pas fournie) ; le jour ou le placement sera voulu sur console, il faudra le derivier
des cœurs que le conteneur possede, pas de ceux de l'hote.

### 5.28 Le tampon d'affichage est noir sans renderer — console et Wine pareil (mesure 2026-12-08)

Le runtime sait vider une image **sans GPU** : `PS3BASE_DUMP_FRAMES=<n>` ecrit un PPM toutes les n
images en lisant directement la memoire d'invite, et journalise le nombre de pixels non noirs.
C'est l'instrument qui manquait pour savoir si le jeu *dessine* quelque chose.

Mesure, meme binaire, meme disque, trois environnements :

| environnement | tirages | `frame: ... nonblack` |
|---|---|---|
| console | `draw 1k/s` | **0/921600 (0,00 %)** |
| Wine, Vulkan **desactive** | `draw 1k/s` | **0/921600 (0,00 %)** |
| Wine, Vulkan actif | `draw 1k/s` | le port affiche le jeu (mesures precedentes) |

Conclusion nette : **le tampon d'affichage est rempli par le renderer de l'hote, pas par le jeu**.
Sans renderer, l'image reste noire — sur la console comme sous Wine. Le jeu, lui, soumet bien ses
tirages (1 k/s) : c'est le rendu qui manque, et il manque de la meme facon des deux cotes.

Cela cadre le travail restant, et il n'y en a qu'un : **faire rasteriser le backend wgpu du runtime**
au lieu de son chemin Vulkan. Tout le reste est en place sur la console : application UWP qui
demarre, `SwapChainPanel` dont la surface wgpu est prouvee (60 images), manette lue, jeu qui tourne
a ~41 img/s dans 289 Mo, donnees en place, journal lisible.

Deux pieges evites pour ce diagnostic : `PS3BASE_DUMP_FRAMES` doit etre espace (une image toutes
les 400, sinon 2,7 Mo x 41 par seconde), et `PS3BASE_FRAME_DIR` doit pointer vers le dossier
inscriptible — c'est l'entree UWP qui les renseigne.

### 5.29 Le backend wgpu du runtime demarre sur la console (mesure 2026-12-08)

Le runtime ne leve son backend wgpu que si on le lui demande (`PS3BASE_WGPU=1`). L'entree UWP le
fait maintenant, avec `PS3BASE_WGPU_BACKEND=d3d12`, et le journal de la console dit :

```
I wgpu: device ready beside the Vulkan renderer
```

C'est la premiere brique du rendu cote runtime : instance, adaptateur et peripherique wgpu
**existent sur la console**, a cote (et sans) Vulkan.

Ce qui manque encore, et c'est desormais precis : le miroir ne recoit rien, parce qu'il est appele
a la fin du chemin Vulkan de `rsx_renderer` — et ce chemin s'arrete tot quand il n'y a pas de
Vulkan (`frame_cmd`, `init_objects`, creation de pipelines). Le travail restant est donc de
**traverser `draw()` sans Vulkan** : garder le decodage (indices, sommets, uniformes, textures) et
la construction de `DrawInputs`, sauter les appels `vkCmd*`, et laisser le miroir dessiner.

Deux obstacles deja identifies dans ce decodage :

- `ring_alloc()` alloue dans un `VkBuffer` hote : sans Vulkan il rend `false`, donc le decodage
  echoue. Il faut un anneau memoire simple (malloc) quand il n'y a pas de peripherique — le
  consommateur n'utilise que le pointeur CPU ;
- `draw()` commence par `VkCommandBuffer cmd = frame_cmd();` et `init_objects()` : a garder sous
  `if (vk_ready)`.

### 5.30 Traverser le decodage sans Vulkan : ce qui est fait (mesure 2026-12-08)

Sur la console, les deux conditions du rendu cote runtime sont desormais reunies dans le meme
lancement :

```
I gpu: all Vulkan entry points are no-ops, decoding continues
I wgpu: device ready beside the Vulkan renderer
```

et **aucun crash**. Ce qui a ete change, dans l'ordre ou les obstacles se sont presentes :

1. **le flux de methodes etait coupe** par `if (!enabled()) return;` (le presentateur Vulkan) :
   sans Vulkan, aucune commande `draw`/`clear` n'etait distribuee. La condition est maintenant
   `if (!enabled() && !gpu::wgpu::device_ready()) return;` — le backend wgpu est un renderer a part
   entiere, et sur console c'est le seul ;
2. **l'appel a une entree Vulkan nulle** tuait le processus en 20 ms (`0xc0000005` a l'adresse 0) :
   `tools/xbox/gen-vk-nop.sh` genere `vk_nop.cpp`, qui pointe **toutes** les entrees que volk declare
   sur une seule fonction vide (664 affectations). Le fichier est genere, pas ecrit a la main, et il
   est filtre par famille de plateforme (Android, Xlib, Fuchsia, ...) car volk ne declare celles-la
   que sous un define ;
3. **l'anneau de decodage** allouait dans un `VkBuffer` hote : sans peripherique il rendait `false` et
   le decodage echouait. Il retombe maintenant sur de la memoire hote (`_aligned_malloc`) et rend
   des handles nuls, que personne n'utilise sans GPU ;
4. **la bibliotheque d'import de wgpu** etait celle de juin (ancienne) : il manquait
   `wgpuRenderPassEncoderDrawIndexed` et consorts. Elle est regeneree depuis la DLL v29 livree
   (`objdump -p` -> `.def` -> `dlltool`), et liee en dynamique — l'archive statique entraine le std
   de Rust et donc `ws2_32`/`ntdll`, refuses par le conteneur ;
5. **`PS3BASE_HAVE_WGPU` n'etait pas defini pour `main.cpp`** : il est compile dans la cible de la
   DLL, pas dans la bibliotheque d'objets, donc le peripherique wgpu n'etait jamais cree. La cible
   porte maintenant le define et l'inclusion des en-tetes quand ils existent.

Ce qui reste : le decodage s'arrete encore avant le miroir (aucune ligne `ring buffer in host` ni
`wgpu: mirror`). Le prochain point a instruire est donc `draw()` ligne a ligne — programme, vertex,
fragment, cibles — avec `GOWA_TRACE_AT` pour faire parler `skip()`.

### 5.31 Ou le decodage s'arrete, mesure a la ligne (mesure 2026-12-08)

Apres avoir ouvert le flux de methodes et pose des no-ops pour tout Vulkan, `draw()` est bien
appele sur la console — et `PS3BASE_SKIP_LOG=1` dit exactement ou il abandonne :

```
   1777 draw skipped at line 3186      <- pas de cible de rendu
      4 draw skipped at line 3177      <- programme de fragment pas pret
      3 draw skipped at line 3174      <- programme de vertex pas pret
```

Le cas dominant (1777) est le plus instructif, parce que **les registres lus sont corrects** :

```
no target: color target 0x1 dmaA 0xfeed0000 dmaB 0xfeed0000 zeta 0xfeed0000
           fmt 0x90a0148 offA 0x6c0000 offZ 0x300000 pitchA 0x1400 clip 1280x720
```

Cible couleur 0x1, offset 0x6c0000, pitch 0x1400 (5120), format 0x90a0148, 1280x720 : tout est
la. Ce qui manque n'est pas l'information, c'est **l'objet** : `color_targets()` construit des
`Surface` a partir d'images Vulkan, et sans peripherique il n'en cree aucune et rend un vecteur
vide.

Le travail restant est donc precis et unique : **detacher `Surface` de `VkImage`**. Une cible doit
pouvoir etre decrite par ce que le decodage utilise reellement — offset, pitch, largeur, hauteur,
format, pointeur memoire — et le backend wgpu s'en sert tel quel ; le chemin Vulkan, lui, continue
de creer son image. Tant que ce n'est pas fait, aucune cible n'existe et aucun tirage n'arrive au
miroir, meme avec toutes les autres briques en place.

Deux choses au passage, utiles au guide : `PS3BASE_SKIP_LOG` et `PS3BASE_DRAW_LOG` sont les deux
interrupteurs qui rendent ce diagnostic possible (le `GOWA_TRACE_AT` ne suffit pas : il est arme
depuis le chemin de presentation, celui qu'un lancement sans Vulkan n'atteint jamais).

### 5.32 Le decodage passe les cibles, l'anneau et le pipeline (mesure 2026-12-08)

Trois obstacles ont ete leves a la suite, chacun mesure par le numero de ligne que `skip()`
rapporte :

| ce qui bloquait | symptome | correctif |
|---|---|---|
| cibles de rendu | 1777 sauts, « pas de cible » alors que les registres etaient bons | `Surface` porte un pointeur memoire hote (`vm::region_bases().video + offset`) et n'exige plus de `VkImage` ; l'image n'est creee que si un peripherique Vulkan existe |
| anneau de decodage | 1689 sauts, `ring_alloc` faux | repli memoire hote en `VirtualAlloc` (8 Mio par emplacement, pas les 256 Mio de Vulkan) — `_aligned_malloc` echouait sans le dire sur la console |
| pipeline | 1201 sauts sur `pipeline(k, ...)` | sans peripherique, pas de `VkPipeline` a creer : le wgpu construit le sien depuis le SPIR-V ; la creation n'est plus obligatoire |

Detail qui a coute un essai : le test « a-t-on Vulkan ? » ne peut pas etre `presenter::enabled()`.
Avec toutes les entrees Vulkan remplacees par des no-ops, le presentateur peut se croire demarre
alors qu'il n'y a aucun peripherique. Le test honnete est `vk().device != VK_NULL_HANDLE` — c'est
lui qui a fait apparaitre l'allocation de l'anneau.

Resultat : plus aucun saut en masse, et le decodage va **au-dela** du pipeline. Il s'y arrete
maintenant sur un appel nul dans un thread hote (`0xc0000005` a l'adresse 0), c'est-a-dire sur du
code qui supposait encore des objets Vulkan. C'est le point a instruire au tour suivant.

### 5.33 Le miroir recoit enfin les tirages du jeu, sur la console (mesure 2026-12-08)

Deux lignes, dans le journal de la console, qui valent tout le reste :

```
rsx: mirror block entered #0
rsx: mirror draw #0
```

Pour la premiere fois, un tirage decode par le runtime arrive au backend **wgpu**, et celui-ci le
dessine — sans Vulkan, sans crash (`crash` : 0 pendant l'essai), avec un seul saut residuel.

L'obstacle etait une fonction d'etat oubliee dans la table des no-ops : `vkCmdSetScissor` n'y etait
pas, donc l'appeler tombait sur un pointeur nul exactement entre le viewport et le scissor.
Il n'y etait pas a cause du **filtre du generateur** : il excluait par sous-chaine des familles de
plateforme, et le motif `SCI` (pour `SCI`, extension) attrapait « **Sci**ssor ». La lecon vaut d'etre
note : un filtre par sous-chaine sur des noms d'API est un piege ; il faut des motifs ancres ou une
liste blanche, et **verifier ce qui reste** (`grep -c vkCmdSetScissor vk_nop.cpp` -> 0 etait le
symptome, invisible autrement).

Diagnostic, pour le guide : la sequence `phase post-pipeline` / `A-after-begin-pass` /
`B-after-push-desc` / `C-before-ib` / `D-after-ib` / `E-after-viewport` / `F-after-scissor`, posee sous
`PS3BASE_PHASE_LOG`, a borne le crash a un intervalle de quatre appels en deux essais. Sous Wine, la
trace de pile de l'editeur de liens a donne le fichier fautif en une commande
(`addr2line -e ps3base.exe`) — la ou le gestionnaire de crash de la console n'imprime que `?`.

Reste : l'application se ferme apres ces deux tirages (Dev Home reprend l'ecran) et rien n'est
encore presente dans le `SwapChainPanel`. Le miroir dessine ; il faut maintenant qu'il presente, et
que l'application reste au premier plan.

### 5.34 Le rendu est branche, et l'application mourait sans le dire (mesure 2026-12-08)

`present()` commencait par `if (!enabled()) return false;` — donc le miroir dessinait et rien
n'etait presente. Corrige (`if (!enabled() && !wgpu::device_ready()) return false;`), le backend
presente, et l'application **mourait juste apres le premier tirage miroir**, sans une ligne dans le
journal applicatif ni dans le gestionnaire de crash.

La cause a ete rendue visible par un moyen generique, qui vaut d'etre dans le guide : **une
application empaquetee n'a pas de console, donc tout ce qu'une bibliotheque ecrit sur `stderr`
disparait**. L'entree UWP ouvre `<LocalState>\stderr.log` et fait `SetStdHandle(STD_ERROR_HANDLE, h)`
avant d'appeler le runtime. On lit alors :

```
thread '<unnamed>' panicked at src/conv.rs:783:5:
Shader not provided.
panic in a function that cannot unwind -> aborting
```

C'est un **panic Rust dans wgpu-native** : un panic dans une fonction « qui ne peut pas se derouler »
abandonne le processus, ce qui explique la disparition silencieuse.

`conv.rs:783` est le point ou wgpu decide quelle source de shader il a recu ; « Shader not provided »
signifie qu'il **ne voit aucune source** alors que nous lui passons une chaine SPIR-V de 2467 mots
(`wgpu: shader module: words ... count 2467` dans notre journal). L'hypothese la plus solide est un
**desaccord de revision** entre l'en-tete `webgpu.h` avec lequel le runtime est compile et la DLL
`wgpu_native.dll` chargee sur la console (les valeurs de `WGPUSType` changent d'une revision a
l'autre) ; le prochain essai doit reconstruire la DLL depuis l'arbre dont on compile les en-tetes,
et garder les deux au meme endroit.

### 5.35 La cause du panic : la DLL wgpu sans la fonctionnalite `spirv` (mesure 2026-12-08)

Le panic `Shader not provided` (`conv.rs:783`) n'etait ni un desaccord d'en-tetes ni une chaine
mal construite : la **DLL wgpu-native avait ete construite sans la fonctionnalite `spirv`**. Dans
`conv.rs`, la branche qui accepte du SPIR-V est sous `#[cfg(feature = "spirv")]` ; sans elle, un
module dont la seule source est SPIR-V tombe dans `panic!("Shader not provided.")`, et un panic
dans une fonction sans deroulement abandonne le processus.

La DLL livree avait ete construite avec `--features dx12,wgsl`. Il faut :

```sh
cargo build --release --target x86_64-pc-windows-msvc --no-default-features \
    --features dx12,wgsl,spirv --lib
```

Mesure : DLL de 5 223 936 o (sans `spirv`) -> **6 383 104 o** (avec). Sur la console, la difference
est nette :

| | avant | apres |
|---|---|---|
| processus apres 20 s | **mort** | **vivant, 696 Mo** |
| `panic` dans stderr | oui | **0** |
| `mirror draw` | 1 puis mort | **4 et il continue** |

Deux pieges d'outillage rencontres au passage : `rustup` n'est pas dans le `PATH` d'un script `sh`
(`PATH=/root/.cargo/bin:$PATH`), et rustc par defaut est **1.85.1**, trop vieux pour wgpu-native
(`rust-version = 1.87`) ; il faut `RUSTUP_TOOLCHAIN=1.93`.

### Ce qui reste pour l'image

La coquille et le runtime ont chacun leur instance wgpu sur le meme `SwapChainPanel` : la coquille
efface en orange a chaque image, donc elle recouvre ce que le runtime presente. La prochaine etape
est de **laisser le panneau au runtime** (la coquille s'arrete apres ses premieres images), et de
fournir au miroir les textures qu'il ignore encore (`mirror tex unit N SKIPPED (texture null)`) :
elles viennent du chemin Vulkan, qu'il faut remplacer par la memoire d'invite, exactement comme
pour les cibles de rendu (5.32).

### 5.36 L'ecran affiche enfin une image du RUNTIME (mesure 2026-12-08)

La coquille ne dessine plus : elle cree le `SwapChainPanel`, le transmet, et s'arrete. Un seul
moteur possede la surface, celui du runtime.

Mesure, capture a l'appui (`gta-sa-port/docs/xbox/captures/0007-console-rendu-du-runtime.png`) :
l'ecran n'est plus orange, il est **bleu nuit**, et le texte de la coquille reste lisible par-dessus.
Autrement dit : ce que la console affiche vient desormais du **backend wgpu du runtime**, pas d'un
clear de demonstration.

C'est la fin d'une confusion qui a coute plusieurs essais : **deux instances wgpu sur le meme
`SwapChainPanel`** — la coquille effacait en orange a chaque image et recouvrait tout ce que le
runtime presentait, ce qui donnait l'impression que rien n'arrivait. Un panneau, un proprietaire.

Il reste, dans l'ordre :

1. les textures du miroir (`mirror tex unit N SKIPPED (texture null)`) : elles viennent encore du
   chemin Vulkan, il faut les lire dans la memoire d'invite comme on l'a fait pour les cibles ;
2. le contenu du jeu lui-meme : il charge encore (aucun tirage avant ~1,2 s, et l'ecran de
   chargement n'est pas encore produit par ses propres shaders).

### 5.37 La surface du panneau existe enfin — et `wgpuSurfaceConfigure` plante (mesure 2026-12-08)

**Correction d'une conclusion precedente, fausse.** Le fond bleu de l'ecran n'etait pas « le fond
du miroir » : c'etait le fond de la page XAML, visible parce que **rien** n'etait presente. Le
journal le disait et je ne l'avais pas lu : `wgpu: surface format %d differs from the target's %d;
not presenting`. Un SwapChainPanel sans presents garde ce que XAML a peint dessous.

La raison de fond : le code qui cree la surface etait sous `#if defined(PS3BASE_UWP)`, et
`wgpu_backend.cpp` est compile dans la **bibliotheque d'objets**, qui ne porte pas ce define. La
branche etait donc du code mort sur la console — aucune surface, aucun present, et un refus a
chaque image. Trois corrections :

1. la decision ne depend plus d'un define mais du **panneau** (`gpu::wgpu::set_panel`, appele par
   l'entree UWP) ;
2. l'en-tete d'extension `webgpu/wgpu.h` est inclus (les types SwapChainPanel n'y sont pas dans
   `webgpu.h`) et la structure est construite a la main — les en-tetes livres n'ont pas de
   `WGPU_SURFACE_SOURCE_SWAPCHAIN_PANEL_INIT` ;
3. `PS3BASE_WGPU_PRESENT_TEST=1` efface la surface en **magenta** et presente, pour distinguer un
   vrai present du fond XAML.

Mesure : le journal affiche desormais `wgpu: surface from panel 0x... -> 0x...`, donc la surface
est creee. **Mais l'application meurt dans `wgpuSurfaceConfigure`** (`crash #6
wgpuSurfaceConfigure+0x185`, puis le fond XAML revient). Piste : la configuration d'une swapchain
XAML doit se faire sur le thread d'interface ; nous l'appelons depuis le thread de rendu.

Note methodologique : le proprietaire du panneau et la creation de la surface sont deux sujets
differents ; les avoir confondus a fait conclure trop vite sur une capture.

### 5.38 Configurer la swapchain XAML sur le thread d'interface (mesure 2026-12-08)

`wgpuSurfaceConfigure` plantait quand il etait appele depuis le thread de rendu. La piste suivie :
une swapchain XAML se configure depuis le **thread d'interface**. L'entree UWP expose donc un
second point d'entree, `ps3base_uwp_gpu_preinit(panel, log)`, que la coquille appelle depuis son
gestionnaire `Loaded` — instance, adaptateur, peripherique, surface et configuration se font la ;
le thread du jeu trouve ensuite le peripherique deja pret (`wgpu::init` rend `true` aussitot).

Deux mesures utiles en chemin :

- **premier essai : `wgpu device refused on the UI thread`** — parce que les variables
  `PS3BASE_WGPU`/`PS3BASE_WGPU_BACKEND` n'etaient posees que dans `ps3base_uwp_main`, qui tourne
  **apres** le preinit. `wgpu::enabled()` lisait donc un environnement vide. Corrige : le preinit
  pose lui-meme les variables (et `_putenv_s`, pas seulement `SetEnvironmentVariableW`, sans quoi
  `getenv` ne les voit pas) ;
- **`launch=400`, `ErrorCode -2147219196` (E_ABORT) apres plusieurs installations successives
  pendant qu'une instance tournait** : le portail refuse de lancer une application deja vivante, et
  il n'existe **aucun point d'API pour la terminer** (deja constate : DELETE taskmanager 400, POST
  resourcemanager 404). Il faut la fermer depuis la console. A retenir pour la boucle de mise au
  point : une installation pendant qu'une instance tourne laisse l'app dans un etat ou elle ne peut
  plus etre lancee, et seule la manette peut la fermer.

### 5.39 Priorite : l'application doit rester vivante (mesure 2026-12-08)

L'application s'ouvrait puis se fermait **en moins de trois secondes**. Le journal donne le point
exact : `wgpuSurfaceConfigure+0x185`, c'est-a-dire un **abandon Rust** a l'interieur de wgpu quand on
configure la swapchain d'un `SwapChainPanel`. Un abandon ne se rattrape pas : tout le processus meurt,
quel que soit le thread (mesure sur le thread de rendu **et** sur le thread d'interface via un
preinit).

Decision prise, et c'est la priorite : **le runtime ne touche plus au panneau**. `set_panel()` n'est
plus appele depuis `ps3base_uwp_main`, le preinit n'est plus appele par la coquille. Resultat mesure,
avec le protocole de capture qui va bien :

| temps | `Grove.exe` |
|---|---|
| 5 s | vivant, 312 Mo |
| 10 s | vivant, 319 Mo |
| 15 s | vivant, 325 Mo |
| 20 s | vivant, 608 Mo |
| 25 s | vivant, 823 Mo |
| 30 s | vivant, 736 Mo |
| 35 s | vivant, 916 Mo |

et **toujours vivant apres les trois captures** (563 Mo). Le jeu charge donc normalement.

### Le protocole de capture, obligatoire

Une capture isolee ne prouve rien : elle tombe sur l'ecran de demarrage, sur Dev Home quand
l'application est morte, ou sur une image figee. `tools/xbox/deploy.sh --screenshot` impose
desormais :

1. attendre que le processus soit **vivant depuis 15 s** (`XBOX_ALIVE_SECONDS`),
2. prendre **trois** captures a 3 s d'intervalle (`XBOX_SHOTS`),
3. **reverifier** que le processus est encore vivant, et echouer sinon (`the app died during the
   captures: the pictures prove nothing`).

### Verdict des trois captures, et ce qu'il reste

**Bleu.** Les trois captures montrent le fond de la page XAML : le runtime ne presente toujours
rien, puisqu'il n'a plus de surface du tout. C'est coherent, et c'est l'etape suivante : faire
posseder la surface par la **coquille** (cela a deja fonctionne : 60 images presentees) et lui faire
afficher les images produites par le runtime — le miroir dessine deja, il ne manque que le
transfert des pixels.

### Terminer un processus : l'appel qui manquait

`DELETE /api/taskmanager/process?pid=<pid>` avec le couple CSRF habituel, le pid se lisant dans
`GET /api/resourcemanager/processes` (champ `ProcessId`). Mesure : 200. Sans cela, une application
laissee vivante empeche toute relance (`launch=400`, `E_ABORT`), et il n'y a aucun moyen de la fermer
depuis le poste.

### 5.40 L'image du runtime arrive a l'ecran (mesure 2026-12-08)

Le montage retenu, apres l'abandon de `wgpuSurfaceConfigure` cote runtime :

- la **coquille** possede la surface (elle seule sait configurer un `SwapChainPanel` sans
  abandonner) ;
- le **runtime** rend hors ecran et expose `ps3base_uwp_read_frame(dst, taille, &w, &h)`, qui lit
  sa cible de rendu en RGBA8 (`wgpuCommandEncoderCopyTextureToBuffer` + `wgpuBufferMapAsync`) ;
- la coquille copie ces pixels dans une texture (`wgpuQueueWriteTexture`) puis dans l'image du
  swapchain (`copyTextureToTexture`) et presente.

Mesure : l'ecran n'est plus le fond bleu de XAML. Les trois captures du protocole (28 896 octets
chacune) montrent une **image produite par le runtime** (`captures/0008-...png`), avec le processus
vivant a 3, 6, 9, 12, 15 et 18 s (467 -> 504 Mo) et la ligne `present: runtime frames will be shown`.

Ce que la capture dit aussi, et qui reste a corriger :

- l'image est **deformee en parallelogramme** — signature d'un decalage de ligne (le
  `bytesPerRow` de la copie ne correspond pas a la largeur attendue par la texture) ;
- le texte de la page XAML reste visible **par-dessus** : le `SwapChainPanel` est sous la grille de
  texte, pas devant.

Deux pieges appris ici, tous deux dus a un abandon Rust qui tue le processus sans un mot :

1. `wgpuBufferGetConstMappedRange` sans `wgpuBufferMapAsync` prealable -> `Buffer is not mapped` ;
   il faut demander la copie (`WGPUBufferMapCallbackInfo`, mode `AllowSpontaneous`) et pomper
   `wgpuDevicePoll` jusqu'au callback ;
2. presenter depuis un thread alors que le peripherique de la coquille n'existe pas (parce qu'on
   avait desactive sa creation) -> `panicked: invalid device`. Un peripherique, un proprietaire.

### 5.41 Ce que la capture 0008 prouvait vraiment, et la regression qui a suivi (mesure 2026-12-08)

La capture 0008 (parallelogramme vert) prouvait que **des pixels du runtime atteignent l'ecran** —
c'est acquis — mais pas que la geometrie etait juste : le parallelogramme est la signature d'une
copie dont le `bytesPerRow` ne correspond pas a la largeur de la texture de destination. La
destination fait 1920 de large (le panneau decide de la taille de la swapchain, pas notre
configuration), et copier une image de 1280 lignes dedans decale chaque ligne : d'ou le cisaillement.

Tentative de correction ce tour, et **regression assumee** : mise a l'echelle CPU vers 1920x1080
+ swapchain configuree en 1920x1080. Deux consequences mesurees :

- `wgpuSurfaceConfigure` refuse alors la configuration, et l'application meurt ;
- en revenant a 1280x720, c'est le **runtime** qui abandonne, sur un autre chemin :
  `panicked at src/conv.rs:1643: invalid bind group entry for bind group descriptor` — une entree de
  bind group invalide (vue ou sampler nul) lors de la creation, ce qui tue le processus.

Autrement dit : le dernier etat **stable** reste celui de la version 0.1.7.2 (application vivante de
3 a 18 s, image du runtime a l'ecran, capture 0008), et les deux corrections a faire sont :

1. **valider les entrees du bind group** avant `wgpuDeviceCreateBindGroup` — le meme genre de garde
   que celle ajoutee pour `make_buffer` : une texture ou un sampler nul doit faire sauter le tirage,
   pas le processus ;
2. **copier a la taille reelle de la swapchain** : lire les dimensions effectives de la texture de
   surface (`wgpuSurfaceGetCurrentTexture`) et adapter la copie, au lieu de supposer 1280x720.

Note de methode, et elle est pour moi : `panel_gpu.cpp` a ete casse par un remplacement de chaine
dont les bornes (`find`) ne correspondaient pas, et il a fallu le reecrire. Un fichier qui marche ne
se modifie pas par chirurgie de texte : il se relit avant, et il se garde une copie.

### 5.42 Les deux correctifs sont ecrits ; la relance est bloquee (mesure 2026-12-08)

**Correctif 1 — garde sur les bind groups (runtime).** wgpu-native **abandonne** sur une entree de
bind group invalide (`conv.rs:1643`, « invalid bind group entry »), et un abandon tue le processus.
Le groupe est desormais verifie avant `wgpuDeviceCreateBindGroup` : une vue ou un sampler nul, et le
tirage est **saute** avec un avertissement au lieu de faire mourir l'application. Les samplers
retombent aussi sur le sampler factice quand le leur est nul.

**Correctif 2 — copier a la taille reelle de la surface (coquille).** La taille de la swapchain est
decidee par le panneau (1920x1080), pas par notre configuration : copier une image de 1280 lignes
dedans decalait chaque ligne, d'ou le parallelogramme. La coquille lit maintenant la taille de la
texture de surface (`wgpuTextureGetWidth/Height`), met l'image a l'echelle du CPU vers cette taille,
et copie avec l'etendue correspondante. Le journal dira `present: surface is 1920x1080` au premier
image.

**Ce qui n'a pas pu etre verifie : la relance.** Apres plusieurs installations, le portail repond
`launch=400` (`E_ABORT`) alors qu'**aucun processus Grove n'existe** (`/api/resourcemanager/processes`
est vide) : la console croit encore l'application vivante, et ni `DELETE taskmanager/process` (rien a
tuer) ni `resourcemanager/applications/terminate` (404) ne la remettent d'aplomb. Il faut la fermer
depuis le tableau de bord, ou redemarrer la console, avant de pouvoir mesurer.

Les deux correctifs sont compiles et empaquetes (v0.1.8.0) ; le prochain essai est une simple
installation + capture, des que la console accepte de relancer.

### 5.43 Essai a blanc du guide sur un second jeu (Minecraft) -- jusqu'ou il mene (mesure 2026-12-08)

Le guide doit servir a un autre jeu deja porte sous Linux. Essai reel sur Minecraft
(`/root/Dev/ps3base2-travail`, profil `mc`, ELF `mc.elf`, disque `BLES01976`), en suivant les
etapes telles qu'elles sont ecrites.

**Ce qui marche, et c'est generique** : la configuration croisee depuis Linux, avec les memes
variables et le meme outil que pour GTA --

```sh
cmake -S <runtime> -B /workspace/mcbuild -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=<runtime>/cmake/toolchain-mingw64.cmake \
    -DPS3BASE_GENERATED_DIR=/workspace/mc/out-mc/ppu \
    -DGOWA_SPU_GENERATED_DIR=/workspace/mc/out-mc/spu \
    -DWGPU_DIR=/workspace/wgpu-hdr
```

**CFG_OK** en une passe, avec deux precisions que le guide ne disait pas et qu'il dit maintenant :

- le generateur est **Ninja** (`-G Ninja`), sinon CMake cherche `make` et echoue sur
  « unable to find a build program » ;
- les *sources generees* sont **deux** repertoires, PPU **et** SPU (`GOWA_SPU_GENERATED_DIR`), et
  CMake refuse de configurer sans le second : message clair, mais il faut le lire.

**La ou ca s'arret, et c'est le vrai enseignement** : la compilation echoue sur le code genere du
second jeu, pas sur le runtime :

```
/workspace/mc/out-mc/ppu/libfs_000.cpp:598:14: error: 'bc_cond_at' is not a member of 'ppu'
```

Symptome : des dizaines d'erreurs `X is not a member of ppu` dans les fichiers `out-*/ppu/*.cpp`.
Cause : ces sources ont ete **produites par une version anterieure du runtime**, et l'API a change
depuis (`bc_cond_at` -> `bc_cond`). Correction : **regenerer** les sources PPU/SPU du jeu avec le
*lifter* de l'arbre courant (`tools/lift-title-S1.sh <titre>` dans le depot de portage), puis
reconfigurer. Autrement dit : le code genere est lie a la version du runtime, comme un en-tete
precompile — et le guide doit le dire **avant** l'etape de compilation, pas apres l'echec.

C'est exactement ce qu'un essai a blanc doit produire : une etape manquante, trouvee sur un second
jeu, ecrite dans le guide pour les suivants.

### 5.44 Essai a blanc, suite : la regeneration fonctionne (mesure 2026-12-08)

L'etape manquante trouvee au tour precedent (regenerer les sources du jeu avec le lifter de l'arbre
courant) est **executee et validee** sur Minecraft :

```sh
# 1. graines statiques, une par image du manifeste
python3 tools/static_seeds.py --elf <elf> --name <image> --out <out>/gen/seeds/<image>.txt
# 2. generation du code PPU
python3 recomp/ppu/codegen.py recomp/images-mc.json ref/nid_db.json <out>/ppu
```

Resultat mesure : `total functions 23302 imports 590 exports 781` pour 9 images (9742 fonctions pour
l'ELF principal), et les fichiers `mc_000.cpp` ... sont ecrits. Les sources precedentes, elles,
dataient d'une autre version du runtime -- d'ou `bc_cond_at`.

**Deux dependances que le guide doit nommer** (elles ont bloque cet essai) :

- `ref/nid_db.json` (246 580 octets) : la base des NID, indispensable a `codegen.py`. Absente du
  bac a sable, il faut la copier depuis le depot de portage ;
- `tools/static_seeds.py` : les graines se calculent **avant** la generation, une par image.

La compilation qui suit porte sur 480 objets ; elle est lancee avec les sources fraiches. Le detail
du resultat est au journal (tour ou l'essai se termine).

### 5.45 Apres redemarrage de la console : le lancement echoue toujours, et le journal dit ou (mesure 2026-12-09)

La console a ete redemarree a distance (`POST /api/control/restart`, corps vide **avec**
`Content-Length: 0`, sinon 411). Le portail repond, l'installation passe (`install=202`), et le
lancement repond toujours :

```
launch=400  {"ErrorCode": -2147219196}   (E_ABORT)   -- aucun processus Grove.exe, meme a 3 s
```

Le redemarrage innocentait donc l'hypothese « etat bloque » : **l'application meurt au demarrage**,
et le portail traduit cela en `E_ABORT`.

Le journal de la coquille donne le point exact, et il est plus loin qu'avant :

```
gpu: instance acquired
gpu: surface created from the panel
gpu: adapter acquired
gpu: device and queue acquired          <-- s'arrete ici
```

Autrement dit elle meurt dans **`wgpuSurfaceConfigure` cote coquille** — alors que la meme
configuration fonctionnait en 0.1.7.2. C'est donc ma reecriture de `panel_gpu.cpp` qui a introduit la
regression, pas le runtime.

**Et je ne peux pas lire la panique**, parce que la coquille n'a pas de `stderr` capture (seul le
runtime redirige le sien). Lecon a mettre dans le guide, tout de suite : **une coquille UWP doit
rediriger son propre `stderr` vers un fichier des la premiere ligne**, sans quoi un abandon Rust cote
coquille est invisible et le diagnostic s'arrete au dernier `gpu:` affiche.

`deploy.sh --launch` gere desormais le dernier recours : si le lancement est refuse **et** qu'aucun
processus n'est vivant, il redemarre la console (avec `Content-Length: 0`), sinon il s'arrete en
disant de fermer l'application sur la console.

### 5.46 Le stderr de la coquille parle : deux morts differentes (mesure 2026-12-09)

La redirection de `stderr` (`shellerr.cpp`, des la premiere ligne de `OnLaunched`) a transforme le
diagnostic. Deux versions successives l'illustrent :

| version | ce que dit `shell-stderr.log` | conclusion |
|---|---|---|
| 0.1.8.2 | `Surface is not configured for presentation` (abandon Rust) | le thread orange appelait `wgpuSurfaceGetCurrentTexture` **avant** toute configuration : c'est un bug de ma coquille, pas de wgpu |
| 0.1.8.3 | **fichier vide** (0 octet), processus disparu avant 3 s | plus aucune panique : la mort est **silencieuse**, et elle tombe pile sur `wgpuSurfaceConfigure` appele depuis le thread de presentation |

**Configuration tardive : ce que ca a appris.** Deplacer `wgpuSurfaceConfigure` hors du gestionnaire
`Loaded` (ou il tuait l'application) vers le thread de presentation, apres 2 s, a fait *vivre*
l'application plus longtemps et a permis au runtime de demarrer (`ps3base_uwp_main entered`). Le
`Loaded` est donc bien trop tot pour configurer une swapchain de panneau.

**Ce qui reste, et l'hypothese a tester.** Un abandon silencieux dans `wgpuSurfaceConfigure` ressemble
a une faute d'acces, pas a une erreur de validation. La piste la plus solide : wgpu 29 documente
`WGPUSurfaceSourceSwapChainPanel` comme prenant l'interface d'un panneau **WinUI 3**
(`Microsoft.UI.Xaml.Controls.SwapChainPanel`, `ISwapChainPanelNative` de
`microsoft.ui.xaml.media.dxinterop`), alors que notre coquille est en **UWP XAML classique**
(`Windows.UI.Xaml.Controls.SwapChainPanel`) : les IID different. L'experience decisive est de ne plus
passer par wgpu pour le panneau du tout — creer une swapchain DXGI a la main (`CreateSwapChainForComposition`
puis `ISwapChainPanelNative::SetSwapChain`) et y copier les pixels du runtime.

Note : le `wgpuSurfaceConfigure` d'une surface de panneau doit **suivre** la mise en page du panneau,
jamais la preceder ; et un `stderr` non redirige rend une faute silencieuse indiscernable d'un
`E_ABORT` du portail.

### 5.47 Le magenta arrive a l'ecran par une swapchain DXGI (mesure 2026-12-09)

**Mesure decisive de la soiree** : le panneau affiche **plein ecran magenta** (capture a l'appui),
produit par la coquille et non par XAML. Ce qui est prouve par la :

- une swapchain **DXGI de composition** (`CreateSwapChainForComposition`) peut etre posee sur notre
  `SwapChainPanel` UWP classique via `ISwapChainPanelNative::SetSwapChain` — donc **l'IID du panneau
  UWP passe bien**, ce qui confirme l'observation de Maxime (les 60 images orange de 19 h 48) et
  **infirme mon hypothese WinUI 3** ;
- la coquille peut donc posseder l'affichage **sans wgpu**, en D3D11 seul ;
- l'application reste vivante 21 s pendant que le jeu charge (393 -> 713 Mo).

Le chemin retenu cote coquille (`panel_dx.cpp`, versionne) :

```
D3D11CreateDevice -> IDXGIFactory2::CreateSwapChainForComposition(1920x1080, BGRA8)
  -> ISwapChainPanelNative::SetSwapChain   (journal : "dx: swapchain set on the panel")
  -> texture dynamique 1920x1080, Map/ecriture des pixels RGBA du runtime (BGR echange), Unmap
  -> CopyResource vers le backbuffer -> Present1(1, 0)
```

**Et le transfert des pixels a change de camp, pour une raison mesuree** : la lecture du device wgpu
depuis le thread de la coquille ne livrait jamais le callback de `MapAsync` (la coquille restait sur
son magenta de secours, donc « pas d'image »). Le runtime capture desormais **sur son propre thread**
(`capture_frame_for_host()`, appele depuis `presenter::flip`), garde la derniere image dans un tampon
protege par un mutex, et `ps3base_uwp_read_frame` ne fait plus que la copier. Journal cote coquille :
`dx: runtime frames on screen`.

**Ce qui reste ouvert, et c'est precis** : l'ecran est encore magenta alors que le test magenta est
eteint cote runtime (`gowa.log` ne contient plus `PRESENT_TEST`). Deux suspects, a trancher par une
mesure et non par un raisonnement :

1. la DLL servie au paquet n'est pas la nouvelle (le binaire a exactement la meme taille qu'avant) —
   verifier l'empreinte de `ps3base_uwp.dll` sur la console contre celle du bac a sable ;
2. la cible du miroir est encore la texture effacee en magenta, et c'est elle qui est lue.

### Ce que ce tour a coute, et la lecon

Trois versions ont brule sur une hypothese (WinUI 3) que **Maxime avait deja refutee par une
mesure** (l'orange du 19 h 48). Une observation de l'utilisateur devant l'ecran vaut une theorie :
elle passe avant, et elle aurait du m'arreter avant la reecriture DXGI.

### 5.48 Le blocage est dans la lecture de l'image, pas dans l'affichage (mesure 2026-12-09)

Le magenta plein ecran etant prouve (5.47), la question etait : pourquoi l'ecran ne change-t-il
pas ? Deux traces ajoutees dans la boucle de presentation (`panel_dx.cpp`) repondent :

```
dx: loop started            <-- la boucle tourne
(puis plus rien)
```

Ni `dx: first frame read ok`, ni `dx: no frame from the runtime` (qui s'ecrit tous les 300 echecs,
soit environ 5 s) n'apparaissent en 18 s. La boucle est donc **bloquee dans le premier appel a
`ps3base_uwp_read_frame`** — et comme cette fonction prend le mutex qui protege la derniere image,
elle bloque aussi la capture cote runtime.

Le suspect le plus solide est une attente **sans borne** cote runtime, dans `read_frame()` :
`wgpuDevicePoll(g.device, true, nullptr)` est un `WaitAny` **bloquant**. Appele depuis le thread du jeu
alors que rien n'est en attente, il ne rend jamais la main, et le mutex reste pris. La correction a
essayer est petite et testable **hors console** (sous Wine, ou la lecture a deja fonctionne) :

- soit `wgpuDevicePoll(g.device, false, nullptr)` dans une boucle bornee (deja ecrite pour
  `MapAsync`, il suffit de la reutiliser pour la copie),
- soit capturer sur un **thread dedie du runtime**, proprietaire du device, et publier l'image avec
  un simple `std::atomic` de sequence + double tampon (aucun mutex tenu pendant le GPU).

La seconde est la bonne architecture : le thread du jeu ne doit jamais attendre le GPU pour
l'affichage, et la coquille ne doit jamais tenir un verrou pendant une operation GPU.

### Ce que ce tour a appris sur la methode

Deux traces valent mieux que dix recompilations : `dx: loop started` a coute une version et a
elimine d'un coup toutes les hypotheses « la boucle ne tourne pas ». Ajouter **une trace avant et
une apres** chaque appel susceptible de bloquer, avant d'ecrire la moindre correction.

### 5.49 La chaine d'affichage est complete et vivante (mesure 2026-12-09)

Le blocage n'etait ni wgpu, ni DXGI, ni le panneau : c'etait **une porte logique de ma coquille**.
Dans la boucle de presentation, `have_frame = true` etait ecrit **apres** le bloc qui presente le
magenta de secours — et ce bloc fait `continue`. L'affectation n'etait donc jamais atteinte : la
boucle presentait du magenta **pour toujours**, alors que les images du runtime arrivaient.
Symptome exact : ecran magenta, aucune ligne `dx: read`/`dx: presented`, aucune erreur. La lecon est
la meme que 5.48 : une trace avant et apres chaque appel, et **relire l'ordre** des `continue`.

Apres correction (0.1.9.8), la mesure est nette :

```
dx: read       x17
dx: presented  x 8
```

et les trois captures cessent d'etre magenta : **19 756 octets, noir uni**. Ce noir est une
information, pas un echec — c'est la **vraie image du runtime**, dont la cible est encore vide.
Controle a 41 s : `Grove.exe` vivant, 716 Mo, et le miroir a bien atteint ses tirages
(`mirror draw` x5 dans `gowa.log`).

**Etat de la chaine, de bout en bout** :

| maillon | etat |
|---|---|
| coquille -> panneau (DXGI de composition) | **prouve** (magenta plein ecran, 5.47) |
| runtime -> coquille (capture sur le thread du jeu, tampon + mutex) | **prouve** (`dx: read`) |
| coquille -> ecran, en continu | **prouve** (`dx: presented` x8, app vivante 41 s) |
| contenu du miroir | **vide** : le miroir tire (`mirror draw`), mais sa cible reste noire |

Le prochain travail n'est donc plus du portage Xbox : c'est le rendu du miroir, et il se fait
**hors console**, sous Wine, ou la lecture de la cible fonctionne et s'ecrit en PPM
(`PS3BASE_WGPU_READBACK`). Les suspects connus y sont deja visibles : `mirror tex unit N SKIPPED
(texture null)` — les unites de texture sont nulles parce que `bind_texture` s'appuie sur des objets
Vulkan qui n'existent pas en mode headless.

### 5.50 Pourquoi l'image du miroir est noire : les textures n'existent pas sans Vulkan (mesure 2026-12-09)

La chaine d'affichage etant prouvee (5.49), le noir vient du **contenu**. Mesures croisees :

| execution | `mirror draw` | unites de texture | cible du miroir |
|---|---|---|---|
| console (D3D12, wgpu seul) | oui (x5) | — | **noir** (capture + readback) |
| Wine sans Vulkan (`PS3BASE_NO_VK=1`) | **0** | `SKIPPED (texture null, host pixels 0)` | noir |

Cause identifiee dans le code : `memory_texture()` **construit une `VkImage`** et l'upload qui remplit
`host_pixels` passe par ce chemin. Sans peripherique Vulkan — ce qui est le cas **par construction**
sur la console, ou il n'y a que D3D12 — l'image n'existe pas, `host_pixels` reste vide, et le miroir
n'a rien a lier. Le noir n'est donc pas un bug d'affichage : c'est un chemin de donnees qui suppose
Vulkan.

**Le travail a faire est precis** : rendre `memory_texture()` capable de produire `host_pixels`
**sans `VkImage`** — decoder dans le tampon d'accueil et retourner la texture, en sautant la creation
et la copie Vulkan. C'est du code de runtime, testable **hors console** : sous Wine, `PS3BASE_NO_VK=1`
+ `PS3BASE_WGPU_READBACK=60` ecrit un PPM, et `nonblack > 0 %` est la preuve cherchee.

C'est aussi une lecon generale pour le guide : **un chemin de rendu qui suppose Vulkan ne peut pas
servir de miroir sur Xbox**. Le miroir doit etre alimente par le decodeur, pas par les objets GPU d'un
autre API.

### 5.51 Les textures du miroir existent sans Vulkan (mesure 2026-12-09)

La correction annoncee en 5.50 est faite et **mesuree sur la console** : dans `memory_texture()`, la
creation de la `VkImage` est sautee quand il n'y a pas de peripherique Vulkan — l'objet `Texture`
existe quand meme, le decodeur le remplit, et le miroir a enfin de quoi lier.

| mesure | avant (0.1.9.8) | apres (0.2.0.0) |
|---|---|---|
| `mirror tex unit N SKIPPED` | 6 | 6 (d'autres unites) |
| `mirror tex unit N: <octets> WxH` | **0** | **4** |
| `mirror draw` | 5 | 3 |
| cible du miroir | noir | **noir** |

Ce qui est **acquis** : le decodeur alimente le miroir sans Vulkan, ce qui etait la condition de
principe pour la console (elle n'a que D3D12). Ce qui **reste** : les trois tirages ne peignent rien
de visible. Les suspects, dans l'ordre, sont dans le code du miroir et se verifient hors console :

1. la creation du **pipeline** wgpu (un shader SPIR-V refuse laisse les tirages sans effet) ;
2. les **donnees de sommets/indices** transmises au miroir (ring buffer, cf. `ring buffer exhausted`
   observe sous Wine) ;
3. le **viewport / rect** du tirage, qui peut placer la geometrie hors de la cible.

La premiere chose a faire au prochain tour n'est pas de recompiler : c'est de **compter** les echecs
de creation de pipeline et de bind group dans le journal du miroir, puis de lire le PPM sous Wine
quand un tirage plein ecran est force.

### 5.52 Le banc d'essai du miroir n'est pas atteignable, et c'est une information (mesure 2026-12-09)

Le runtime porte deja un `self_test()` qui dessine un **triangle plein ecran magenta** et lit la cible
en retour : c'est exactement l'outil qu'il faut pour distinguer « le pipeline du miroir ne peint
pas » de « le jeu ne fournit pas de geometrie ». Deux tentatives pour le declencher :

1. **depuis `present_frame()`** (au premier appel) : aucune ligne `self-test` sur la console, alors
   que la coquille recoit bien des images (`dx: read`) — donc `present_frame()` n'est pas appele sur
   ce chemin ;
2. **par un export dedie** (`ps3base_uwp_selftest`) : l'edition de liens echoue, `run_self_test`
   n'appartient pas a l'ensemble lie dans la DLL UWP (`undefined reference`).

Conclusion utile : **le miroir ne presente rien** — ni la coquille, ni le miroir ne passent par
`present_frame()`. Le `present` du miroir est donc un chemin mort sur la console, et le banc d'essai
doit etre branche ailleurs (dans `capture_frame_for_host()`, qui, lui, tourne a coup sur puisque les
images arrivent).

C'est aussi la reponse a « pourquoi la cible est noire malgre 3 tirages » : les tirages du miroir
peignent dans une cible qui n'est **jamais presentee**, et la coquille lit cette meme cible. Si le
contenu manque, c'est que les tirages eux-memes ne produisent rien — a verifier en comptant les
echecs de pipeline au moment du tirage, pas en presentant.

### 5.53 PREMIERE IMAGE DU RENDU A L'ECRAN (mesure 2026-12-09)

**L'ecran n'affiche plus une couleur de la coquille : il affiche une image produite par le moteur du
jeu.** Capture `0009-console-premiere-image-du-rendu.png` : plein ecran **vert**, 22 422 octets, avec
le processus vivant et, dans le journal du runtime, `mirror draw` x3.

Ce que le journal **exclut** : aucune ligne `self-test` (ni dans `gowa.log`, ni dans `stderr.log`),
donc ce n'est pas le triangle de verification du miroir. C'est bien la sortie du rendu.

Le trajet complet, desormais prouve de bout en bout sur la console :

```
tirages RSX -> miroir wgpu (textures decodees sans Vulkan, cf. 5.51)
           -> capture sur le thread du jeu (tampon + mutex)
           -> coquille -> texture dynamique D3D11 -> swapchain de composition
           -> ISwapChainPanelNative -> TV
```

**Ce qui reste, et c'est de la justesse, plus de la plomberie** :

- la couleur est un aplat vert, ce qui n'est ni l'ecran de licence ni le menu attendus. Un aplat
  uniforme sur toute la surface suggere soit un effacement, soit une texture unie appliquee au
  plein ecran ; et l'echange R/B de la copie D3D11 doit etre verifie plutot que suppose ;
- les 3 tirages du miroir contre ~41 images/s du jeu disent que la majorite des tirages ne passe
  pas encore le filtre du miroir (textures nulles, pipeline, viewport) : le chiffre a suivre est le
  rapport entre tirages RSX et tirages du miroir.

Pour un portage, c'est le point de bascule : **l'application affiche ce que le jeu dessine**, et tout
ce qui suit est du reglage de rendu, mesurable image par image.

### 5.54 Le miroir peint bien : le banc d'essai couvre 100 % de la cible (mesure 2026-12-09)

En branchant le banc d'essai dans `capture_frame_for_host()` (le seul chemin qui tourne a coup sur),
la mesure tombe, sous Wine :

```
wgpu: self-test readback nonblack 921600/921600
```

C'est-a-dire : le pipeline du miroir se cree, le tirage plein ecran s'execute et **couvre la totalite
de la cible** (1280x720 = 921 600 pixels). Le rendu du miroir n'est donc **pas** en cause, et les
« 3 tirages » observes sur la console ne sont pas un echec de pipeline : c'est le **nombre de tirages
que le jeu demande** avant l'ecran de licence.

Reste la couleur : la console affiche un **aplat vert**, alors que le banc d'essai peint un triangle
magenta. Deux hypotheses, et une mesure pour trancher :

1. l'image du jeu est reellement verte a ce stade (effacement, ou texture unie) ;
2. l'ordre des canaux est faux quelque part sur le chemin, et le vert est un magenta
   mal interprete.

**La mesure a faire** : faire ecrire au banc d'essai son propre PPM (il lit deja la cible), puis
comparer pixel par pixel le PPM (cote runtime) et la capture (cote console). Si le PPM dit magenta et
la capture dit vert, c'est l'echange de canaux de la copie D3D11 qu'il faut corriger ; si les deux
disent vert, c'est le rendu du jeu.

C'est la bonne facon de travailler a partir d'ici : **une image de reference par etape**, du runtime
jusqu'a l'ecran, et une comparaison a chaque saut.

### 5.53 CORRIGE -- le plein ecran vert etait le banc d'essai, pas le jeu (mesure 2026-12-10)

**Je me suis trompe, et la correction est plus instructive que l'erreur.** J'ai annonce en 5.53 une
« premiere image du rendu » a partir d'un plein ecran vert. C'etait faux : le banc d'essai du miroir
(`self_test()`) peint **vert par conception** (`vec4f(0.0, 1.0, 0.0, 1.0)`), et son message
pretendait « magenta » — un commentaire menteur que personne ne relit.

La verification qui tranche, et qui aurait du etre faite **avant** d'annoncer quoi que ce soit :
desactiver le banc d'essai et regarder de nouveau. Mesure (0.2.0.3, banc d'essai sous
`PS3BASE_WGPU_SELFTEST`) : captures a 30 s et 42 s = **19 756 octets, noir**, exactement comme avant.

Donc, etat reel :

| maillon | etat |
|---|---|
| pipeline du miroir + tirage plein ecran | **prouve** (`self-test readback nonblack 921600/921600`) |
| chaine image -> TV | **prouve** (le vert du banc d'essai est arrive a l'ecran) |
| image **du jeu** a l'ecran | **toujours pas** : la cible du miroir reste noire |

Deux lecons a garder :

1. **un banc d'essai doit etre identifiable** — couleur improbable *et* trace dans le journal qu'on
   lit vraiment. Ici le vert du banc ressemblait a une image de jeu, et le message disait « magenta »,
   donc aucune des deux sources ne permettait de trancher ;
2. **desactiver le banc est la premiere verification** avant d'attribuer une image au jeu. Une
   couleur qui apparait quand on ajoute un test, et qui disparait quand on l'enleve, etait le test.

La capture `0009-console-premiere-image-du-rendu.png` est renommee pour dire ce qu'elle montre
vraiment : le triangle du banc d'essai, vert.

### 5.55 Deux causes du noir eliminees : bind groups repares, ring x8 (mesure 2026-12-10)

**Cause 1 — mes bind groups sautaient tous les tirages du jeu.** La garde ajoutee en 5.42 (`return;`
des qu'une entree est nulle) faisait exactement ce qu'il ne fallait pas : le banc d'essai, qui
n'utilise aucun bind group, peignait 100 % de la cible, pendant que **chaque tirage du jeu etait
silencieusement abandonne**. Les entrees nulles sont desormais **reparees** avec les substituts
existants (substitut de texture pour les liaisons < 64, substitut de sampler au-dela) et le journal le
dit : `bind group: 4 null entries repaired with dummies`.

**Cause 2 — le ring buffer debordait a chaque image.** `ring buffer exhausted in one frame`
apparaissait **23 657 fois** dans le journal de la console. Un seul decodage de texture 1280x720 pese
~3,7 Mo, le jeu en envoie plusieurs par image, et l'anneau de 8 Mo etait plein des les premieres
allocations : **les donnees de sommets et d'index n'etaient meme plus ecrites**, et le tirage portait
sur des donnees perimees. Porte a **64 Mo par image** (2 creneaux, 128 Mo au total) : le message
disparait completement (0 occurrence).

| mesure | avant | apres |
|---|---|---|
| `ring buffer exhausted in one frame` | 23 657 | **0** |
| `bind group: N null entries repaired` | (tirages sautes) | 4 reparees, tirages executes |
| cible du miroir | noire | **noire** |

Il reste donc une troisieme cause, et le journal la circonscrit : **3 tirages** seulement avant
l'ecran de licence, et une cible noire. Les pistes, dans l'ordre : les 3 tirages couvrent une surface
minuscule ou nulle (rect/viewport), ou l'ecran de licence est reellement noir a cet instant et c'est
**plus tard** qu'il faut regarder (le jeu dessine `mirror draw #400` vers 14 s).

La prochaine mesure ne demande aucune recompilation : **capter plus tard** (30 s, 45 s, 60 s) et
comparer la taille des captures a celle du noir uniforme (19 756 octets). Une taille differente = du
contenu.

### 5.56 Une seule image est publiee, et c'est le verrou (mesure 2026-12-10)

La capture a 30, 45, 60 et 75 s donnait **toujours 19 756 octets** (noir uniforme) : le noir n'est
pas un probleme de rendu, c'est une image **figee**. La mesure qui le prouve tient en une ligne de
journal cote runtime :

```
wgpu: frame published #1 1280x720      <-- et rien d'autre, meme apres 50 s
```

Une seule image est publiee vers la coquille, a 0,36 s. Tout ce que la TV a montre ensuite est cette
image-la. Les causes essayees, et ce qu'elles ont donne :

| tentative | resultat |
|---|---|
| capture sur le thread du jeu (au lieu d'un thread dedie) | toujours 1 publication |
| attente de `MapAsync` bornee a 50 polls + 1 ms (au lieu de 2000 polls serres) | toujours 1 publication |
| `g_enabled = (g.device != VK_NULL_HANDLE)` dans l'initialisation du presentateur | toujours 1 publication |

Autrement dit : `presenter::flip` n'entre qu'**une fois** dans la branche `!g_enabled`, celle qui
appelle la capture. La prochaine mesure doit le dire sans detour : **journaliser `g_enabled` a chaque
`flip`** (les cinq premiers appels) avec le numero d'image. Si le drapeau passe a vrai apres le
premier, il faut trouver qui l'ecrit ; si la branche est bien prise mais que la capture ne publie
pas, c'est `read_frame` qui echoue (et il faut journaliser son code de retour).

C'est la bonne facon d'attaquer : **une seule ligne de journal bien placee** vaut mieux que trois
hypotheses. Les trois essais ci-dessus ont coute trois versions sans rien changer, faute d'avoir
mesure l'etat du drapeau avant de le corriger.

### 5.57 Le blocage n'est pas l'affichage : le jeu ne rend plus du tout (mesure 2026-12-10)

Apres avoir elimine le ring, les bind groups, le presentateur et la journalisation par tirage, la
mesure est sans ambiguite — et elle deplace le probleme :

| mesure (90-120 s de fonctionnement) | valeur |
|---|---|
| `frame: flip` | **1** (a 0,33 s, `nonblack 0/921600`, soit 0 %) |
| `mirror draw` | **0 a 3** selon la version |
| `frame published` | **1** |
| lignes de journal | 1 661 (sans la journalisation par tirage) |

Le guest **flippe une seule fois et ne dessine presque pas**. Ce n'est donc pas un probleme de
coquille, de swapchain ni de copie : c'est le **jeu qui ne rend pas** sur la console. Pendant ce
temps il travaille — le journal montre le chargement qui continue (`PS3DataMain.obb` ouvert en
boucle, `sys_memory_allocate` a 23-24 s) et un `StreamThread` bloque dans le syscall 141 avec 14 720
appels.

Trois pistes ecartees par la mesure, dans l'ordre ou elles ont ete essayees :

1. la journalisation par tirage (119 000 lignes en 35 s) — desactivee : le journal tombe a 1 661
   lignes, **toujours 1 flip** ;
2. le `present` du miroir (`present_frame` jamais appele) — sans effet ;
3. le retour anticipe `if (id >= 8) return;` dans `flip()` — retire, sans effet.

**Le point de comparaison le plus utile** : lors d'essais precedents (tour ~30), la console a tourne a
~41 img/s. Quelque chose a donc **regresse** depuis, et la liste des changements est connue :
plomberie du panneau (`set_panel`), initialisation wgpu depuis le thread du jeu, capture d'image dans
`flip`, et les variables d'environnement ajoutees dans l'entree UWP. La prochaine session doit
**bisecter** ces changements plutot que d'en ajouter : repartir de la version qui rendait, puis
reintroduire une modification a la fois, en verifiant `frame: flip` a chaque pas.

C'est aussi une lecon de methode pour le guide : quand une regression est entouree de changements
connus, **la bissection est plus rapide que le diagnostic**, et le compteur a suivre doit etre affiche
en une ligne (`frame: flip N`).

### 5.58 `GOWA_PLACE=off` force, et le symptome qui reste : 0k/s de tirages (mesure 2026-12-10)

L'hypothese de l'epinglage perdu etait la bonne piste a verifier en premier, et elle est
desormais **hors de cause, proprement** :

- l'entree UWP force `GOWA_PLACE=off` **sans condition** (l'ancienne version ne le posait que si la
  variable etait absente, donc une valeur heritee pouvait gagner) et journalise la valeur effective :
  `runtime: GOWA_PLACE forced off (effective off)` ;
- le journal confirme `settings: environment overrides settings.ini: GOWA_PLACE` ;
- **et le symptome ne change pas** : `draw ... (0k/s)`, `flip ... (0k/s)`, une seule image.

La ligne qui reste a comprendre est celle-ci, repetee toutes les 5 s :

```
rsx: fifo 5s packets: draw 6.7% (0k/s) flip 4.6% (0k/s) clear 0.2% (0k/s)
                      bulk 0.0% (1k/s) other 0.1% (16k/s)
```

Le FIFO consomme **16 000 paquets par seconde de type `other`** et presque aucun tirage : le guest
n'est pas affame par l'ordonnancement, il **tourne en rond dans des paquets qui ne dessinent pas**.
C'est coherent avec le `StreamThread` bloque dans le syscall 141 (14 720 appels) : le jeu attend
quelque chose que nous ne lui donnons pas.

**Le prochain pas n'est plus une question de portage Xbox** : il faut regarder *quels* paquets ces
16k/s sont (l'outil de vidage du FIFO existe deja dans le runtime), puis identifier le syscall ou
l'evenement que le jeu attend. Tout cela se fait **hors console**, sous Wine, a condition de
reproduire l'attente — et c'est la qu'il faut commencer : le meme symptome sous Wine, avec le meme
compteur.

### 5.59 Le FIFO trace : ce que le guest envoie quand il ne dessine pas (mesure 2026-12-10)

`GOWA_RSX_TRACE=1` journalise chaque commande du FIFO. Sur 25 s sous Wine (977 818 lignes),
l'histogramme des methodes est sans ambiguite :

| commande | occurrences | methode |
|---|---|---|
| `0x00141efc` | 11 217 | **0x1EFC = `TRANSFORM_CONSTANT_LOAD`** |
| `0x00041808` | 5 116 | 0x1808 |
| `0x00200a20` | 4 318 | paquet **CALL** vers 0x0A20 |
| `0x00040064` | 3 496 | 0x0064 |
| `0x00041680` | 3 433 | 0x1680 |
| `0x00041ff0` | 2 983 | 0x1FF0 |

Deux consequences utiles :

1. le flux n'est pas vide et n'est pas bloque : le guest **travaille** (chargements de constantes de
   transformation, appels de sous-programmes FIFO), mais il ne produit presque aucun paquet de
   tirage ;
2. `0x1EFC` est, dans CE runtime, `TRANSFORM_CONSTANT_LOAD` (et non le `WAIT_FOR_IDLE` de NV4097)
   — c'est donc bien du travail, pas une attente sur le GPU. Le blocage est **en amont du FIFO**, dans
   le PPU : le jeu boucle dans son propre code d'initialisation et attend un evenement (le
   `StreamThread` bloque dans le syscall 141, 14 720 appels).

**Le prochain pas est donc cote PPU/syscalls, pas cote rendu** : identifier ce que le syscall 141
attend (l'histogramme des syscalls du journal le nomme) et comparer avec ce que le runtime livre.
C'est exactement le genre de blocage que le guide doit lister : « le jeu charge, le FIFO recoit du
travail, mais aucun tirage — regarder le thread bloque et son syscall, pas le renderer ».

### 5.60 Le syscall 141 est `sys_timer_usleep`, et le thread qui l'appelle est en attente (mesure 2026-12-10)

`LV2_SYSCALL(141, sys_timer_usleep)` (`runtime/src/lv2/process.cpp:127`). Le journal de la console
montre `StreamThread` bloque dans **141** avec **14 720 appels** en ~17 s, soit ~866 appels/s —
c'est-a-dire une boucle de sommeil de ~30 ms : exactement le motif deja documente dans `rsx.cpp`
(« `sys_timer_usleep(30); if (target != [obj+8]) goto ...` »), ou le jeu attend qu'un **compteur**
bouge.

Ce que cela signifie pour le diagnostic, apres la trace du FIFO (5.59) :

- le FIFO recoit du travail et ne bloque pas ;
- le thread de vblank tourne ;
- mais un thread **guest** tourne en rond dans un sommeil de 30 ms en attendant une valeur.

**Le prochain pas est une instrumentation, pas une correction** : journaliser, dans `sys_timer_usleep`
quand l'appelant est ce motif, l'adresse lue (`[obj+8]`) et la valeur attendue, puis identifier qui
doit l'ecrire. C'est la meme methode qui a debloque le premier « 41 img/s » : trouver le compteur
que le guest attend et s'assurer qu'il avance.

La lecon rejoint celles des tours precedents : **quand un jeu ne dessine pas mais consomme du FIFO,
le coupable est presque toujours une attente de synchronisation cote guest**, et le syscall du thread
bloque la nomme.

### 5.61 Les adresses de retour des attentes (`sys_timer_usleep`) (mesure 2026-12-10)

Une sonde dans `sys_timer_usleep` journalise, un appel sur 500, **l'adresse de retour** de
l'appelant : c'est l'ancre la plus utile pour savoir qui attend, sans lire la memoire du guest a
l'aveugle.

Sous Wine (40 s, 571 echantillons) :

| `lr` | echantillons |
|---|---|
| `0x00057268` | 308 |
| `0x000103c8` | 143 |
| `0x0001a044` | 73 |
| `0x006297b0` | 18 |
| **`0x002e0ae8`** | 10 |
| `0x000cfdbc` | 7 |

**`0x002e0ae8` est exactement le `lr` du `StreamThread` bloque sur la console** (releve au tour
precedent). Sous Wine, c'est un appelant mineur — le jeu y progresse donc plus loin qu'sur la
console, ce qui est une information precieuse : **le blocage de la console n'est pas reproductible
tel quel sous Wine**, et la comparaison des deux listes est le meilleur point de depart.

Le prochain travail, arme de ces adresses :

1. cartographier `0x2e0ae8` (dans quel module, quel symbole de la table de recompilation) ;
2. regarder ce que le code a cet endroit attend (une valeur lue dans un objet RSX, cf. 5.59-5.60) ;
3. verifier si cette attente est **la meme** que celle qui bloque la console, et quelle fonction du
   runtime doit ecrire la valeur. Les outils existent : `addr2line` sur le binaire, la table des
   fonctions recompil bes, et la sonde deja en place.

### 5.62 Le code du guest qui attend est une BOUCLE DE NOUVELLE TENTATIVE (mesure 2026-12-10)

L'adresse relevee sur la console (`StreamThread`, `lr 0x2e0ae8`) a ete cartographiee dans le code
recompilé : elle tombe dans `f_002e0a3c` (`out-gta/ppu/gta_028.cpp`), et le site d'appel est celui-ci :

```cpp
ctx.gpr[3] = 0 + 5;
{ ... ctx.gpr[3] = r; }                       // r = ~attempt + 5 + 1
ctx.gpr[3] = int64_t(ctx.gpr[3]) * 1000;       // (5 - attempt) * 1000
ctx.lr = 0x2e0ae8; f_0001a6f4(ctx, base);      // <- sys_timer_usleep
```

Autrement dit : ce n'est **pas** une attente d'image. C'est une **boucle de nouvelle tentative avec
temporisation** — `sleep((5 - attempt) * 1000 µs)` — c'est-a-dire un code qui reessaie une operation
qui ne reussit pas, en attendant de plus en plus longtemps.

Ce que cela change pour le diagnostic :

- inutile de chercher un compteur d'images ou un vblank : le guest attend qu'**une operation
  reussisse** ;
- la question devient : *quelle* operation, et pourquoi le runtime la refuse ? Le test qui precede le
  sommeil lit `[r31+25]` (un octet d'etat) et `[r31+8]` (un champ) ; c'est ce couple qu'il faut
  identifier, et la fonction appelee juste avant (`f_002bc0f8`, `f_0001aee4`, `f_002e0554`) qui
  devrait faire passer cet octet a 1 ;
- le meme schema explique pourquoi le jeu ne dessine pas : il est **coince dans cette boucle avant
  d'arriver au rendu**, pas dans le rendu.

**Prochain travail, tres concret** : lire `f_002e0a3c` en entier pour nommer l'operation tentee, puis
verifier dans le runtime pourquoi elle echoue (le journal du runtime devrait contenir l'erreur
correspondante — chercher, autour du meme instant, un `ENOENT`, un `EAGAIN` ou un refus de syscall).

### 5.63 La boucle de nouvelle tentative appelle une METHODE VIRTUELLE (mesure 2026-12-10)

Lecture de `f_002e0a3c` (`out-gta/ppu/gta_028.cpp`, corps a partir de `L_2e0a3c`) : la boucle fait,
dans cet ordre,

```
0x2e0ab0  appel INDIRECT (vtable : [objet+16] -> +0 -> +8 -> +4)   <-- l'operation tentee
0x2e0abc  f_0001af10                                              <-- trampoline de syscall
0x2e0ac4  f_002bc0f8                                              <-- etat / compteur
0x2e0ac8  if (cr4/0) goto L_2e0aec      // reussi -> on sort de la boucle
0x2e0ae8  f_0001a6f4((5 - attempt) * 1000 us)   // echoue -> on dort et on reessaie
```

C'est donc : **appeler une methode virtuelle jusqu'a ce qu'elle reussisse**, avec une temporisation
croissante. Le `StreamThread` de la console est dans ce schema ; le jeu n'atteint pas le rendu parce
que cette methode n'aboutit pas.

Ce que cela implique pour la suite : l'operation est **dans le jeu**, derriere un pointeur de
fonction. Pour la nommer sans deviner, deux moyens :

1. journaliser l'adresse de la cible de l'appel indirect (`ctx.ctr` a 0x2e0ab0) : elle donne
   directement la fonction du jeu appelee en boucle ;
2. comparer le retour de `f_0001af10` (trampoline de syscall) entre Wine et la console : sous Wine la
   boucle aboutit, donc le syscall y renvoie autre chose.

La premiere est un `LOG_INFO` d'une ligne dans le code recompilé — la meme methode que la sonde `lr`,
et c'est ce qu'il faut faire au prochain tour.

### 5.64 Sonde de l'appel indirect : posee, muette (mesure 2026-12-10)

La sonde annoncee en 5.63 a ete posee dans le code recompilé, a l'endroit exact de l'appel indirect :

```cpp
// out-gta/ppu/gta_028.cpp, ligne de `ctx.lr = 0x2e0ab0; ppu::call_indirect(...)`
{ static std::atomic<uint32_t> nctr{0};
  if ((nctr.fetch_add(1) % 500) == 0)
      fprintf(stderr, "ctr probe: indirect -> 0x%08x\n", uint32_t(ctx.ctr)); }
```

Deux versions installees et lancees (0.2.1.4 avec `printf`, 0.2.1.5 avec `fprintf(stderr, ...)`), et
**aucune ligne `ctr probe`** dans `stderr.log` ni dans `gowa.log`.

Deux hypotheses, a trancher au prochain tour avant de recompiler quoi que ce soit :

1. **le chemin n'est pas atteint sur la console** — le `lr 0x2e0ae8` releve au tour 70 venait d'un
   releve de `sys_timer_usleep` : il prouve que l'appel a `0x2e0ae8` a eu lieu une fois, pas que la
   boucle repasse par `0x2e0ab0` pendant les 40 s observees ;
2. **la sortie standard de ce chemin n'est pas capturee** — le runtime redirige son `stderr` a son
   propre demarrage ; un `fprintf` depuis le code recompilé devrait y arriver, mais c'est a verifier
   en ecrivant dans un fichier explicite (`PS3BASE_LOG_FILE`) plutot que sur `stderr`.

**Le prochain pas le plus sur** : ecrire la sonde dans le **fichier de journal** du runtime (la
fonction de log y est deja), pas sur `stderr`. Une sonde muette n'apprend rien, et deux versions ont
deja ete depensees dessus.

### 5.65 Le compteur qui mentait : « flip = 1 » n'etait pas le jeu (mesure 2026-12-09)

Le tour precedent concluait « le jeu ne rend plus du tout » a partir de `frame: flip 1`. Le journal
complet de la meme version dit le contraire :

```
I   0.394303 frame: flip 0 1280x720 nonblack 0/921600 (0.00%)
I   3.421246 rsx: flip 61 (buffer 0) worst 1015.3 ms, >50ms 2, >100ms 2
I   9.429785 rsx: flip 241 (buffer 0) worst 39.1 ms, >50ms 0, >100ms 0
I  15.453967 rsx: flip 421 (buffer 0) worst 48.4 ms, >50ms 0, >100ms 0
```

`rsx: flip` compte les images du **guest** ; `frame: flip` compte les images **remises a l'hote**.
Le jeu a donc rendu 421 images en 15,45 s (~27 img/s) et s'est arrete net entre 15,45 et 17,45 s.

Deuxieme correction du meme releve : la boucle de `StreamThread` (`lr 0x2e0ae8`) est visible des
**3,25 s**, pendant que le jeu rend a 30 img/s. Elle est chronique, pas la cause du blocage : la piste
des sections 5.60 a 5.64 perd son statut de coupable principal.

**Lecon** : avant de conclure d'un compteur, verifier de quoi il compte. Un compteur de l'hote et un
compteur du guest peuvent differer d'un facteur 400 sans que rien ne soit faux ailleurs.

### 5.66 Identifier le thread qui meurt, et le module du crash (mesure 2026-12-09)

Le journal porte, par ligne, l'identifiant du thread hote. Les compter suffit a trouver le mort :

| tid hote | lignes | de | a | canaux |
|---|---|---|---|---|
| **6508** | 220 | 0,34 s | **17,22 s** | `rsx` 92, `status` 37, `wgpu` 19 |
| 2664 | 554 | 0,52 s | 275,92 s | `lv2` |
| 7048 | 538 | 2,23 s | 276,13 s | `lv2`, `cellAudio` |

Un seul cesse d'ecrire : celui qui a demarre par `null RSX FIFO thread started`. Le rapport de crash
disait pourtant `thread host 0x0` (`guest::current()` est nul sur un thread natif) et `at ... (?)`
pour l'instruction fautive. Deux ajouts dans `crash.cpp` ont rendu le reste exploitable :

1. `current_thread_name()` au lieu de la chaine `"host"` : le thread s'appelle `RSX FIFO` ;
2. `module_of(addr)` par le **PEB** (`GetModuleHandleEx` + `GetModuleFileNameW`), parce que
   `SymInitialize(..., TRUE)` n'enregistre que les modules charges a l'instant de l'appel : une DLL
   chargee paresseusement repond `?` pour toujours.

Resultat, avec la pile complete et l'instruction fautive :

```
crash: exception 0xc0000005 at ... [ps3base.exe+0x8fb80] fault 0x... thread RSX FIFO 0x36c
  #0 ps3base.exe+0x8fb80   #1 +0x92833   #2 +0x67a11   #3 +0x69fa1   #4 +0x162a09
```

`gdb -batch -ex "info symbol 0x14008fb80"` nomme `gpu::wgpu::bind_for(DrawInputs const&)`, puis le
desassemblage montre la boucle : `movzbl 0x0(%r13,%rcx,1)` avec `add $0x61,%rcx` et
`imul $0x100000001b3` -- un **hachage FNV echantillonne tous les 97 octets**.

**Lecon** : sur un binaire sans symboles (la console), le nom du module et l'offset valent la pile
entiere. `addr2line` rend `??` faute de DWARF, mais `gdb -ex "info symbol"` sur un build local de la
meme source nomme la fonction, et le desassemblage nomme l'operation.

### 5.67 Le hachage lisait hors du tampon decode (mesure 2026-12-09)

`upload_texture()` hachait `width * height * bytes_per_texel` octets a partir du tampon decode, sans
borne. Pour un format **en blocs** (BC1/BC3 : 8 ou 16 octets par bloc de 4x4 texels) ce produit vaut
**16 fois** la taille reelle. La borne ajoutee le dit elle-meme quand elle mord :

```
W wgpu: unit 0: format 133 1024x1024 declares 8388608 bytes but the decode wrote 699056; reads clamped
W wgpu: unit 0: format 137 1024x512  declares 8388608 bytes but the decode wrote 699040; reads clamped
```

699 056 octets = la somme des niveaux d'une BC1 1024x1024 (524 288 + 131 072 + ...), pas 8 Mio.
Le hachage sortait donc du tampon et tombait sur des pages non validees du guest : acces violant,
thread de rendu mort, jeu en attente pour toujours.

Mesures apres la borne (lectures limitees a `Texture::bytes`, la longueur que le decode a vraiment
ecrite) : sous Wine **0 crash, 2641 images en 58,5 s** ; sur la console **0 crash, 1441+ images**.

**Lecon** : la taille declaree d'une texture n'est pas la taille de son tampon. Des qu'un format est
en blocs, tout `largeur x hauteur x octets_par_texel` est faux d'un facteur 16 -- et un hachage
echantillonne suffit a le prouver en sortant du tampon.

### 5.68 La frontiere de trame et la capture a la demande (mesure 2026-12-09)

Deux pieges distincts, mesures l'un apres l'autre, dans le meme essai de chaine d'affichage.

**1. Le ring ne tournait pas.** `ring_alloc()` change de place quand `frame_serial()` change, et ce
serial n'avance que dans `end_frame()` -- le present **Vulkan**. Une console ne l'atteint jamais :
`ring buffer exhausted in one frame` **22 915 fois** en un essai, tirages sautes, cible noire.
`gpu::end_frame_host()` fait la frontiere (serial + `rsx::frame_complete(false)`) depuis
`present_frame()` ; mesure : **0 epuisement**.

**2. La coquille ne recevait qu'une image.** `gpu::rsx::present()` rend vrai des que le peripherique
wgpu existe, donc `gpu::flip()` -- l'autre appelant de `capture_frame_for_host()` -- ne tournait
qu'une fois, avant le premier tirage. Le journal de la coquille le dit sans ambiguite :

```
dx: read 10020   dx: presented 10020 frames 1280x720
```

10 020 lectures de **la meme image noire**. La capture se fait desormais sur demande de l'hote :
`ps3base_uwp_read_frame` pose un drapeau, `present_frame()` lit une image et la publie quand il est
pose. Mesure : **1 621 images publiees en 59 s** ; cout : 26,6 img/s au lieu de ~40 (une lecture de
3,7 Mo par trame publiee).

**3. wgpu tuait le processus.** Un tirage enregistre sans groupe de liaison fait paniquer Rust au
submit (`expects a BindGroup to be set at index 0`) et le processus disparait **sans rapport de crash**
dans notre journal : `bind_for()` rendait `void`, `draw()` continuait. Il rend maintenant un booleen,
et un tirage qui ne peut pas etre lie est saute. `stderr.log` repasse a vide.

**Lecon** : un present qui « reussit » et un chemin de trame sont deux choses differentes. Le
compteur a suivre est celui des images **remises a l'hote** (`frame published`), pas celui des
presentations.

### 5.69 Noir a la source : compter les pixels remis a l'hote (mesure 2026-12-09)

Quand la TV est noire, quatre etages peuvent etre coupables : la cible du miroir, la lecture, la
copie de la coquille, le present DXGI. Une seule mesure separe la chaine en deux -- compter les
pixels non noirs du tampon juste avant de le remettre a l'hote :

```
host frame 1470: 0/921600 nonblack
host frame 1620: 0/921600 nonblack
```

Le noir est **en amont** de la coquille. Le meme build sous Wine, avec `PS3BASE_WGPU_DUMP`, donne :

| instant | pixels non noirs | phase |
|---|---|---|
| 6,5 s / 11,5 s / 16,5 s | 37 242 / 36 737 / 36 398 | film d'introduction |
| 19,7 s et au-dela | **0** | apres le film |

Le miroir *peut* donc peindre (le banc d'essai l'a deja prouve : 921 600/921 600), et le noir qui
commence exactement a la fin du film se retrouve dans les deux environnements : apres le film, le
guest ne tire presque plus (**0,15 tirage par trame** sur console contre ~18 sous Wine). Le noir
n'est pas un defaut d'affichage, c'est un jeu qui ne dessine plus -- ce qui reste a instruire.

**Lecon** : pour un ecran noir, une seule question d'abord : les pixels remis a l'hote sont-ils
noirs ? Tant qu'elle n'est pas tranchee, quatre pistes se disputent le meme symptome.

### 5.70 Le differentiel Linux / Windows comme methode (mesure 2026-12-09)

Quand une version Windows (ou console) n'avance pas alors que la version Linux du meme port le
fait, la tentation est de chercher a l'aveugle dans la couche plateforme. Une mesure bat cette
tentation : construire **la meme source pour les deux hotes**, lancer les deux avec **la meme
sonde**, et comparer les journaux. La premiere difference est la cause ; l'absence de difference
est aussi une information, et elle deplace le probleme.

Le prealable a coute quatre corrections, et c'est la lecon la plus utile : **une branche Windows
peut casser silencieusement la reference Linux**, puisque rien ne la reconstruit.

| defaut | symptome a la compilation | correction |
|---|---|---|
| `gpu/ring.cpp` : `<windows.h>` + `VirtualAlloc` sans garde | `fatal error: windows.h` | `mmap` sous POSIX |
| `gpu/vk_nop.cpp` : no-ops d'extensions Win32 (fullscreen-exclusive, winrt, *win32handle) | `was not declared in this scope` | filtre du generateur etendu, fichier regenere |
| `gpu/wgpu_backend.cpp` : `Sleep(2)` | `Sleep was not declared` | `host::sleep_ms(2)` |
| `gpu/wgpu_backend_stub.cpp` : API incomplete | `undefined reference to gpu::wgpu::device_ready()` | tous les points d'entree repondent "non" |

Puis la mesure, sur le meme binaire de reference (`build-linux`, Vulkan) et le meme build Windows
sous Wine, avec `PS3BASE_MIRROR_PROBE=1` (les entrees de tirage, journalisees des deux cotes) :

```
LINUX  mirrorprobe: vk #500  nv 4 idx 4 vtx 0.000 0.000 1.000 1.000 | 1280.000 0.000 1.000 1.000 | u0 0.002 -0.000 ...
WINE   mirrorprobe: vk #500  nv 4 idx 4 vtx 0.000 0.000 1.000 1.000 | 1280.000 0.000 1.000 1.000 | u0 0.002 -0.000 ...
```

**Resultat** : les entrees sont identiques -- le jeu fait le meme travail dans les deux
environnements. La difference n'est donc pas la plateforme mais le **rendu** :

| | Linux + Vulkan | Windows/Wine + miroir wgpu |
|---|---|---|
| tirages | 15 052 en 60 s | 11 554 en 60 s |
| images par seconde | ~50 | ~44 |
| surface de rendu | **908 000 / 921 600 non noirs** | **0 / 921 600** |
| viewport / scissor | 0,0,1280,720 | 0,0,1280,720 (mesure) |
| pipelines | crees | crees, 0 erreur de validation |
| banc d'essai du miroir | -- | 921 600/921 600 (le chemin pipeline+capture marche) |
| profondeur toujours acceptee | -- | toujours noir |

Ce que cela elimine, mesure par mesure : ce n'est ni le jeu, ni l'ordonnancement, ni le viewport,
ni la creation de pipeline, ni la capture, ni le test de profondeur. Reste le **dessin lui-meme**
dans le backend wgpu (donnees de sommets ou sortie du nuanceur), et c'est la prochaine piste.

**Lecon** : avant de bissecter une couche plateforme, faire tourner la reference et l'accuse avec
la meme sonde. Une journee de bissection peut se terminer sur "les entrees sont identiques, le
defaut est ailleurs" -- et c'est une reponse.

### 5.71 Le noir du miroir wgpu : la geometrie est bonne, les interpolations sont nulles (mesure 2026-12-09)

Suite du differentiel de 5.70. Le miroir enregistre des milliers de tirages, sans erreur de
validation, viewport correct, pipelines crees, et la cible reste noire. La chaine d'elimination,
une mesure par essai :

| essai | ce que cela teste | resultat |
|---|---|---|
| `PS3BASE_WGPU_DEPTH_ALWAYS=1` | le test de profondeur rejette-t-il tout ? | noir |
| `PS3BASE_WGPU_CULL_NONE=1` | le retournement Y inverse-t-il l'orientation ? | noir |
| `PS3BASE_WGPU_DUMMY_UNITS=0xFFFF` | les textures de la scene sont-elles noires ? | noir |
| fragment de debogage **magenta** (`PS3BASE_WGPU_TRIVIAL_FS`) | la geometrie couvre-t-elle des pixels ? | **485 179 / 921 600 (52 %)** |
| `GOWA_FP_DEBUG=1` (sortie magenta **du nuanceur du jeu**) | le nuanceur du jeu tourne-t-il ? | **485 179** |
| `GOWA_FP_DEBUG=2` (sortie `c0.rgb`, alpha force a 1) | la couleur calculee est-elle noire ? | **0** |
| `GOWA_FP_DEBUG=4/8/16` (couleur de sommet, coordonnee de texture, constante) | laquelle des entrees est nulle ? | **0, 0, 0** |

Conclusion mesuree : la geometrie est a l'ecran (52 % de la cible), le nuanceur de fragment
s'execute et ecrit, mais **toutes ses entrees interpollees valent zero** -- couleur de sommet,
coordonnee de texture et constante litterale comprises. Le defaut est donc dans le transport des
interpolations entre l'etage vertex et l'etage fragment cote wgpu, pas dans les donnees du jeu
(5.70) ni dans la geometrie.

Deux pieges de mesure corrobores au passage :

1. la texture substitut 1x1 s'appelait `white` et valait `{0,0,0,0}` : transparente noire, alors
   que son commentaire annoncait du magenta. Tout tirage dont une unite n'est pas liee peignait
   donc du noir, et l'essai "toutes les unites en substitut" ne distinguait rien. Corrige.
2. le fragment de debogage qui echantillonnait la texture repondait "la geometrie couvre-t-elle
   quelque chose ?" avec la couleur de la texture : une texture noire et une scene hors ecran
   donnent le meme zero. Un fragment a **couleur constante** est la seule forme utilisable.

**Lecon** : pour un ecran noir, forcer la sortie du nuanceur par etages (constant, puis chaque
entree) repond a la question en trois essais au lieu de vingt hypotheses. `GOWA_FP_DEBUG` et
`PS3BASE_WGPU_TRIVIAL_FS` existaient deja ; il manquait les modes qui montrent les entrees.

### 5.72 Le lien entre etages est bon ; l'etage vertex sort des registres nuls (mesure 2026-12-09)

Deux essais croises repondent a la question laissee ouverte par 5.71.

**1. Le transport vertex -> fragment fonctionne.** `GOWA_VP_DEBUG=1` force le vertex program
a ecrire une couleur constante dans `out_col0` ; `GOWA_FP_DEBUG=4` fait afficher `in_col0` par
le fragment. La constante apparait : **485 179 / 921 600 pixels**. Les interpolations passent
donc bien d'un etage a l'autre.

**2. Le registre de sortie est nul, et c'est legitime.** Le registre mesure au tirage :

```
wgpu: drawprobe #0 omask 0x4000 two_side 0 branch 0x0 vp 0.0 0.0 1280.0 720.0 sc 0 0 1280 720 ...
```

`OUTPUT_MASK = 0x4000` met **uniquement le bit 14** (coordonnee de texture, `out_tex0 = o[7]`).
Il n'y a donc pas de couleur de sommet a lire -- le fragment tire sa couleur de la texture, ce
qui est le comportement attendu de ce programme. Le mode 4 (couleur de sommet) etait noir parce
que la couleur n'existe pas dans ce tirage, pas parce qu'elle etait perdue.

Ce qui reste nul et n'est pas explique : `in_tex0.xy` (mode 8) et `fc[0].rgb` (mode 16). Les deux
prochains essais sont donc :

1. faire afficher au fragment la **texture echantillonnee** elle-meme (`texture(tex0,
   in_tex0.xy)`) : si elle sort noire avec des substituts magenta, c'est la liaison des
   textures ; si elle sort magenta, c'est la constante qui annule le produit ;
2. journaliser `uniform_size[2]` (les litteraux `fc`) au tirage : un programme qui declare
   `vec4 fc[1]` et recoit 0 octet calcule zero partout.

**Lecon** : un registre a zero n'est pas forcement une panne. `OUTPUT_MASK` a zero sur le bit de
couleur est un etat normal pour un programme qui ombre par texture ; c'est la confrontation du
registre au *contenu attendu du nuanceur* qui evite de corriger une absence qui n'en est pas une.

### 5.73 Un attribut sur trois arrive au nuanceur : localiser par A/B (mesure 2026-12-09)

Le nuanceur de fragment du jeu calcule du noir. La question est de savoir *quelle* entree est
perdue. La reponse s'obtient en poussant chaque attribut dans la **couleur** -- et surtout pas
dans `gl_Position`, qui est assigne plus loin dans le nuanceur et ecrase la sonde (premier essai
perdu a cause de cela ; deuxieme essai correct ci-dessous).

Le vertex program de la scene est limpide a lire :

```glsl
o[1] = v3;          // couleur de sommet
o[7].xy = v8.xy;    // coordonnee de texture
```

Mesures, dans la meme simulation, avec `GOWA_VP_DEBUG` (route un attribut vers la couleur) et
`GOWA_FP_DEBUG=4` (le fragment affiche son `in_col0`) :

| attribut pousse dans la couleur | pixels non noirs | lecture |
|---|---|---|
| `fract(v0.xy)` (position) | **248 378** | l'attribut 0 arrive |
| `v3.rgb` (couleur) | **0** | l'attribut 3 n'arrive pas |
| `v8.xy` (texture) | **0** | l'attribut 8 n'arrive pas |

Et les donnees cote processeur sont bonnes : `v3 0.196 0.196 0.196 1.000 | v8 0.187 0.203 0.000 1.000`
au meme tirage, `omask 0x4025` (couleur **et** coordonnee armees), tampons crees neufs a chaque
tirage, aucun refus d'allocation, aucun message de validation.

Ce qui a ete essaye pour expliquer l'ecart, sans succes :

1. remplir le tampon du slot 3 avec une **constante magenta** au moment de l'envoi
   (`PS3BASE_WGPU_CONST_ATTR=3`) : toujours zero ;
2. declarer les attributs en localisations **denses** 0,1,2 au lieu de 0,3,8
   (`PS3BASE_WGPU_PACK_LOCS=1`) : toujours zero.

Deux pistes restent, et elles sont ecrites pour la suite :

* le pipeline reellement utilise n'est peut-etre pas celui construit avec `inputs=0x109` :
  la cle du cache est comparee par `memcmp` sur une structure a remplissage, et deux cles
  logiquement egales peuvent ne pas l'etre. Journaliser `k.inputs` et le pointeur de pipeline
  **au moment du tirage** trancherait ;
* l'entree SPIR-V de wgpu-native peut ne conserver que la localisation 0. Un nuanceur WGSL
  ecrit a la main, avec les localisations 0, 3 et 8 et un schema qui les alimente, separe
  "le module" de "le schema".

**Lecon** : pour un attribut qui arrive nul, pousser sa valeur dans la couleur de sortie est un
A/B a deux executions qui vaut mieux que dix lectures de code. Et l'emplacement de la sonde
NaN
qui n'existe pas.

### 5.74 Les messages wgpu sont une chaine : n'en coupez que le debut et vous perdez la cause (mesure 2026-12-09)

Pendant deux tours, toutes les erreurs de validation de wgpu se sont affichees sous la forme
`wgpu: ERROR: Validation Error`, sans plus. La cause etait coupee : le journal tronquait le
message a 400 caracteres, et wgpu met la cause **apres** la premiere ligne.

Le meme message, non tronque, dit exactement quoi faire :

```
wgpu: ERROR: Validation Error

Caused by:
  In wgpuDeviceCreateRenderPipeline
    Error matching ShaderStages(VERTEX) shader requirements against the pipeline
      Location[3] Float32x4 interpolated as Some(Perspective) with sampling Some(Center) is not provided by the previous stage outputs
        Input is not provided by the earlier stage in the pipeline
```

La correction est de deux lignes : 1600 caracteres au lieu de 400, et `fflush` apres ecriture
(sans lui, un plantage juste apres perd le message). A mettre en place **avant** de chercher,
parce qu'un message tronque fait conclure a l'absence d'erreur.

Ce que ce message a permis de deduire, et c'est le resultat du tour : quand un nuanceur consomme
une localisation que le schema ne fournit pas, wgpu **refuse le pipeline et le dit**. Le vrai
pipeline, lui, ne produit aucune erreur — donc le nuanceur et le schema s'accordent bien sur les
localisations 0, 3 et 8. Associe aux mesures de 5.73 (donnees correctes cote processeur, tampons
lies, constante magenta dans le tampon sans effet), cela deplace le defaut vers la facon dont
wgpu-native alimente les **slots de tampon de sommets** au-dela du slot 0 sur D3D12.

Essai suivant, ecrit : un pipeline dont le **seul** slot declare est le 3 (position tiree de `v3`).
S'il fonctionne alors que le slot 0 fonctionne aussi, le defaut est l'ordre des slots ; s'il ne
fonctionne pas, aucune localisation au-dela de 0 n'est alimentee et la parade est de tout ramener
au slot 0 avec un tampon entrelace.

### 5.75 Le noir du miroir : l'indice de `setVertexBuffer` n'est pas la location (mesure 2026-12-09)

**C'est la cause du cadre noir du miroir wgpu sur Xbox**, apres plusieurs tours d'elimination.

Dans wgpu, l'indice passe a `wgpuRenderPassEncoderSetVertexBuffer(pass, index, ...)` est la
**position dans le tableau `buffers` du `WGPUVertexState`**, pas la location du nuanceur, pas le
numero d'attribut PS3. Le miroir construisait son schema de facon *dense* (indice 0 = attribut 0,
indice 1 = attribut 3, indice 2 = attribut 8), mais le tirage liait les **slots 3 et 8**. Les
indices 1 et 2 recevaient donc les tampons des trous (16 octets de zeros) : le nuanceur lisait
l'attribut 0 correctement et 3 et 8 a zero, **sans aucune erreur de validation**.

Ce que wgpu repond dans ce cas : rien. Il ne peut pas savoir qu'on voulait autre chose : le
schema est valide, les tampons sont valides, seuls les contenus sont ceux d'un autre emplacement.

La mesure qui tranche est de journaliser les **deux listes au meme tirage** et de les comparer
une a une (`PS3BASE_WGPU_*` dans le backend, journal `pipebuf` et `setvb`) :

```
A  wgpu:   buffers[0] loc 0 stride 16 offset 0 fmt 31 attrs 1
A  wgpu:   buffers[1] loc 3 stride 16 offset 0 fmt 31 attrs 1
A  wgpu:   buffers[2] loc 8 stride 16 offset 0 fmt 31 attrs 1
B  wgpu:   setvb[0] slot 0 buf ... size 64 (attr 0)
B  wgpu:   setvb[1] slot 1 buf ... size 64 (attr 3)  <-- DENSE
B  wgpu:   setvb[2] slot 2 buf ... size 64 (attr 8)  <-- DENSE
```

Avant correction, la liste B etait `slot 0`, `slot 3`, `slot 8` : des indices qui n'existent pas
dans un tableau de trois entrees. Apres correction (densification cote schema **et** cote tirage,
dans le meme ordre croissant des slots declares), l'image du miroir passe de **0 a 30 211 pixels**
stables, avec le meme binaire et la meme simulation.

#### Le cas de l'attribut constant (stride 0)

Sur PS3 un attribut peut etre une constante (une seule valeur pour tous les sommets). Deux facons
de l'exprimer cote wgpu : repliquer la valeur une fois par sommet avec `arrayStride 16` (ce que
fait ce backend, le renderer replique deja), ou declarer `arrayStride 0` avec `stepMode vertex`,
qui relit l'element 0 pour tous les sommets. La regle a ne pas oublier : la taille passee a
`SetVertexBuffer` doit correspondre au tampon reel. Le code utilise `vertex_count * 16`; si un
slot arrive un jour avec un seul element, c'est une lecture hors bornes -- exactement le genre de
faute qui avait deja tue le thread RSX en 5.63.

**Lecon** : quand un attribut arrive a zero sans erreur de validation, journaliser le tableau
`buffers` du pipeline et les indices `setVertexBuffer` **au meme tirage** se fait en dix minutes et
evite des tours entiers d'hypotheses. Une erreur absente n'est pas une absence d'erreur : c'est
souvent une incoherence que wgpu ne peut pas voir.

### 5.76 Les textures compressees : la derniere couche du noir (mesure 2026-12-09)

Apres 5.75 (attributs), l'image existait mais restait presque noire : 30 211 pixels non noirs,
valeurs 1 a 10, alors qu'un fragment a couleur constante en couvrait 485 179. Le contenu manquait
donc, pas la geometrie.

Mesure decisive : remplacer **toutes** les unites de texture par le substitut 1x1 magenta fait
passer l'image a **483 407 pixels**. Les textures sont la couche manquante.

Piege au passage, qui a coute deux essais : l'option s'ecrit comme **une liste de numeros d'unite**
(`PS3BASE_WGPU_DUMMY_UNITS='0 1 2 3'`), pas comme un masque. `0xFFFF` etait donc analyse comme
65535, rejete par le `if (v < 16)`, et **l'essai ne faisait rien** : j'en avais conclu a tort que
les textures n'etaient pas en cause. Une option qui ne s'applique pas a l'air d'une mesure.

La cause : le titre stocke ses textures en DXT1/DXT5 (BC1/BC3, formats Vulkan 133 et 137). Le
miroir les parcourait comme une image RGBA lineaire, donc lisait des blocs 4x4 comme des pixels
independants -- d'ou du bruit sombre. La correction decode les blocs en RGBA8 a l'envoi
(`decode_bc`), ce qui garde **un seul chemin d'envoi** et reproduit la PS3, plutot que de demander
a WebGPU des textures BC que la plateforme echantillonnerait selon d'autres regles.

```
avant (RGBA lineaire sur des blocs)   : 30 211 pixels non noirs, max 244, moyenne ~0.1
apres (decodage BC1/BC3)              : 467 940 pixels non noirs, max 255, moyenne 20.1
```

L'image obtenue est l'**ecran de titre du jeu** : texte legal complet, fond de carte, et le
bandeau « PRESS X TO CONTINUE ». Le miroir wgpu rend donc le jeu.

Details d'implementation qui comptent pour un autre jeu :

* BC1 : palette 565, mode 4 couleurs si `c0 > c1`, sinon 3 couleurs + transparent ; l'alpha du
  mode 3 est un vrai transparent, il ne faut pas le remplacer par 1 ;
* BC3 : canal alpha 8 octets (`a0`, `a1`, 48 bits de selections 3 bits, avec les deux modes
  `a0 > a1` / `a0 <= a1`), puis un bloc couleur BC1 toujours en mode 4 couleurs ;
* BC2 : alpha 4 bits explicite, puis le meme bloc couleur ;
* les codes de format sont numeriques (131..134 BC1, 135..136 BC2, 137..138 BC3) pour ne pas
  dependre des noms d'en-tete Vulkan visibles ;
* chaque niveau de mip se decode separement, offset par offset.

**Lecon** : apres avoir corrige une couche, la suivante se mesure avec la meme methode --
substituer l'entree suspecte par une valeur impossible a confondre. Et verifier qu'une option
diagnostique s'applique vraiment : un drapeau mal analyse transforme une mesure en opinion.

### 5.77 Jalon 3 : le jeu tourne sous Wine et rend ses ecrans (mesure 2026-12-09)

Le binaire Windows, construit depuis Linux et lance sous Wine avec le miroir wgpu (D3D12 -> vkd3d),
affiche successivement :

| ecran | pixels non noirs | moyenne |
|---|---|---|
| ecran de titre (texte legal, PRESS X TO CONTINUE) | 467 940 | 20 |
| menu principal (Start Game / Select) | 505 582 | 39 |
| chargement de partie (logo + personnage) | 537 113 | 110 |

Cadence mesuree : **1 981 flips en 66,5 s, soit ~30 images par seconde**, pire trame 861 ms, aucun
plantage sur toute la session.

Les entrees sont envoyees par un script, parce qu'un binaire Windows sous Wine sans fenetre ni
manette ne recoit rien :

```
PS3BASE_VPAD_SCRIPT='cross@18:0.4,cross@26:0.4,start@34:0.4' ... wine build-win/ps3base.exe
```

Le format est `nom@seconde:duree` ; les noms sont ceux du pad (`cross`, `circle`, `square`,
`triangle`, `start`, `select`, `up`..., `l1`..`r3`). C'est ce qui permet d'atteindre un menu en
automatique, et donc de refaire la mesure sans personne devant l'ecran.

**Un defaut reste visible** : un grand triangle noir couvre un coin de l'ecran de menu et de
l'ecran de chargement. Il est stable, il ne vient pas des textures (les decoder n'a rien change sur
sa forme) et il ressemble a un triangle dont un sommet est aberrant -- prochain point a mesurer, par
la meme methode : forcer la couleur de sortie et regarder quelle geometrie couvre ce coin.

**Lecon** : un jalon se prouve avec des chiffres et des ecrans, pas avec une absence de plantage.
Les trois nombres ci-dessus (pixels, moyenne, flips) suffisent a refaire la mesure et a dire si une
regression est apparue.

### 5.78 Les bind groups n'etaient jamais liberes : panne apres une minute (mesure 2026-12-09)

Une session longue a produit une panne nouvelle, et parlante :

```
wgpu: bind group rejected: Validation Error
  In wgpuDeviceCreateBindGroup
    Not enough memory left.
... In wgpuCommandEncoderFinish: Parent device is lost
thread '<unnamed>' panicked at src/lib.rs:605:5: Error in wgpuQueueSubmit
```

La cause : le miroir cree **un bind group par tirage** et n'en liberait aucun. Le grep est sans
ambiguite : un `wgpuDeviceCreateBindGroup`, zero `wgpuBindGroupRelease`. Apres environ une minute
et quelques milliers de tirages, l'allocation echoue, le device est perdu, et le processus meurt
sur un `panic` de wgpu (pas un plantage du jeu).

La correction suit le modele deja en place pour les tampons : une liste `frame_bind_groups`, une
poussee par creation, et la liberation dans `release_frame_buffers()` -- donc juste apres la
soumission de la trame qui les reference, qui est la duree de vie correcte.

Mesure avant / apres, meme scenario :

| | duree | tirages | fin |
|---|---|---|---|
| avant | 62 s | ~12 000 | `Not enough memory left`, device perdu, panic |
| apres | **199,6 s (la duree demandee)** | **219 800** | aucune erreur memoire, aucun plantage |

**Lecon** : une ressource creee par tirage doit avoir une duree de vie ecrite noir sur blanc dans
le code, et un compteur dans le journal. Un `grep -c 'CreateX' '-'c 'ReleaseX'` sur un backend
trouve ce genre de fuite en dix secondes -- c'est le premier controle a faire avant de declarer
un backend stable.

**Note sur le minutage des scripts d'entree** : le menu principal n'apparait qu'apres ~50 s
(film, ecran de titre, fondu). Un script qui presse a 16, 30 et 42 s ne fait rien, et laisse
croire que le jeu ne reagit pas. Mesurer l'instant ou l'ecran attendu apparait, puis presser.

### 5.79 Ou passe le temps, et l'ecran blanc de fin de chargement (mesure 2026-12-09)

Session de 249,6 s avec le script d'entrees, apres la correction de la fuite (5.78). Aucune erreur,
aucun plantage, et les chiffres du renderer :

```
rsx: renderer: 108 064 draws, 161 skipped, 11 449 979 vertices, 0 pipelines,
              1 155 uploads, 58 textures, 22 surfaces
```

Repartition des tirages par cible, qui dit a quoi on a affaire :

| cible | tirages | lecture |
|---|---|---|
| 1280x720 | 1 985 | l'image affichee |
| 512x512 | 385 | passes de rendu hors ecran (3D) |
| 256x256 | 28 | idem, plus petit |
| 128x128 | 1 | idem |

Cadence : **5 581 flips en 231 s, soit ~24 images par seconde**, mais 60 trames depassent 100 ms et
la pire atteint **3 003 ms**. Le jeu est donc jouable par moments et bloque par d'autres.

Etat final observe : la derniere trame capturee est **entierement blanche** (921 600 pixels non
noirs, moyenne 255). Trois lectures possibles, a departager par la mesure et pas par l'opinion :

1. un fondu de chargement qui n'aboutit pas faute de temps -- le chargement a des blocages de 3 s,
   donc tout est plus lent que sur PS3 ;
2. une passe qui ecrase la cible d'affichage (un quad plein ecran peint en blanc par un tirage
   dont la texture n'est pas prete) ;
3. un etat d'erreur du jeu (par exemple un ecran de chargement bloque).

Le moyen de trancher est le meme que depuis 5.71 : forcer la couleur de sortie du fragment
(`GOWA_FP_DEBUG=1`), ce qui distingue « rien n'est dessine » de « quelque chose est dessine en
blanc » ; puis, si c'est dessine, journaliser les tirages dont la cible est 1280x720 dans les
dernieres secondes, avec leur etat.

**Lecon** : une session stable n'est pas une session jouable. Les deux nombres a suivre ensemble
sont la cadence moyenne **et** la queue des temps de trame : 24 img/s de moyenne avec une trame a
3 s est un jeu qui se bloque, pas un jeu a 24 img/s.

### 5.80 Le jeu se fige vers 146 s : signature d'un blocage de chargement (mesure 2026-12-09)

Apres la correction de la fuite (5.78), une session de 200 s a montre un **gel** que la moyenne
cachait. Les chiffres, dans l'ordre ou ils ont ete mesures :

| observation | valeur |
|---|---|
| derniere lecture de disque | 146,7 s (`/dev_bdvd/PS3_GAME/USRDIR/PS3DataMain.obb`) |
| flips | 5 461 a 146,9 s -> 5 521 a 177,4 s, soit **60 flips en 30 s (2 img/s)** |
| pire trame | 2 836 ms |
| `CdStream`, `BankLoader`, `TrophyThread` | **+0 appel systeme** sur tout l'intervalle |
| `MainThread`, `RenderQueue` | actifs mais en baisse (717 puis 4 896 appels sur 3 s) |
| `main_thread`, `StreamThread`, `term` | bloques dans `usleep` (syscall 141) en boucle |
| ecran | blanc a partir de ~160 s, et il le reste |

Lecture : le jeu n'est pas plante -- il **tourne en rond**. Les threads qui devraient charger le
monde ne font plus un seul appel systeme, et ceux qui attendent ce chargement dorment 10 a 20 ms
en boucle. Le thread RSX, lui, continue d'enregistrer des tirages, ce qui donne l'illusion d'un jeu
vivant si l'on ne regarde que le compteur de tirages.

Ce que l'ecran blanc signifie, mesure par forçage de la sortie (`GOWA_FP_DEBUG=1`) : la moitie de
l'ecran est peinte par le nuanceur du jeu (elle devient magenta) et l'autre moitie est faite de
fragments **rejetes** laissant voir un fond blanc. Ce n'est donc ni un effacement du backend ni une
cible non rendue : c'est l'image que le jeu produit a ce moment-la.

Deux mesures restent a faire, dans cet ordre :

1. **le differentiel de 5.70, applique au gel** : rejouer le meme scenario (memes entrees, meme
   minutage) sur la version Linux native. Si elle se fige au meme point, le defaut est dans le
   runtime et pas dans la couche Windows ; si elle continue, c'est la plateforme ;
2. si le gel est commun, relever le PC et le LR du thread principal au moment du blocage et les
   ramener a une fonction liftee, ce qui nomme directement ce qu'il attend.

**Lecon** : trois compteurs suffisent a distinguer « lent » de « bloque » -- les E/S, les flips
et les appels systeme **par thread**. Un jeu qui n'ouvre plus rien, ne presente plus et laisse ses
chargeurs muets est bloque, meme si son thread graphique continue de tourner.

### 5.81 Le faux gel : ce n'est pas le jeu, c'est le miroir 30 fois trop lent (mesure 2026-12-09)

Le gel de 5.80 a ete soumis au differentiel de 5.70 : **meme source, meme scenario, memes entrees
scriptees**, une execution sous Linux natif (Vulkan) et une sous Wine (miroir wgpu).

| | Linux + Vulkan | Windows/Wine + wgpu |
|---|---|---|
| flips | **11 461 en 199 s (60 img/s)** | 5 521 en 177 s puis 60 en 30 s (**2 img/s**) |
| pire trame | **16,7 ms** | 2 836 ms |
| trames > 50 ms | **0** | 53 |
| plantage | 0 | 0 |
| etat des threads a la fin | `BankLoader` +0, `StreamThread` en `usleep`, `main_thread` en `usleep` | **identique** |
| derniere lecture de disque | 16,4 s | 146,7 s |

Conclusion mesuree, et elle renverse la lecture precedente : **le jeu ne se fige pas**, il avance
normalement -- et les threads dans `usleep` sont son fonctionnement normal, pas une attente sans
fin (l'execution Linux, a 60 img/s, a exactement le meme profil de threads).

Ce qui s'effondre, c'est le **debit du miroir wgpu** dans la phase chargee : 30 fois moins d'images
par seconde que Vulkan, avec des trames a 2,8 s. A 2 img/s, l'ecran reste sur une image blanche
pendant une demi-seconde a chaque fois, ce qui ressemble a un gel.

Ou passe le temps, cote backend : le miroir alloue **par tirage** ses tampons de sommets, son
tampon d'indices et ses uniformes (`make_buffer`, une allocation wgpu neuve a chaque appel) et
cree un bind group par tirage. Dans la phase chargee, cela fait des milliers d'allocations par
trame la ou le chemin Vulkan utilise un anneau alloue une fois par trame. Le commentaire du code
le dit deja : « A ring allocator is what a real port would use; this backend exists to be
measured ».

Prochain travail, dans cet ordre :

1. allouer les donnees de trame dans **un seul tampon anneau** (sommets, indices, uniformes) et
   sous-allouer par tirage ;
2. **mettre en cache les bind groups** par (pipeline, textures, tampons) au lieu d'en creer un par
   tirage ;
3. mesurer a nouveau avec le meme scenario : les deux nombres a atteindre sont ceux de Linux,
   60 img/s et aucune trame au-dela de 50 ms. Le miroir n'a pas besoin d'egaler Vulkan pour etre
   utilisable, mais 2 img/s n'est pas un jeu.

#### Correction du 2026-12-09 : la comparaison de 5.81 etait faussee

Le tableau de 5.81 comparait deux executions qui **n'etaient pas dans la meme phase de jeu**. Le
critere est simple et il est ecrit ici pour ne plus refaire l'erreur : le nombre de surfaces et de
textures du resume du renderer dit ou en est le jeu.

| | surfaces | textures | tirages |
|---|---|---|---|
| Linux (cense etre la reference de la phase chargee) | **3** | **4** | 64 425 en 198 s (325/s) |
| Wine (phase chargee) | **22** | **58** | 112 417 en 136,9 s (821/s) |

Sur Linux, le jeu est reste au **menu** : il n'a jamais ouvert les fichiers du monde (derniere
lecture de disque a 16,4 s contre 146,7 s sous Wine) ni cree les surfaces de la scene. Les 60 img/s
mesurees sont donc celles du menu, pas celles de la phase chargee. Les deux executions ne peuvent
pas etre comparees.

Ce qui reste vrai et mesure :

* le miroir wgpu tient des sessions longues sans erreur ni plantage ;
* son cout **par tirage cote processeur** est faible -- `drawprof` : pipeline 0,000 ms,
  bind+vertex 0,038 ms, indice 0,011 ms, soit ~0,05 ms par tirage ;
* le pire temps de trame est passe de 2 836 ms a 261-318 ms apres trois corrections (anneau de
  trame, cache des vues de texture, et suppression d'un `wgpuDevicePoll(wait=true)` qui attendait
  le GPU a chaque bind group) ;
* la phase chargee reste lente, et **la reference Linux de cette phase n'existe pas encore**.

Ce qu'il faut faire avant de conclure quoi que ce soit sur la vitesse : amener l'execution Linux
dans la meme phase (verifier `surfaces == 22` et des lectures de disque apres 100 s dans son
journal), puis comparer. Tant que ce n'est pas fait, la phrase « le miroir est 30 fois plus lent »
n'est pas une mesure.

**Lecon** : un « gel » n'est pas forcement un blocage. Trois compteurs -- images par seconde,
queue des temps de trame, et etat des threads compare a une reference qui marche -- separent
« bloquee » de « trop lente ». Ici, la reference Linux a rendu la reponse en une execution : le jeu
allait bien, le rendu non.

### 5.82 La reference Linux de la phase chargee n'existe pas encore : deux impasses d'entree (mesure 2026-12-09)

Pour comparer la phase chargee, il faut que le jeu y arrive sur Linux. Deux tentatives, deux
mesures :

| tentative | ce qui a ete observe | pourquoi |
|---|---|---|
| `PS3BASE_VPAD_SCRIPT` (gamepad virtuel SDL) | 4 presses analysees dans le journal, aucune prise en compte ; le jeu reste au menu (3 surfaces, 4 textures) | POSIX passe par un joystick virtuel SDL, qui demande `/dev/uinput` -- absent du conteneur |
| touches X11 par `xdotool` (XTEST) | fenetre trouvee (id 10485806), touches envoyees, jeu toujours au menu | sans gestionnaire de fenetres, la fenetre SDL ne recoit pas le focus clavier |

La version Windows n'a pas ce probleme parce qu'elle applique le script **directement aux octets
du pad** a la fin du sondage (voir le commentaire de `load_script`), sans passer par un peripherique.

Deux voies pour combler le manque, par ordre de cout :

1. **appliquer le script directement aux octets du pad sur POSIX aussi**, comme le fait deja le
   chemin Windows : c'est la meme lecture de `PS3BASE_VPAD_SCRIPT`, appliquee apres le sondage du
   pad. Quelques dizaines de lignes, et cela sert a tous les jeux portes ;
2. lancer un gestionnaire de fenetres dans le conteneur (`openbox` ou equivalent) pour que la
   fenetre SDL recoive le focus, puis piloter au clavier.

#### Rectification du meme jour : la vraie cause de l'entree muette sous Linux

L'explication ecrite plus haut (`/dev/uinput` absent) etait **fausse**. Les journaux le disent :

```
input: virtual gamepad attached: ps3base virtual pad (id 3)
```

Le gamepad virtuel SDL s'attache sans `/dev/uinput`. La vraie cause est une garde en tete de
`poll_pad` : `void* w = gpu::native_window(); if (!w) return;`. Sous Linux, la fenetre appartient
au presentateur Vulkan, donc `native_window()` est nul, et **toute l'entree etait sondee nulle
part** : le script etait analyse, le pad attache, et aucune touche n'arrivait au jeu.

Deux corrections, mesurees :

| correction | mesure |
|---|---|
| suppression de la garde de fenetre (lire un pad n'a pas besoin de fenetre ; seul le clavier, deja garde par le focus) | 8 pressions appliquees dans le journal, contre **0** avant |
| `vscript_fill()` : application directe aux octets du pad quand aucun gamepad virtuel n'existe | filet de securite, meme sémantique que le chemin Windows |

Le meme scenario avance sous Wine et pas sous Linux : c'est une **divergence de comportement du jeu**, pas de plateforme, et elle est le prochain point a mesurer -- comparer ce que le jeu lit du pad entre les deux hotes (bouton, duree, port du pad) plutot que de re-tester des variantes du script.

Le jeu reste neanmoins au menu (3 surfaces, 4 textures) : l'entree arrive desormais au pad, mais ce
scenario ne fait pas avancer le jeu. C'est le prochain point a mesurer, et il n'a plus rien a voir
avec la plateforme : il faut comparer ce que le jeu attend (un appui plus long ? un autre bouton ?
un deuxieme tick ?) entre les deux hotes.

**Lecon, encore la meme** : une hypothese non verifiee coute un tour. Le journal disait `virtual
gamepad attached` depuis le debut ; il suffisait de le lire avant d'accuser le noyau.

En attendant, la regle de 5.81 reste : **ne pas comparer deux executions dont les compteurs de
surfaces et de textures different**. C'est le controle a faire avant toute conclusion de vitesse.

### 5.83 La reference de la phase chargee existe : 41 img/s sous Linux (mesure 2026-12-09)

Apres avoir rendu l'entree scriptee fonctionnelle sur POSIX (5.82 corrigee), la meme simulation
atteint enfin la phase chargee sous Linux. Les deux executions sont maintenant comparables sur
l'essentiel : plusieurs centaines de textures, des lectures de disque apres 100 s, des millions de
sommets.

| | Linux + Vulkan | Windows/Wine + wgpu |
|---|---|---|
| surfaces / textures | 32 / 284 | 22 / 58 |
| tirages | **1 021 363 en 169 s** (6 000/s) | 112 417 en 137 s (820/s) |
| sommets | **101 295 959** | 11 825 541 |
| pipelines | 86 | 0 (aucun nouveau) |
| images/s | **41,5 en moyenne** | ~4 |
| pire trame | **45 ms** | 261-318 ms |
| trames > 50 ms | **0** | 60 |

Lecture : dans la phase chargee, Linux tient **146 tirages par image a 41 img/s**, soit 6 000
tirages par seconde. Le miroir en fait **200 par image a 4 img/s**, soit 820 par seconde. A volume
d'image comparable, il faudrait donc ~8 000 tirages par seconde au miroir pour atteindre 41 img/s :
**il en fait dix fois moins**.

Et le processeur n'est pas la limite : `drawprof` mesure 0,05 ms par tirage, ce qui laisserait
200 tirages par image a 100 img/s. Le temps se perd donc **cote GPU / file de commandes**, la ou
vkd3d traduit chaque tirage en commandes Vulkan. C'est la consequence a traiter : moins d'echanges
d'etat par tirage (regrouper par pipeline et par jeu de textures), ou moins de tirages (fusionner
la geometrie statique).

**Reserve de methode** : 32 surfaces contre 22, donc les deux executions ne sont pas au pixel pres
dans la meme image du jeu. C'est acceptable pour un ordre de grandeur (les deux sont a des millions
de sommets avec des centaines de textures) mais ce ne l'est pas pour un chiffre definitif : pour
une comparaison stricte, il faudra le meme compteur de surfaces des deux cotes.

**Lecon** : la reference a coute trois tours, et toutes les impasses venaient d'outils de mesure
casses, pas du portage -- un script d'entree inerte, une garde de fenetre, un gamepad virtuel muet.
Une mesure de vitesse sans entree fonctionnelle ne mesure que le menu.

### 5.84 Les sommeils du jeu : mesure du depassement, et correction qui ne raccourcit rien (2026-12-09)

**La regle de Maxime, qui prime sur l'optimisation** : on ne raccourcit jamais un sommeil du jeu.
Si la plateforme arrondit un `usleep(30 us)` a 1 ms, la correction legitime est de **faire respecter
la duree demandee**, pas de dormir moins.

#### Mesure, meme scene (menu, 3 surfaces des deux cotes), avant correction

| | demandee en moyenne | rendue en moyenne | ecart |
|---|---|---|---|
| Windows sous Wine | 29,4 us | **33,5 us** | +14 % |
| Linux natif | 8,8 us | **7,8 us** | -11 % |

Conclusion : **les sommeils ne sont pas la cause du facteur 10** entre les deux hotes. Une
hypothese de moins, et elle est ecrite pour que personne ne la reprenne.

#### Mais Wine n'est pas Windows

Wine rend un `nanosleep` avec la precision de Linux ; ce n'est **pas** le comportement de Windows,
ou `Sleep` a une granularite de ~1 ms (15,6 ms sans `timeBeginPeriod`). Sur la console, un
`usleep(30 us)` peut donc devenir ~1 ms -- 30 fois plus long -- sans que Wine ne le montre jamais.
Un portage qui ne se fie qu'a Wine sur les minuteries se trompe.

#### Correction : echeance absolue par thread, jamais plus courte

La branche Windows de `sleep_us` dormait `us` a chaque appel avec un minuteur haute resolution
(`CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`), mais **relatif** : chaque reveil un peu tardif ajoutait
son retard au suivant, et une boucle de 30 us derive loin du rythme demande. Elle tient desormais
une **echeance absolue par thread**, comme la branche POSIX : un reveil tardif est absorbe par
l'appel suivant, jamais cumule. La duree demandee n'est pas raccourcie -- l'echeance ne peut etre
atteinte que plus tard, jamais plus tot -- et le *rythme* reste celui que le jeu a demande.

Mesure apres la correction, meme scene sous Wine : demandee 9,4 us, rendue 8,2 us. Identique a
Linux (8,8 / 7,8) : le comportement des deux hotes converge.

**Ce qui reste a prouver** : le gain reel de cette correction ne peut se mesurer que sur une
plateforme dont l'horloge est grossiere -- la console. Sous Wine, la mesure ci-dessus ne peut pas
le montrer, et il serait malhonnete de l'affirmer.

#### Un piege de mesure a noter

Un echantillonneur `/proc/<pid>/task/*/stat` a rendu « 0,0 s de CPU sur 12 s » pour un processus
de 39 threads. Ce n'etait pas un blocage : le processus avait deja **quitte** (le travail lance en
arriere-plan meurt avec le shell qui l'a lance). Verifier que la cible vit encore fait partie de la
mesure ; un compteur qui ne bouge pas peut vouloir dire « plus de processus ».

### 5.85 Un vrai blocage existe aussi : 40 threads, 0 % de CPU (mesure 2026-12-09)

En cherchant ou passait le temps de la phase chargee, l'echantillonnage du processus a donne un
resultat qui change la lecture : **le processus etait vivant, avec 40 threads, et consommait 0 % de
CPU pendant 12 s**. Ce n'est pas de la lenteur, c'est une attente : tous les threads dorment.

```
pid /proc/82791 threads 40
total 0.0 s sur 12 s
```

Le meme echantillonneur, applique a la phase fluide (menu, 60 img/s), donne 7,6 s de CPU sur 12 s
repartis ainsi -- ce qui prouve que l'outil mesure bien :

| thread | CPU sur 12 s | part |
|---|---|---|
| RSX FIFO | 2,19 s | 18 % |
| PPU audiops3 | 1,96 s | 16 % |
| PPU RenderQueue | 1,70 s | 14 % |
| PPU MainThread | 1,41 s | 12 % |

#### Le piege qui a cache l'arret : le tampon de sortie

Pendant ce blocage, le journal s'arretait a 77 s alors que le processus tournait depuis 150 s.
Ce n'etait pas la preuve d'un arret : stdout redirige vers un fichier est **tamponne par blocs**, et
les dernieres lignes restent en memoire jusqu'au prochain remplissage ou a la mort du processus.
Deux consequences pour toutes les mesures de ce projet :

1. lancer avec `stdbuf -oL -eL` (ou `PS3BASE_LOG_FLUSH` s'il existe) pour lire un journal **vivant** ;
2. ne jamais conclure « le journal s'arrete donc le jeu s'arrete » sans verifier le CPU du processus.

#### Ce que cela change

Les runs qui atteignaient 199 s (flips 5 461 -> 5 821) restent valides : ils ont ete tues par
`timeout`, ce qui vide le tampon. Mais un run peut aussi **se bloquer** (ici vers 77 s, dans le
menu), et cette fois tous les threads dorment. Les deux etats existent, et seule la mesure du CPU
NaN

Prochain pas, precis : relancer avec `stdbuf -oL -eL` et `GOWA_STATUS=1` jusqu'au blocage, puis lire
l'etat imprime par thread (`blocked in N (r3 ...) lr ...`) -- le numero d'appel systeme et l'adresse
de retour nomment la fonction invitee qui attend. Les piles natives de gdb ne servent a rien ici :
sans symboles, elles n'affichent que le prologue des threads.

### 5.86 Le blocage est dans le miroir : 36 413 bind groups vivants (mesure 2026-12-09)

Le blocage de 5.85 est localise par un A/B simple :

| execution | duree atteinte | images/s | pire trame |
|---|---|---|---|
| **sans** le miroir (`PS3BASE_WGPU` non defini) | **127,9 s** | 60 | 18,9 ms |
| avec le miroir | 77,4 s puis blocage | -- | 26,5 ms |

Sur processus vivant, pendant le blocage : **41 threads, 0,0 s de CPU sur 12 s**. Tout dort.

#### Ce qui grossit

Un journal des ressources (toutes les 3 s) designe un coupable et disculpe les autres :

| ressource | evolution avant le blocage |
|---|---|
| textures / vues | plafonnent a 868 (cache, normal) |
| anneau de trame | 64 Mio, `used` varie, 0 a 6 anneaux retires |
| tampons de trame | 0 (la liberation par trame fonctionne) |
| **bind groups vivants** | **13 330 -> 36 413** |

Lecture : le thread RSX enregistre des milliers de tirages entre deux presentations. Quand la
creation d'un bind group finit par bloquer (memoire GPU), plus aucune presentation n'a lieu, donc
`release_frame_buffers()` ne tourne plus jamais et le processus entier s'arrete. C'est un
interblocage par epuisement, pas une boucle lente.

#### Le correctif evident ne marche pas, et c'est mesure

Borner la file en soumettant au milieu d'une trame (`end_pass` + `Finish` + `Submit` +
`release_frame_buffers`, puis reouverture du passage) **abort le processus a 24 s** sur une
exception wgpu, meme en rouvrant le passage. Le miroir ne supporte pas qu'on soumette pendant
qu'une trame se construit.

Deux voies restent, dans cet ordre :

1. **ne plus creer un bind group par tirage** : les mettre en cache par (layout, offset des
   uniformes dans l'anneau, jeu de vues de textures). L'anneau rend les tampons stables ; il
   reste a rendre les offsets candidates au cache ;
2. vider la file a une **frontiere de trame connue du renderer** (au changement de cible, ou sur
   demande), pas au milieu d'un enregistrement.

L'option 1 est aussi la reponse au probleme de vitesse : 36 000 creations d'objet par trame
n'est pas un chemin soutenable, quelle que soit la plateforme.

### 5.87 Le blocage est corrige : la liberation manquait dans `present_frame` (mesure 2026-12-09)

La cause du blocage de 5.86 n'etait pas une conception a revoir mais un appel manquant.
`release_frame_buffers()` libere les tampons, l'anneau retire et les bind groups de la trame. Il
etait appele au redimensionnement, a la lecture de trame et a l'arret -- **jamais lors d'une
presentation normale**. Les bind groups ne pouvaient donc que s'accumuler.

Correction : un appel a la fin de `present_frame()`, apres la soumission (un tampon de commandes
soumis garde sa propre reference, donc liberer a cet instant est sur).

| | avant | apres |
|---|---|---|
| bind groups vivants | **13 330 -> 36 413** (croissance sans fin) | **34-35** (stable) |
| duree de session | blocage a 77,4 s | **150 s completes**, puis 235 s en session longue |
| images/s | -- | **8 401 flips a 149,5 s (~56 img/s)**, pire trame 21,5 ms, 0 trame > 50 ms |
| erreurs wgpu | -- | **0** |

En session longue (235 s), la phase chargee est atteinte : 32 surfaces, 651 textures, 449 132
tirages, 45 millions de sommets, 0 erreur. La cadence y est de ~7,5 img/s (pire trame 745 ms)
contre 41,5 img/s sous Linux : l'ecart reste a traiter, mais le jeu ne meurt plus.

#### Ce que cette correction apprend

Une ressource creee par tirage n'est liberee que si **un chemin d'execution regulier** l'appelle.
Les trois sites existants (redimensionnement, lecture de trame, arret) suffisaient a faire passer
les essais courts et a laisser la fuite grandir sur une session longue. Le controle qui l'aurait
trouve en une minute est celui de 5.78 : compter les creations et les liberations, et regarder
**dans quelles fonctions** la liberation est appelee.

#### Nouveau point ouvert : le cache de textures ne se vide pas

Le journal des ressources montre 1 867 textures vivantes en fin de session (1770 -> 1867). Chacune
est une texture RGBA televersee et gardee pour la duree du processus. Sur une console a 10 Go de
memoire partagee, c'est le prochain risque : il faut une borne (LRU, ou liberation en fin de
trame pour les textures d'une seule trame). A mesurer avant de corriger, comme le reste :
consigner la taille et le nombre, puis decider.

### 5.88 Cache de textures borne, et deux mesures qui ferment des pistes (2026-12-09)

#### Le cache de textures, enfin compte

Le journal donnait un **nombre** de textures sans leur taille, ce qui laissait croire a plusieurs
gigaoctets. Mesure : 1 591 textures = **635 Mio** en fin de session. Mon estimation precedente
(~7 Go, une texture par 1280x720 RGBA) etait fausse -- beaucoup sont de petits atlas.

Le cache est desormais borne par un budget (`PS3BASE_WGPU_TEX_BUDGET_MB`, 1 536 Mio par defaut) :
chaque entree porte sa taille et la derniere trame qui l'a utilisee, et l'eviction ne touche que les
entrees qu'une trame ulterieure n'utilise plus. Les vues derivees sont liberees avec la texture,
sinon la table de vues garderait la texture en vie et l'eviction ne libererait rien.

**Lecon** : un compteur de ressources doit porter les OCTETS, pas seulement le nombre. Un nombre
sans unite m'a fait annoncer un risque de 7 Go qui n'existait pas.

#### Le decodage des textures n'est pas le goulot

Piste evidente pour la phase chargee : le CPU decode chaque bloc BC a la main, alors que le chemin
Vulkan televerse les blocs compresses. Mesure (`wgpu: textures: N decoded in 3 s`) :

```
26 textures decodees en 3 s, 7,3 ms au total, 0,3 ms chacune
```

Soit **0,2 % du temps**. Piste fermee, en une mesure et trois minutes.

#### Ou passe vraiment le temps de la phase chargee

Mesures de la meme session, une fois la phase chargee atteinte (4 img/s, 12 trames en 3 s) :

| mesure | valeur | par trame |
|---|---|---|
| tirages | 10 977 en 3 s | **916 par trame** |
| enregistrement d'un tirage | 0,06 ms | **55 ms** |
| fin + soumission | 3,1 a 6,6 ms | 6 ms |
| **reste a expliquer** | | **~190 ms** |

Le miroir explique donc ~60 ms d'une trame de 250 ms. Les ~190 ms restants sont hors de lui :
c'est le **decodage du flux RSX** (marche du FIFO, lecture des etats, decodage des sommets), que
`drawprof` ne mesure pas. Prochaine mesure, ciblee : chronometrer le traitement d'un bloc de FIFO
dans le renderer et le comparer au temps passe dans le miroir, pour la meme trame.

Repartition a garder en tete : 916 tirages par trame n'est pas un chemin normal pour un miroir
qui cree un objet par tirage. Meme a 0,06 ms, cela plafonne a 18 img/s avant tout travail GPU.

### 5.89 Le goulot de la phase chargee est le DECODEUR RSX (mesure 2026-12-09)

Mesure du CPU par thread (`cpusample.py`, `/proc/<pid>/task/*/stat`) pendant la phase chargee,
processus verifie vivant :

| thread | CPU sur 12 s | part d'un coeur |
|---|---|---|
| **RSX FIFO** | **10,88 s** | **90,7 %** |
| PPU audiops3 | 3,46 s | 28,8 % |
| PPU MainThread | 3,08 s | 25,7 % |
| PPU RenderQueue | 2,64 s | 22,0 % |
| PPU StreamThread | 0,95 s | 7,9 % |

Le thread RSX est sature. Or `drawprof` mesure 0,06 ms par tirage dans le miroir : sur les
**0,25 ms par tirage** que le thread RSX consomme au total, **~0,19 ms (76 %) se passe dans le
decodeur** -- marche du FIFO, lecture des etats, decodage des sommets -- et non dans
l'enregistrement des tirages.

#### Le vrai ecart avec Linux n'est pas la vitesse du decodeur mais le NOMBRE DE TIRAGES PAR TRAME

| | Linux + Vulkan | Windows + wgpu |
|---|---|---|
| tirages par seconde | 6 043 | 3 659 |
| tirages par trame | **146** | **916** |
| images/s | 41,5 | ~4 |

Le cout par tirage est du meme ordre des deux cotes. Ce qui change tout, c'est que la session
Windows dessine **916 tirages par trame** la ou la session Linux en dessine 146. Avec 916 tirages
a 0,25 ms, une trame coute 229 ms de thread RSX : **4 img/s, exactement ce qui est mesure**.

Deux consequences, dans cet ordre :

1. **Verifier que les deux sessions regardent la meme image du jeu** avant toute conclusion de
   vitesse. 916 contre 146 tirages par trame est un ecart trop grand pour etre un artefact de
   mesure : ce sont probablement deux endroits differents du jeu (651 textures contre 284).
   Tant que ce n'est pas identique, la comparaison 4 contre 41 img/s n'a pas de sens.
2. Si l'ecart de charge est reel, le travail utile est de **reduire le cout par tirage du
   decodeur**, pas celui du miroir : c'est lui qui pese 76 %.

**Lecon de methode** : « le miroir est lent » etait une conclusion confortable et fausse. La mesure
par thread coute trente secondes et designe le coupable sans ambiguite. C'est la premiere mesure a
faire sur une lenteur, avant toute optimisation.

### 5.90 Ecran noir sur la console : le runtime rend la main (mesure 2026-12-09)

Symptome vu a la TV : fond noir et le texte de la coquille au centre. La chaine se separe en
trois, et chaque maillon se mesure separement.

| maillon | mesure | verdict |
|---|---|---|
| l'application tourne | `grove-start.log` : `dx: presented 6840 frames 1280x720` | **oui** |
| le runtime demarre | `grove-start.log` : `runtime: ps3base_uwp_main entered` puis **`runtime: ps3base_main returned 1`** | **non : il echoue et rend la main** |
| les trames ont du contenu | trames PPM publiees : **0 pixel non noir sur 921 600** | non |

Donc l'ecran noir ne vient ni de DXGI, ni de la mise a l'echelle, ni du miroir : la coquille
presente fidelement des tampons que le runtime n'a jamais remplis, parce que le runtime s'arrete
sur un echec de chargement.

#### La cause, dans le conteneur de l'application

`LocalState\disc` sur la console ne contient que les **index** et les textes :

```
PS3Data.obb.idx 2642   PS3DataMain.obb.idx 8216   PS3DataText.zip 11 400 486
PS3DataText2.zip 9 523 770   PS3DataText.zip.idx 10 578   PS3DataText2.zip.idx 175
```

Il n'y a ni `EBOOT.elf` ni `PS3DataMain.obb` : le chargement echoue, `main` rend 1, aucun tirage
n'a lieu. Les donnees du jeu sur l'hote pesent **2,1 Gio** (`/workspace/disc`) : elles n'ont jamais
ete televersees en entier dans le conteneur, seulement les fichiers d'index et de texte.

#### Deux pieges qui ont rendu ce diagnostic lent

1. **`gowa.log` fait 0 octet** alors que le runtime ecrit a `INFO` par defaut : sur UWP le
   `stderr` du processus n'est pas celui de la DLL (CRT distinct), donc `shell-stderr.log` reste
   vide lui aussi. La seule trace fiable est le journal de la **coquille**, alimente par le
   rappel `log_fn` -- c'est la qu'il faut lire `ps3base_main returned N`.
2. **Une coquille qui presente des tampons vides ressemble a une coquille qui ne presente pas.**
   Le compteur `dx: presented N frames` prouve seulement que la boucle tourne ; il ne dit rien du
   contenu. Le compteur de pixels non noirs, publie par le runtime, est la mesure qui tranche.

#### Ce qu'il faut faire ensuite, dans cet ordre

1. televerser les 2,1 Gio de `disc` dans `LocalState\disc` du conteneur (Device Portal,
   `POST /api/filesystem/apps/file`) ;
2. relancer et verifier `ps3base_main returned 0` dans le journal de la coquille **avant** de
   regarder l'ecran : c'est la condition d'un rendu, pas une consequence ;
3. seulement ensuite, la mise a l'echelle plein ecran et l'absence de texte (5.91).

### 5.91 Le budget memoire de la console, et la classe Jeu (mesures 2026-12-09)

#### Ce que la console accorde a une application

`GET /api/resourcemanager/systemperf` donne, sur la Series X de Maxime :

```
"AvailableAdapters": [ { "DedicatedMemory": 536870912, "DedicatedMemoryUsed": 241336320, ... } ]
"CommitLimit": 811008 pages de 4096 = 3,1 Gio, "CommittedPages": 602153
```

Soit **512 Mio de memoire GPU dediee** et un plafond de commit de 3,1 Gio pour le systeme. Notre
miroir demandait 774 textures / 490 Mio : `wgpuDeviceCreateTexture` a repondu
**`Not enough memory left`**, puis **611 tirages ont ete abandonnes** et la trame publiee ne
contenait plus que ~335 pixels non noirs sur 921 600 -- d'ou une image reduite a un coin, alors que
le rendu Vulkan, lui, continuait (6,52 ms par trame).

#### Ce que dit la documentation officielle

[System resources for UWP apps and games on Xbox One](https://learn.microsoft.com/en-us/windows/uwp/xbox-apps/system-resource-allocation) :

| | App | Jeu |
|---|---|---|
| memoire maximale au premier plan | **1 Go** | **5 Go** |
| CPU | part de 2 a 4 coeurs | 4 coeurs exclusifs + 2 partages |
| GPU | part de **45 %** du GPU | acces complet |
| DirectX (Series X\|S) | D3D11 et D3D12, feature level 11.0 | idem |

Et surtout : « depuis Dev Home, selectionner l'appli, bouton **Affichage**, *App details*, type
**App** ou **Game** » -- **en mode developpeur, le changement ne demande aucune soumission**
("Switching between App and Game allows you to test game scenarios without publishing to the
store", [whats-new](https://learn.microsoft.com/en-in/windows/uwp/xbox-apps/whats-new)).

**Consequence pour tout portage** : sans ce reglage, on developpe contre un plafond de 1 Go et 45 %
du GPU, et les echecs d'allocation ressemblent a des bugs de rendu. Le symptome exact est
`wgpuDeviceCreateTexture` -> « Not enough memory left » suivi de tirages abandonnes.

#### Ce que le code doit faire dans les deux cas

1. **Borner le cache de textures** (`PS3BASE_WGPU_TEX_BUDGET_MB`, 192 Mio sur UWP) et **l'anneau**
   (`PS3BASE_WGPU_RING_MB`, 16 Mio sur UWP, 64 Mio ailleurs) ;
2. **degrader, jamais abandonner un tirage** : une texture refusee est remplacee par une texture de
   secours 1x1, le tirage est enregistre quand meme. Une limite memoire doit couter de la qualite,
   pas des morceaux entiers de l'image.

Mesure avant/apres a refaire une fois l'application passee en type **Jeu** : la creation de texture
doit depasser largement 490 Mio et le logo doit remplir la trame.

### 5.92 L'image du jeu arrive sur la console (mesure 2026-12-09, version 0.2.8.0)

Apres avoir borne le cache de textures (deux passes d'eviction, la seconde sans condition de
trame) et remplace une texture refusee par une texture de secours 1x1, **l'ecran de la console
affiche enfin le contenu du jeu** : l'ecran legal Rockstar avec la carte de Los Santos en fond.

| | avant (0.2.6) | apres (0.2.8) |
|---|---|---|
| pixels non noirs par trame | **335 / 921 600** | **467 690 / 921 600** |
| tirages abandonnes | 611 | **0** |
| erreurs wgpu | « Not enough memory left » | **0** |
| textures refusees | oui | **0** |

Le type d'application **n'a pas eu besoin d'etre change** : la console annonce toujours 512 Mio de
GPU dedie. La correction est cote code, pas cote budget accorde.

#### Ce qui reste, mesure et non maquille

L'image affichee est **agrandie d'environ 1,5x et recadree** : le texte legal est coupe sur le bord
droit (« …game manual an », « Code of Condu »). Or l'etat RSX montre que le jeu rend bien en
1280x720 :

```
cellVideoOutGetDeviceInfo -> 4 modes, first 1920x1080
cellVideoOutConfigure: res 0x2 format 0 aspect 0 pitch 5120     (5120 = 1280 x 4 octets)
rsx: draw #0 ... 1280x720 scissor 0,0-1280,720 vs 640.000 -360.000 0.500 off 640.000 360.000 0.500
```

Le mode video n'est donc pas la cause (l'hypothese 1080p est refutee deux fois : etat par tirage
identique a Wine, et pitch 5120 = 1280 pixels). Le recadrage vient de la **transformation des
sommets dans le miroir**, pas de la copie ni du mode.

Reste ouvert : ce recadrage, et le **grand triangle noir** present dans le coin haut-gauche (le
meme que sous Wine, donc un defaut partage et non specifique a la console).

### 5.93 L'image est conforme sur la console : deux causes, deux corrections (mesure 2026-12-09, 0.3.2.0)

Symptome final : l'ecran legal du jeu s'affichait **agrandi x2, ancre en haut-gauche**, texte coupe
a droite, avec une **diagonale** et deux moities de carte differentes. Deux causes independantes,
chacune corrigee et mesuree.

#### 1. Les primitives QUADS / STRIPS / FANS dans le miroir

Le miroir wgpu ne connait que POINT / LINE / TRIANGLE-LIST (WebGPU n'a ni strip ni fan) et
recevait l'index buffer **brut** avec la classe « triangle » : un strip de 4 sommets ne dessinait
qu'**un** triangle. C'est exactement la diagonale avec deux moities de carte, et la geometrie
(texte compris) projetee d'un cote.

Le chemin Vulkan, lui, n'a jamais eu ce defaut : il convertit les quads lui-meme
(`{i,i+1,i+2, i+2,i+3,i}`) et confie strips et fans au pilote comme vraies topologies.

Correction : conversion des indices **pour le miroir**, par famille, avec l'oscillation de winding
attendue (strip : `i,i+1,i+2` puis `i+1,i,i+2` ; fan : `0,i,i+1` ; quad : deux triangles).
Mesure : la trame du runtime passe de **467 690 a 907 432 pixels non noirs sur 921 600 (98 %)**,
la diagonale disparait.

#### 2. La mise a l'echelle 200 % des applications XAML sur Xbox

Documentation Microsoft, *How to turn off scaling* : « By default, applications are scaled to
**200%** for XAML and 150% for HTML apps. » Une appli XAML sur Xbox a donc une resolution
effective de 960x540, et un `SwapChainPanel` couvrant 1920x1080 physiques est compose **x2 ancre
en haut-gauche**. Mesure : le centre du texte legal (640 px dans la trame) tombait a **x≈1280**
a l'ecran au lieu de 960.

Correction, celle que la documentation donne pour XAML :

```cpp
bool ok = winrt::Windows::UI::ViewManagement::ApplicationViewScaling::
              TrySetDisableLayoutScaling(true);
```

#### Et la mise a l'echelle utile, faite par nous

Une fois le x2 systeme retire, une swapchain 1920x1080 correspond **1:1** a l'ecran, et c'est a
nous de mettre la trame 1280x720 a l'echelle : copie **bilineaire** plein cadre, coordonnees
calculees depuis le centre du pixel de destination
(`(x+0.5)*src_w/dst_w - 0.5`), donc centree, sans bord et sans recadrage.

#### Resultat mesure

| | valeur |
|---|---|
| centre du bloc de texte legal | **x = 959** (attendu 960) |
| largeur occupee par le texte | 1 410 px sur 1 920 |
| texte complet | oui, aucune ligne coupee |
| triangle noir | disparu |
| trame du runtime | 907 432 / 921 600 pixels non noirs |

**Lecon pour tout portage** : sur Xbox, avant de chercher une erreur de projection, verifier la
mise a l'echelle de layout (200 % pour XAML). Elle produit exactement les memes symptomes qu'un
viewport faux -- agrandissement et ancrage en haut-gauche -- et se corrige en une ligne.

### 5.94 Ce qui reste avant l'entree en jeu : la manette (constat 2026-12-09)

L'image est conforme (5.93), mais le jeu ne bougera pas tout seul : encore faut-il que la manette
arrive. Constat, a traiter au prochain tour.

Le runtime lit la manette dans `runtime/src/host_input.cpp` (branche Windows) par **XInput**
(`XInputGetState`, charge dynamiquement, boutons traduits en octets `cellPadGetData`). Or
**XInput n'existe pas dans une application UWP** : la DLL chargee dans le conteneur applicatif
n'aura pas `g_xinput`, et `poll_pad` restera muet -- sans erreur, ce qui est le pire des cas.

La manette, elle, est bien lue par la **coquille** (`Windows.Gaming.Input.Gamepad`, unite dans
`our_app.cpp`, `pad_thread`), mais sa sortie n'allait que vers le `TextBlock` de debug -- retire
quand l'ecran a ete rendu au jeu. Il faut donc la **pont** :

1. exporter du DLL une fonction `ps3base_uwp_set_pad(const uint16_t* words)` qui copie les quatre
   mots du format `cellPadGetData` dans un bloc lu par `poll_pad` ;
2. appeler cette fonction depuis `pad_thread` (une fois par sondage) avec l'etat du Gamepad ;
3. dans `poll_pad` (branche Windows), si le pont a publie des donnees, les renvoyer telles quelles
   au lieu d'interroger XInput.

**A verifier sur la console avant de coder** : le journal de la coquille disait
`pad: aucun evenement GamepadAdded`. Si la manette n'est pas annoncee dans l'application, la
correction est ailleurs (capacite ou mode de jeu) et non dans le pont. Mesure d'abord, comme
toujours.

### 5.95 Le passage en jeu fait perdre le peripherique D3D12 (mesure 2026-12-09, 0.3.2.0)

Menu atteint et **navigable a la manette** (valide par Maxime a la TV), « Start Game » lance le
chargement, le chargement est **rapide**, puis l'application **meurt au passage en jeu**.

#### Ce que dit le journal, sans relance

`LocalState\stderr.log` (le seul endroit ou wgpu parle) :

```
thread '<unnamed>' (584) panicked at src/lib.rs:605:5:
Error in wgpuQueueSubmit: Validation Error

Caused by:
  Parent device is lost
```

Le thread 584 est le **thread RSX**. Une panique Rust dans wgpu-native **aborte** le processus :
rien ne peut l'intercepter cote C++, d'ou la disparition seche (0 processus Grove apres coup).

Contexte immediat, lu dans `gowa.log` :

| instant | evenement |
|---|---|
| 194,5 s | dernier point de rendu : menu, 3 surfaces, 33 583 tirages |
| 221,9 s | **nouvelles cibles 128x128** creees par le jeu (color format 44, depth format 129) : debut du passage en jeu |
| 230,8 s | derniere ligne : stats audio (626 blocs), puis plus rien |

Aucune ligne `wgpu: ERROR`, aucun `texture refused`, aucun `out of memory` dans `gowa.log` :
l'erreur n'apparait que dans `stderr.log`, ce qui est un piege a retenir -- **un journal de
runtime vide en erreur ne prouve pas l'absence d'erreur**.

#### Ecart avec Wine, mesure

Sous Wine, la **meme** etape (chargement jusqu'en jeu) aboutit : la phase chargee est atteinte
(32 surfaces, 284 textures, 41,5 img/s cote Linux, ~4 img/s cote Wine). La perte du peripherique
est donc specifique a **D3D12 sur la console**, pas au portage ni au jeu.

#### Pistes, dans l'ordre

1. **memoire GPU** : 478,8 Mio de textures au moment du menu, plus les nouvelles cibles du monde ;
   la console en type Game annonce 8,69 Go de commit mais la memoire *dediee GPU* rapportee reste
   536,9 Mio. Abaisser le budget de textures (192 -> 96 Mio) est le premier essai a faire ;
2. **TDR / blocage GPU** : une perte de peripherique peut venir d'un submit trop long ; verifier
   le temps par trame au moment du passage (le journal donne 451,8 ms sur une trame a 213 s) ;
3. rendre le miroir **defensif** : ne plus soumettre quand une perte est detectable, pour
   transformer un abandon en image figee plutot qu'en disparition -- a concevoir, car l'API ne
   signale la perte qu'en paniquant.

### 5.102 Le cout d'un tirage grandit avec les objets wgpu vivants : le mesurer par etapes (mesure 2026-12-09)

**Symptome.** En jeu, la console tombe a ~0,1 image/s alors que le meme code sous Vulkan tourne a
60 img/s. Le cout du miroir par tirage n'est pas constant : il passe de 570 us a 1488 us en 30 000
tirages, et les `slowframe` montent de 3 s a 13 s. Un cout PAR TIRAGE qui grandit est un cout qui
depend de l'etat accumule, pas de la trame.

**Methode.** Quatre sondes emboitees, chacune n'ajoutant qu'un decoupage, jamais un changement de
comportement. Chaque sonde est ecrite dans `gowa.log` (LOG_INFO), jamais sur `stderr` : sur console
`stderr.log` reste a 0 octet.

1. `counters: ... pre-t0 N us (resize M us over K)` : le segment de `draw()` qui precede le premier
   point de mesure (balayage des textures, enregistrement dans l'anneau, `getenv`, et surtout le
   redimensionnement de cible). Il etait invisible et valait jusqu'a 4,2 ms par tirage.
2. `resize decomp:` flush / release / create / clear : `release` et `create` sortent a 10 ms et 25 ms
   au total sur 89 redimensionnements -- innocents. Tout est dans `flush` et `clear`.
3. `resize sub:` endpass / submit0 / relbuf / clearrec / clearsub : `endpass` 0 us, `submit0` 5 ms,
   `clearrec` 12 ms, et **`relbuf` 7,2 s, `clearsub` 8,3 s** : liberer des objets et soumettre coute,
   pas preparer.
4. `resize sub2:` ring / bg / buf / clearsubmit / clearrelcb : la boucle qui libere les
   **bind groups** prend 8,5 s a elle seule (95 ms par redimensionnement), le `QueueSubmit` du clear
   8,3 s ; les buffers de ring et les autres buffers sont a 3 us et 23 us.

**Ce que montre le comptage d'objets vivants** (`live objects:` toutes les 5 000 tirages) :

```
draws 20001  bindgroups  16  samplers 11  views 754   texcache 536 Mio
draws 30001  bindgroups 466  samplers 25  views 1036  texcache 536 Mio
draws 35001  bindgroups 641  samplers 25  views 1036  texcache 535 Mio
```

Les bind groups grimpent (16 -> 641) pendant que le nombre de textures, de vues et d'octets en
cache reste plat. Le miroir cree **un bind group par tirage** et ne le reutilise jamais ;
`release_frame_buffers()` les relache bien cote runtime (`frame_bg` retombe entre deux trames), mais
une trame dure 7 a 12 s, donc wgpu-core en garde des centaines referencer par les commandes
soumises jusqu'a ce que le GPU les termine -- et chaque `wgpuBindGroupRelease` puis chaque
`wgpuQueueSubmit` doit reparcourir cet ensemble.

**Contre-mesures qui innocentent les autres pistes** (meme banc, memes conditions) :

- budget textures 192 Mio contre 512 Mio : cout par tirage 2321 us contre 2219 us a 36 000 tirages,
  donc les textures ne sont pas la cause ;
- `sampler_for()` passait d'un balayage lineaire de tous les jeux de registres a un memo direct +
  une carte ordonnee (la forme que le chemin Vulkan utilise deja) : cout par tirage inchange ;
- `drop_views_of()` balayait toute la carte des vues a chaque eviction, il ne parcourt plus que la
  plage de la texture concernee : inchange ;
- `PipeKey` zero-initialise : les pipelines cessent d'etre recrees (`created` = taille du cache), et
  le debit ne bouge pas.

**La lecon transposable.** Quand un cout par tirage grandit, ne pas chercher dans le chemin du
tirage : compter les **objets vivants** (bind groups, buffers, encodeurs, vues) a intervalle fixe,
puis decouper le segment fautif jusqu'a la boucle. Ici, trois sondes ont suffi a deplacer la
question de « quel GPU rame » a « quel objet cree par tirage reste vivant ».

**Essai refute (0.8.15.0, mesure 2026-12-09).** Reutiliser un bind group par jeu de
textures/samplers avec des offsets uniformes dynamiques rend bien l'ensemble vivant plat (0 a 25
bind groups au lieu de 641), mais fait passer `tail-after-index` de **0,52 ms a 10,1 ms par
tirage** : sur ce backend, `SetBindGroup` avec offsets dynamiques coute vingt fois plus que de
creer un bind group neuf. Le port garde donc un bind group par tirage (0.8.16.0) ; la machinerie
de cache reste vide et documentee dans `wgpu_backend.cpp`.

Deux details qui ont coute un aller-retour chacun : `WGPU_WHOLE_SIZE` sur une liaison uniforme
donne la taille du buffer entier (64 Mio), au-dela de `maxUniformBufferBindingSize` -- le submit
echoue alors avec `BindGroup ... is invalid`, et c'est `stderr.log` qui le dit, pas `gowa.log` ;
et un `return` anticipe sur cache touche saute le bloc `counters`, donc les compteurs cessent
d'apparaitre sans qu'aucune erreur ne soit signalee -- placer les compteurs avant tout retour
anticipe.

**Prochaine mesure.** Vulkan natif tient 60 img/s avec le meme code (un bind group par tirage) :
la difference est donc dans `SetBindGroup` et l'allocation de descripteurs de **wgpu-hal dx12**.
C'est la que la prochaine mesure doit aller, pas dans le runtime.

---

### 5.101 Un `-O0` resté dans le cache se lit comme un probleme de GPU (mesure 2026-12-09)

Symptome : sur la console, le jeu tourne, affiche son interface, joue son, mais a **0,3 image par
seconde** au lieu de 60. Tout le reste semble sain : pipelines crees (84), textures (434), aucun
plantage, aucune erreur de validation.

#### La mesure qui tranche : l'horloge du jeu

Dans GTA San Andreas, **une minute de jeu dure une seconde reelle**. Deux captures du portail a
16 s d'ecart montraient l'horloge passer de 06:30 a 06:31 : le jeu avance donc ~16 fois trop
lentement. C'est un fait absolu, independant de toute instrumentation -- et il faut le preferer aux
compteurs internes, parce que `present_frame` peut etre appele des milliers de fois pour reafficher
**la meme image** sans qu'aucune image du jeu ne soit produite.

#### La cause

```
PS3BASE_GENERATED_OPT:STRING=-O0      # dans build-win/CMakeCache.txt
CMAKE_BUILD_TYPE=Release              # le reste du runtime etait bien en -O3
```

Tout le code du jeu recompile (83 unites de compilation) etait compile **sans optimisation**, alors
que le runtime, lui, etait en `-O3 -DNDEBUG`. Un facteur ~16 sur du code de jeu, c'est exactement
l'ecart `-O0` contre `-O2` -- et c'etait le facteur mesure.

#### La regle

**Verifier les options EFFECTIVES, jamais celles du `CMakeLists`.** Une valeur passee une fois sur la
ligne de commande reste dans le cache et gouverne tous les builds suivants. La lecture est immediate :

```sh
grep -E 'PS3BASE_GENERATED_OPT|CMAKE_BUILD_TYPE' build-win/CMakeCache.txt
grep -c 'FLAGS = -O0' build-win/build.ninja      # doit valoir 0
grep -m3 'FLAGS = ' build-win/build.ninja        # -O3 -DNDEBUG attendu
```

Si le cache est en cause, il faut **reconfigurer**, pas seulement recompiler :

```sh
cmake -S . -B build-win -DPS3BASE_GENERATED_OPT=-O2
cmake --build build-win -j4 --target ps3base_uwp
```

#### Ce que cela a coute

Des heures passees a chercher la cause cote GPU : sonde DRED (qui tuait l'application), attentes non
bloquantes, stand-in magenta, dummies d'unites, MSAA, `read_frame`, `bind_for`, poll par tirage. Tous
ces postes ont ete **mesures et innocentés** -- ce qui reste utile -- mais le coupable etait une
option de compilation.
### 5.100 LE JEU ATTEINT L'INTERIEUR DU MONDE sur la console (0.6.6.0, mesure 2026-12-09)

Pour la premiere fois, le jeu **entre dans le monde** sur la console de Maxime et **ne plante pas** :
l'horloge du jeu avance (06:30 -> 06:31), le HUD s'affiche (argent, icone du poing, radar avec le N),
**le son fonctionne**. Ce qui manque est le rendu du monde : l'ecran est rose/violet uni, avec
l'interface par-dessus.

Deux choses l'ont rendu possible, et les deux etaient necessaires :

1. **le type Game** (guide 5.98) : `CommitLimit` = 8,09 Go pendant l'execution, contre 3,09 Go en
   App. A noter : au repos le `CommitLimit` peut afficher une autre valeur -- il ne vaut que
   **pendant que l'application tourne** ;
2. **le retrait de la sonde DRED** : la sonde appelee a chaque scrutation de fence tuait
   l'application en 1,8 s, au milieu de `read_frame`, sans message. Essai A/B : meme runtime,
   wgpu avec la sonde -> mort en 1,8 s ; wgpu sans la sonde -> jeu en vie, en jeu.

Empreintes de la reference (a conserver) :

| element | md5 |
|---|---|
| paquet `grove-0.6.6.0-signed.msix` | `640209698da207cecbfe7bd7640be492` |
| `ps3base_uwp.dll` (runtime) | `76f692b0860cbfd3b2544b06810a658c` |
| `wgpu_native.dll` (sans DRED) | `a127e018e0466a03b7fdbeaab0667aa3` |

#### Le piege a retenir : une sonde de diagnostic peut tuer l'application

Une verification `GetDeviceRemovedReason()` par appel de fence, ajoutee pour diagnostiquer une perte
de peripherique, a rendu l'application **plus fragile que le defaut qu'elle devait expliquer**. Sur un
chemin appele des milliers de fois par seconde, un appel de diagnostic doit etre **hors du chemin
chaud** (un thread dedie qui interroge une fois par seconde, par exemple).

#### Ce qui reste a corriger

Le monde ne se dessine pas : ecran uni rose recouvert par l'interface. Piste principale, a verifier
par la mesure : la **passe plein ecran** (`fp 88f36af8`, texture 1280x960 de 4,7 Mio) qui recopie
l'image du monde pour le filtre de couleur du jeu. Si la source copiee est vide, non resolue ou dans
un mauvais format (canaux, sRGB, surface jamais resolue sur D3D12), on obtient exactement une teinte
uniforme sous l'interface. Comparaison a faire entre Vulkan natif (ou le monde s'affiche) et la
console, **a la meme passe**.
### 5.99 « Parent device is lost » peut n'etre qu'une memoire insuffisante (mesure 2026-12-09)

Symptome : au premier rendu du monde, `stderr.log` ne contient que

```
Error in wgpuQueueSubmit: Validation Error
Caused by:
  Parent device is lost
```

et la carte, elle, va bien : `ID3D12Device::GetDeviceRemovedReason()` repond **S_OK**, DRED vide ses
breadcrumbs sans rien trouver, aucun appel hote ne bloque, et le meme code atteint le monde sous
Vulkan. Le message designe donc un etat interne de wgpu, pas un evenement du pilote.

#### La chaine exacte, lue dans wgpu-core 29.0.3

```rust
// src/device/resource.rs
pub fn handle_hal_error(&self, error: hal::DeviceError) -> DeviceError {
    match error {
        hal::DeviceError::OutOfMemory | hal::DeviceError::Lost | hal::DeviceError::Unexpected => {
            self.lose(&error.to_string());   // <-- marque le device invalide
        }
    }
    DeviceError::from_hal(error)
}

fn lose(&self, message: &str) { self.valid.store(false, Ordering::Release); ... }
}

pub fn check_is_valid(&self) -> Result<(), DeviceError> {
    if self.is_valid() { Ok(()) } else { Err(DeviceError::Lost) }   // <-- "Parent device is lost"
}
```

**Consequence pratique** : une seule allocation refusee (`OutOfMemory`) suffit a faire passer le
device pour perdu, et **toutes** les soumissions suivantes echouent avec ce message trompeur. Les
symptomes observes (refus de textures au chargement, puis cette panique) sont donc la meme cause :
la memoire, pas le GPU.

#### Comment distinguer les deux cas, sans supposition

| observation | retrait reel du peripherique | memoire insuffisante |
|---|---|---|
| `GetDeviceRemovedReason()` | renvoie une erreur (HUNG, REMOVED, ...) | **reste S_OK** |
| DRED breadcrumbs | designe une operation GPU | aucun resultat |
| journal du runtime | rien de plus | `texture refused` / `Not enough memory left` |
| type d'application | indiferent | **decisif** (1 Go en App, 5 Go en Game) |

#### Ce qu'il faut faire

1. verifier le type d'application avant tout essai (guide 5.98) : en App, l'echec est garanti ;
2. borner le cache de textures et **degrader** (texture de secours) plutot que demander l'impossible :
   une allocation refusee ne coute pas un tirage, elle coute le device entier ;
3. instrumenter les refus d'allocation pour les nommer (taille demandee, budget courant), afin de
   dimensionner le budget sur la memoire reellement accordee.
### 5.98 Garder le type « Game » d'une installation a l'autre (limites memoire)

Sur Xbox en mode dev, une application UWP est traitee soit comme **App**, soit comme **Game**, et
cela change TOUT ce que le jeu peut obtenir :

| type | memoire disponible | consequences mesurees |
|---|---|---|
| App | 1 Go (limite de commit observee : 3,32 Go pour l'appareil) | refus d'allocation GPU, tirages
|     |     | abandonnes, arret brutal et muet |
| Game | 5 Go (limite de commit observee : 8,09 Go) | les memes textures passent |

#### Le piege qui a coute une soiree de mesures

Le type **n'est pas conserve** par les reinstallaitions faites a la main : il est attache au paquet
installe, et une reinstallation le ramene a « App ». Plusieurs essais ont donc ete mesures dans le
mauvais regime sans que personne ne s'en apercoive, et les arrets observes ont ete imputes a tort au
moteur graphique.

**Toujours verifier le type effectif, jamais le supposer.** La mesure est immediate et sans console :

```sh
curl -sk 'https://<console>:11443/api/resourcemanager/systemperf' | python3 -c \
"import sys,json;d=json.load(sys.stdin);print(round(d['CommitLimit']*4096/2**30,2),'Go')"
# ~3,3 Go -> type App     ~8,1 Go -> type Game
```

#### Ce qui fait qu'une installation arrive directement en Game

Activer le reglage du systeme `DefaultUWPContentTypeToGame` : a partir de la, **toute nouvelle
installation** est enregistree comme jeu, sans geste manuel. C'est la solution durable.

Sinon, en attendant, le geste manuel sur la console : Dev Home -> **Games & apps** -> la fiche de
l'application -> bouton **Affichage** -> **App details** -> regler le type sur **Game**.

#### Regle d'essai

Apres CHAQUE installation : relire le `CommitLimit` et le noter dans le compte rendu. Une mesure
faite en type App ne dit rien du rendu.
### 5.97 « Parent device is lost » : demander la raison a D3D12 (outil DRED)

Symptome mesure sur une Series X : l'application meurt au premier rendu du monde avec, dans
`stderr.log`, la seule ligne `Error in wgpuQueueSubmit: Validation Error / Caused by: Parent
device is lost`. Aucune erreur de validation en amont, aucune ligne dans le journal du runtime,
et tous les appels hote rendent la main en dizaines de millisecondes.

Quatre suppositions ont ete refutees par la mesure, dans cet ordre : viewport demesure (le
vidage montre `0,0 1280x720`, ciseau exact), boucle de shader (les shaders de fragment exportes
n'ont aucun `OpLoopMerge`), taille de texture declaree fausse, attente bloquante du peripherique.

Conclusion de methode : **ne pas deviner, demander a l'API**. D3D12 expose exactement ce qu'il
faut, sans debogueur.

#### L'outil

`tools/xbox/wgpu-dred/patch-wgpu.sh <dossier wgpu-native>` copie `wgpu-hal` depuis le registre
cargo, ajoute le module `dred.rs`, branche deux appels et declare un `[patch.crates-io]`.

- `enable_dred()` avant la creation du device : `D3D12GetDebugInterface` ->
  `ID3D12DeviceRemovedExtendedDataSettings`, puis `SetAutoBreadcrumbsEnablement(FORCED_ON)` et
  `SetPageFaultEnablement(FORCED_ON)`. **Cela ne peut pas etre fait apres la creation du device** :
  c'est la raison pour laquelle il faut patcher wgpu-hal et non le runtime ;
- `report_if_lost()` juste apres `ExecuteCommandLists` : `GetDeviceRemovedReason()` puis, si le
  device expose `ID3D12DeviceRemovedExtendedData`, `GetAutoBreadcrumbsOutput()` (file concernee,
  nombre d'operations completees, operations autour du point d'arret avec leur nom) et
  `GetPageFaultAllocationOutput()` (adresse fautive et allocation concernee).

Le module n'ajoute aucune dependance : il utilise la crate `windows` deja presente dans
wgpu-hal 29.

#### Lecture du resultat

| code rendu | ce que cela veut dire | ou chercher |
|---|---|---|
| `DEVICE_HUNG` | une operation GPU depasse son delai | l'operation DRED autour du point d'arret |
| `INVALID_CALL` | une commande malformee | l'etat ou la ressource du dernier tirage |
| `PAGE_FAULT` | acces memoire GPU invalide | l'allocation nommee par DRED |
| `DEVICE_REMOVED` / `DRIVER_INTERNAL_ERROR` | pilote ou carte | la version du pilote de la console |

Journal attendu des le demarrage : `dred: forced ON (breadcrumbs + page faults)`, puis a la
perte : `dred: device lost at queue submit: ... -- DEVICE_HUNG (...)`.

#### Compilation de wgpu-native (recette utilisee)

```sh
export PATH=/root/.cargo/bin:$PATH
export RUSTUP_TOOLCHAIN=1.93
export LIB='/workspace/xwin/crt/lib/x86_64;/workspace/xwin/sdk/lib/ucrt/x86_64;/workspace/xwin/sdk/lib/um/x86_64'
export CARGO_TARGET_X86_64_PC_WINDOWS_MSVC_LINKER=lld-link
export BINDGEN_EXTRA_CLANG_ARGS_x86_64_pc_windows_msvc='--target=x86_64-pc-windows-msvc \
  -isystem /workspace/xwin/crt/include -isystem /workspace/xwin/sdk/include/ucrt \
  -isystem /workspace/xwin/sdk/include/shared -isystem /workspace/xwin/sdk/include/um'
export RUSTFLAGS='-C target-feature=+crt-static'
cargo build --release --target x86_64-pc-windows-msvc --no-default-features \
  --features dx12,wgsl,spirv --lib
```

Piege : `export RUSTFLAGS='+crt-static'` echoue avec `multiple input filenames provided`, parce
que rustc recoit `+crt-static` comme nom de fichier. La forme correcte est
`-C target-feature=+crt-static`.
### 5.96 Le banc de test : conduire le jeu depuis le portail (valide 2026-12-09)

Sans personne devant la console, un essai ne mesure rien : un build laisse sur l'ecran legal ne
prouve aucun changement. Le runtime sait donc **rejouer un script d'appuis lu dans un fichier**,
reecrit a chaud depuis le portail.

#### Le mecanisme

`PS3BASE_VPAD_FILE=<chemin>` : meme syntaxe que `PS3BASE_VPAD_SCRIPT`, mais le fichier est
**relu a chaque changement** (verification quatre fois par seconde) et rejoue depuis cet instant.
Les temps sont donc relatifs a la derniere ecriture, ce qui permet d'enchainer les phases :
ecrire un script pour franchir l'ecran legal, puis un autre pour le menu, sans relancer le jeu.
La vraie manette continue de fonctionner : le script **ajoute** des appuis, il ne remplace rien.

Sous UWP, le chemin est pose par l'entree : `LocalState\vpad.txt`. Pour l'ecrire :

```sh
# jeton anti-CSRF du portail
curl -sk -c /tmp/cj.txt 'https://<console>:11443/api/app/packagemanager/packages' -o /dev/null
TOK=$(awk '/CSRF-Token/{print $7}' /tmp/cj.txt | tail -1)
printf 'cross@26:0.5,cross@40:0.5,cross@54:0.5' > /tmp/vpad.txt
curl -sk -b /tmp/cj.txt -H "X-CSRF-Token: $TOK" -X POST \
  "https://<console>:11443/api/filesystem/apps/file?knownfolderid=LocalAppData&packagefullname=<paquet>&path=%5C%5CLocalState&filename=vpad.txt" \
  -F 'file=@/tmp/vpad.txt'
```

Controles a faire dans `gowa.log` (sinon on ne mesure rien) :

```
I input: poll_pad: first call
I input: reload_script_file: first call, PS3BASE_VPAD_FILE='Q:\Users\...\LocalState\\vpad.txt'
I input: vpad: reading '...' (51 bytes)
I input: vpad file: cross at 26.00s for 0.50s
I input: vpad file reloaded: 4 presses
```

#### Ce qui a coute trois essais : `%s` dans `swprintf`

Symptome : le journal ne contenait **aucune** ligne `vpad` et la variable valait `Q\vpad.txt`,
c'est-a-dire le lecteur et tout le dossier **disparus**, avec `GetLastError 3` (chemin introuvable)
pour un fichier bien present.

Cause : dans la bibliotheque C de Microsoft, `%s` d'un `swprintf` attend une chaine **etroite**.
Passer la chaine large `writable_dir` fait interpreter ses octets comme du texte etroits, d'ou la
troncature au premier octet nul. Il faut `%ls`.

```c
swprintf(vpad, 1024, L"%ls\\vpad.txt", writable_dir);   /* %ls, jamais %s */
```

Lecon de methode : trois sondes (premier appel de `poll_pad`, valeur vue de la variable, code
d'erreur a l'ouverture) ont designe la cause en **un** essai, apres trois essais ou l'on ne
pouvait que constater l'absence de ligne. Instrumenter d'abord, corriger ensuite.

#### Regle d'essai

Un essai = le banc + **un seul** changement. Le banc doit etre present dans **tous** les builds
d'essai, sinon l'essai ne mesure rien. Chaque version installee = un commit + une compilation
nouvelle + l'empreinte md5 de la DLL dans le compte rendu, avec les captures de l'etape atteinte
(derniere image = preuve).

### 5.113 Identite et empaquetage tracable (11 decembre 2026)

Cause : un paquet annonce 0.8.226 contenait en fait la DLL 0.8.206 (md5 identiques
`fba1bc1a`), et des stages ont ete copies a la main ; plusieurs essais ont ete perdus a ne
pas pouvoir nommer le binaire teste. Regles, desormais appliquees par l outillage :

- la DLL et la coquille sont **construites depuis un commit** ; un worktree sale est refuse ;
- l identite `<commit>-<date>` est compilee dans les deux binaires. Le runtime expose
  `ps3base_build_id()` et ecrit `I build: id <commit>-<date>` en **premiere ligne** de
  `gowa.log` ; la coquille affiche `DLL <commit8> SH <commit8>` dans l overlay (sous le
  compteur) et l ecrit dans `grove-start.log` ;
- le paquet contient `MANIFEST.txt` (version, commits, date, md5 DLL/coquille/EBOOT) ;
- un md5 de DLL deja enregistre sous un **autre** commit est refuse ;
- apres installation, `tools/xbox/package.sh --verify` relit la premiere ligne de
  `gowa.log` et refuse le test si elle ne correspond pas au MANIFEST ;
- une ligne par paquet dans `docs/xbox/VERSIONS.md` du depot du jeu.

Forme mesuree (bac `gta-xbox-win`, le 11/12) :

```sh
# local (git) : manifese et archive du commit, refuses si le worktree est sale
tools/xbox/package.sh --emit-manifest <commit>
tools/xbox/package.sh --emit-archive  <commit> /tmp/src.tgz

# bac : construit la DLL et la coquille depuis ces archives, empaquette et signe
tools/xbox/package.sh --version 0.8.246.0 \
  --dll-commit <commit> --dll-archive http://<poste>:8899/src.tgz --dll-manifest /tmp/src.man \
  --shell-commit <commit2> --shell-archive http://<poste>:8899/shell.tgz --shell-manifest /tmp/shell.man \
  --out /workspace/out246

# apres installation + lancement
tools/xbox/package.sh --verify --package-full <PackageFullName> \
  --manifest /workspace/out246/clone/MANIFEST.txt
```

Le binaire 0.8.206 reste la reference saine ; il ne lit pas les sticks du fichier vpad
(ajoutes en 0.8.228), donc le mouvement scripte exige un runtime reconstruit sain.

### 5.115 Cache de bind groups borne (0.8.249)

Mesure : 4 728 groupes vivants et 0 detruit en 235 s ; le cache ne perdait jamais une
entree et chaque eviction de texture vidait tout le cache. 0.8.249 borne le cache
(`PS3BASE_WGPU_BG_CACHE_MAX`, 2048 par defaut) avec une eviction LRU a la frontiere de
trame ; les groupes evinces rejoignent la file de generations (liberation differee) et le
tampon ring fait partie de la cle (un groupe cree avec un ring A ne sert plus avec un B).
Compteurs justes : `n_obj_buffer` ne compte plus une reprise de pool comme une creation.
Paquet 0.8.249, DLL 186cb6e8 : image propre validee a la TV par Maxime.

### 5.117 Peau de CJ bleue : `texel_to_float` B8G8R8A8 (0.8.253)

La peau de CJ etait la seule bleue (R/B mesure 0,62-0,80 ; les autres personnages 2,35-3,06,
G inchange). Cause : les textures lineaires RSX 0x85 (A8R8G8B8) sont decodees par
`texture_decode` en B,G,R,A (SWAP32), mais `texel_to_float` les lisait dans l ordre en les
etiquetant R,G,B,A ; la texture RGBA8 uploadee avait donc R et B echanges. Les textures BC
passent par `decode_bc`, qui produit deja du R,G,B,A nomme -> seuls les personnages/textures
lineaires (CJ, compose par player.img) etaient touches. Correction : `out[0]=p[2]`,
`out[2]=p[0]` (composantes nommees, comme la vue Vulkan B8G8R8A8), une branche, BC intacts.
Preuve : capture en jeu apres 0.8.253, R/B de la peau 2,20 (brun) contre 0,62-0,80 avant.

### 5.116 `frontFace` non inverse : sol et personnages repares (0.8.251)

Symptomes TV : personnages transparents (les yeux de CJ visibles a travers le crane vu de dos),
sol souvent invisible, murs/vegetation corrects. Cause : depuis 0.8.72 le backend WebGPU
inversait `frontFace` pour « compenser » le flip Y du decompilateur VP. Mais la face avant se
decide sur l'aire signee en coordonnees **framebuffer** : le flip du shader est exactement
annule par le viewport WebGPU (y vers le bas), donc les sommets framebuffer et le winding sont
identiques au chemin Vulkan. L'inversion jetait les faces avant des draws a cull actif -- sol
horizontal vu du dessus et crane des personnages -- et retournait aussi `gl_FrontFacing`.

Correction : `ps.frontFace = k.cw ? WGPUFrontFace_CW : WGPUFrontFace_CCW` (valeur Vulkan),
une ligne dans `wgpu_backend.cpp`. Prouve par un test CPU de winding (sommets framebuffer et
aire signee identiques a Vulkan), par la spec WebGPU/Vulkan (meme formule d'aire framebuffer)
et par la TV : Maxime ne voit plus de personnage transparent et le sol est visible (0.8.251,
DLL aab2b8c8). Reste : peau de CJ bleue (R/B), traitee separement.

### 5.114 Magenta d entree en jeu : le releve texture_offset/main deplace (0.8.207), corrige

Mesure du 11/12 sur la console, une variable a la fois :

- 0.8.240 (DLL source 226 + coquille sans enregistreur) : magenta des l entree en jeu ;
- 0.8.239 (binaire 206 + coquille enregistreur) : rue saine plus de 10 min ;
- 0.8.245 (DLL 232 **avec seulement le releve `texture_offset/texture_main` remis au
  site 206**) : **rue avec HUD, saine** -- tout le reste identique a la 232 magenta.

Cause : la 0.8.207 avait deplace ce releve plus haut dans `rsx_renderer.cpp` (tableaux
`mir_tex_*`) pour economiser un releve de registres. L offset de la surface cible n etait
plus celui du moment du draw : la copie plein ecran retombait sur la texture magenta.
La correction (0.8.246/0.8.247) remet `texture_regs(tu)` au site d origine ; les tableaux
`mir_tex_*` restent remplis mais ne sont plus la source. Le paquet 0.8.248 est le premier
produit par `package.sh` avec identite verifiable, enregistreur et sticks.

## 6. Etape 3 -- voir le binaire Windows tourner sous Wine

Le binaire de l'etape 2 ne fait rien de graphique : c'est un programme de test. On le lance
quand meme, parce que c'est la premiere fois que du code de ce depot s'execute sous Windows.

```sh
export WINEPREFIX=$HOME/.wine-xbox
wineboot -i                       # premier lancement seulement
WINEDEBUG=-all wine build-win/platform_contract.exe
```

Ce qu'on doit voir : `ok: 18 checks`, et rien d'autre. Wine bavarde sur `XDG_RUNTIME_DIR` et
sur l'absence de driver graphique : ce n'est pas une erreur de notre cote, le programme de
test n'ouvre pas de fenetre.

Les douze programmes de test doivent passer. Sorties attendues (mesurees le 2026-12-08) :

```
platform_contract       ok: 18 checks
memory_map              vm: guest base ... (backing: os)        [rc 0]
memspace                vm: guest base ... (backing: os)        [rc 0]
write_paths             blockwatch: host: write_paths.exe+0x... [rc 0]
lock_counter            vm: guest base ...                      [rc 0]
reservation_increment   8 checks, 0 failures
reservation_line        7 checks, 0 failures
guest_spinlock          3 checks, 0 failures
stack_budget            ok: 9 checks
lv2_clock               ok: 5 checks
fiber_stack             ok: 7 checks
cellfiber_contract      (aucune sortie = succes)
```

### 6.1 Le rendu sous Wine : vkd3d-proton

Le jour ou le runtime rend en **D3D12** (et non en Vulkan), Wine a besoin de
**vkd3d-proton**, qui implemente D3D12 au-dessus de Vulkan. Sans lui, le programme s'arrete a
la creation du peripherique avec `DXGI_ERROR_UNSUPPORTED` -- ce qui ressemble a un probleme de
pilote et n'en est pas un.

```sh
VKD3D_VER=2.14
curl -L -o /tmp/vkd3d.tar.zst \
  https://github.com/HansKristian-Work/vkd3d-proton/releases/download/v$VKD3D_VER/vkd3d-proton-$VKD3D_VER.tar.zst
tar --zstd -xf /tmp/vkd3d.tar.zst -C /tmp
cp /tmp/vkd3d-proton-$VKD3D_VER/x64/*.dll "$WINEPREFIX/drive_c/windows/system32/"
WINEDLLOVERRIDES="d3d12=n,b" wineboot -u
```

L'override `d3d12=n,b` est la partie qui compte : sans lui, `d3d12.dll` reste celui de Wine,
qui est un talon.

Puis, avec un ecran :

```sh
Xvfb :99 -screen 0 1280x720x24 &
DISPLAY=:99 tools/xbox/run-wine.sh --config monjeu.env \
           --exe build-win/ps3base.exe --seconds 120 --frames /tmp/frames
```

Ce qu'on doit voir : le processus **survit** a `--seconds` (code 124 de `timeout`, que le
script traduit en succes), le journal du runtime annonce `gpu: ...`, et le compteur d'images
augmente. Une sortie avant la fin est un echec, et le journal dit ou.

Ce que Wine ne prouve pas : ni la cadence, ni la memoire, ni la disponibilite du GPU de la
console. Il prouve que le chemin Windows s'execute et dessine.


### 6.2 Ce que le premier lancement Windows montre (mesure 2026-12-08)

Commande, telle qu'elle a ete executee dans un bac a sable Harbor (Debian 13, Wine 10, RX 6600) :

```sh
export WINEPREFIX=$HOME/.wine-gta WINEDEBUG=-all DISPLAY=:0
cd <runtime>/build-win
PS3BASE_DISC_DIR='Z:/workspace/disc' PS3BASE_LOG=info \
GOWA_AUTOPAD='cross@20:1.0,cross@23:1.0,cross@26:1.0' \
  wine ps3base.exe --no-launcher
```

`Z:` est la racine Unix vue par Wine ; un chemin POSIX passe a un binaire Windows ne resout
pas. `GOWA_AUTOPAD` (dans `hle/cellPad.cpp`, donc independant de la plateforme) est ce qui
pilote le jeu sans manette : c'est lui qui traverse les menus jusqu'a la partie.

Ce qu'on doit voir dans le journal :

```
vfs: disc Z:/workspace/disc (BLES02219 01.00)
gpu: Vulkan presenter on AMD Radeon RX 6600 (RADV NAVI23), swapchain 1219x686
main: GOWA-pc: 9 images, 22703 functions, 361 imports, 781 exports
rsx: flip 901 (buffer 0) worst 24.4 ms, >50ms 0, >100ms 0
```

Mesure : **~35 a 45 images/s** (901 flips en 26 s ; plus de 4000 en 87 s), sans erreur du
runtime. Le binaire Windows du port execute donc le jeu sur la carte, sous Wine.

**L'image, elle, se capture autrement** : les trames ecrites par `PS3BASE_DUMP_FRAMES` sont
noires (binaire Windows **et** binaire Linux du meme jeu : artefact deja consigne par le fil
performance, pas une regression Windows), mais une capture d'ecran sous **Xvfb + lavapipe**
montre le jeu — ecran de chargement, cinematique, monde 3D. Recette exacte en 6.3. Pour le cas
GTA, les trois images sont dans le depot du port : `docs/xbox/04-preuves.md`.


### 6.3 Voir l'image : ce qui marche et ce qui ne marche pas (mesure 2026-12-08)

Trois chemins ont ete essayes pour prouver visuellement que le binaire Windows dessine :

| chemin | resultat |
|---|---|
| `PS3BASE_DUMP_FRAMES` (le tampon invite) | **noir** dans nos deux bac a sable, pour le binaire Windows **et** pour le binaire Linux du meme jeu : artefact deja consigne par le fil performance du port, pas une regression |
| capture de la fenetre sous `DISPLAY=:0` (Weston) | `BadMatch` / `xwd` vide : le compositeur ne donne pas l'image |
| **capture de l'ecran sous Xvfb + lavapipe** | **fonctionne** : image non noire, contenu qui evolue (chargement, cinematique, jeu) |

La recette qui marche, telle qu'executee :

```sh
Xvfb :99 -screen 0 1280x720x24 &
export DISPLAY=:99 VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
# lancer le jeu (ici le binaire Windows sous Wine), attendre 30-90 s
import -display :99 -window root /tmp/shot.png      # ImageMagick
```

Ce que lavapipe ne mesure pas : la cadence. Le compteur affiche ~9 images/s en logiciel. La
cadence reelle se lit sur le compteur de flips du runtime, sur la carte (`gpu: Vulkan presenter
on ... RADV ...`, lignes `rsx: flip N`).

Regle d'exploitation : **une seule instance de jeu par prefixe Wine a la fois**. Deux runs qui
partagent `WINEPREFIX` se bloquent l'un l'autre (observe : le second reste a 0,5 s de journal
avec 0 % de CPU).

## 7. Etape 4 -- la couche UWP

C'est la partie que Win32 ne donne pas. Trois elements, et rien d'autre ne depend de la
console :

1. **La fenetre** : un `SwapChainPanel` XAML, et non `CoreWindow`. Mesure du 2026-12-08 :
   `webgpu.h` ne connait pas `CoreWindow`, mais l'extension `wgpu.h` de la release
   wgpu-native v29.0.1.1 declare **`WGPUSurfaceSourceSwapChainPanel`**
   (`WGPUSType_SurfaceSourceSwapChainPanel = 0x00030009`, champ `panelNative`, un pointeur
   `ISwapChainPanelNative`), et la DLL l'implemente (`CreateSwapChainForComposition` et
   `ISwapChainPanelNative::SetSwapChainResizeBuffers` figurent dans ses symboles). Le
   `SwapChainPanel` est une API UWP, disponible sur Xbox : la presentation ne demande donc
   **aucun patch de wgpu**.
2. **Les entrees** : `Windows.Gaming.Input.Gamepad` (manette, y compris sur Xbox), plus les
   evenements du panneau (ou `CoreWindow`) pour clavier et souris.
3. **Les fichiers** : plus de `/dev_bdvd` ; les donnees sont dans le paquet
   (`Windows.ApplicationModel.Package.Current.InstalledLocation`) ou dans
   `ApplicationData.Current.LocalFolder`.

Le squelette correspondant vit dans `runtime/src/platform/uwp.cpp` (`runtime/uwp.h` +
`runtime/uwp_host.h`), garde par
`PS3BASE_UWP` : il **n'a pas ete compile ici** (ni MSVC ni en-tetes WinRT dans ce bac a sable),
et c'est ecrit dans son en-tete. La premiere compilation sur un Windows corrigera les details
d'API ; le contrat, lui, est celui decrit ci-dessus. Reste a brancher dans le presenter :
quand `PS3BASE_UWP` est defini, la surface wgpu se cree avec
`WGPUSurfaceSourceSwapChainPanel` (`panelNative = ps3base::uwp::swapchain_panel_native()`) au
lieu de `WGPUSurfaceSourceWindowsHWND`, et la boucle appele `ps3base::uwp::pump_messages()`.

SDL3 ne peut pas servir ici : son support WinRT/UWP a ete supprime en 2024
([PR #10731](https://github.com/libsdl-org/SDL/pull/10731)). La couche fenetre/entrees du
runtime est donc a ecrire pour l'UWP, derriere la meme interface que les autres hotes.

**Etat au 2026-12-08 : ecrite, non compilee.** `runtime/src/platform/uwp.cpp` implemente les
quatre coutures (panneau, dispatcher, manette, dossiers) ; `runtime/include/runtime/uwp.h` porte
le contrat et `uwp_host.h` les appels de l'hote. Aucun compilateur MSVC ni en-tete WinRT
n'existe dans le bac a sable de developpement, donc la premiere compilation sur un Windows est
attendue avec de petites corrections. Le chemin Win32 reste la reference de ce que la couche
doit fournir (`runtime/src/gpu/presenter.cpp`, `CreateWindowExW` + `VK_KHR_win32_surface`).

### 7.1 Un miroir n'est pas un renderer : ce qu'il reste a extraire (mesure 2026-12-08)

Le backend wgpu tourne **a cote** du renderer Vulkan et consomme ce que celui-ci a deja calcule
(sommets, indices, uniforms, textures decodees). C'est ce qui rend la comparaison honnete — et
c'est aussi ce qui l'empeche de servir seul sur la console, ou Vulkan n'existe pas.

Verifie sur la branche web : son mode sans renderer (`PS3BASE_NO_RENDERER`,
`rsx_no_display.cpp`) **n'appelle pas wgpu une seule fois**. Le miroir n'a donc jamais ete un
renderer autonome.

Ce qui manque, en une phrase : **la production des donnees de tirage sans Vulkan**. Le decodage
RSX et la preparation d'etat vivent dans `rsx_renderer.cpp`, cote Vulkan. Le travail est
d'extraire cette preparation dans une structure neutre (par exemple `gpu::DrawState`), produite
par le decodage et consommee par l'un ou l'autre backend. Le miroir a deja la creation de
pipelines, les bind groups et les envois de tirage : c'est un refactor, pas une reecriture.

### 7.2 Le budget memoire, a verifier avant la console (mesure 2026-12-08)

La console accorde **1 Go** en mode application. Mesure du jeu sous Wine, echantillons sur 40 s :

| grandeur | valeur |
|---|---|
| memoire residente (RSS) | **~310 Mo**, stable |
| espace d'adressage reserve | ~11,1 Go (virtuel, jamais commite) |

Un jeu PS3 tient dans 256 Mo de XDR et 256 Mo de GDDR3 : la reservation est virtuelle, donc sans
effet sur la limite. A verifier tout de meme sur la console, ou l'overhead de Windows remplace
celui de Wine. La commande, generique :

```sh
# sous Linux/Wine : lire la memoire du processus du jeu
ps -eo rss,vsz,comm --sort=-rss | grep -E 'Host main|<jeu>' | head -1
```

### 7.3 Presentation : la surface est branchee (mesure 2026-12-08)

Le backend wgpu sait maintenant **presenter**, pas seulement capturer : la surface est creee
**avant** la demande d'adaptateur (une surface n'est utilisable qu'avec un adaptateur qui la
connait), configuree en `BGRA8Unorm` quand la cible a ce format, et une fonction `present_frame()`
ferme la frame, copie la cible dans l'image de chaine de permutation et presente. Deux hotes :

- `PS3BASE_WGPU_PRESENT=1` sur Windows de bureau : surface `WGPUSurfaceSourceWindowsHWND`,
  construit sur le HWND du presenter (`gpu::native_window()`, desormais expose cote Windows) ;
- `PS3BASE_UWP` : surface `WGPUSurfaceSourceSwapChainPanel` sur le panneau XAML.

Mesure : `wgpu: presenting, surface format 27 (2 formats)` — la surface se configure. Le run
s'arrete ensuite vers 15 s sous Wine + lavapipe : presenter sur cette pile ne tient pas la boucle.
C'est l'environnement, pas un defaut du port — a re-tester sur un Windows ou sur la console.

**Effet de bord utile, mesure** : la frame est maintenant soumise a chaque present (avant, rien
n'etait soumis sans capture, et l'encodeur grossissait a travers les frames). Le chemin par
defaut reste bon : 421 flips en 15 s, captures ecrites, `wgpu_000150.ppm` avec du contenu
(moyenne 1029).

## 8. Etape 5 -- le paquet

Tout se fait **sous Linux** : `package.sh` prepare le dossier puis le manifeste, le **MSIX SDK**
de Microsoft fabrique le paquet, `osslsigncode` le signe.

```sh
pip install pymsix
MSIX_BIN=$(. python3 -c 'import msix,os;print(os.path.join(os.path.dirname(msix.__file__),"bin"))')
chmod +x $MSIX_BIN/makemsix
MSIX_PACK=$MSIX_BIN/makemsix LD_LIBRARY_PATH=$MSIX_BIN XBOX_CERT_PASSWORD=... \
  tools/xbox/package.sh --config monjeu.env --binary build-win/ps3base.exe \
                         --out dist --sign moncertificat.pfx
```

Le manifeste genere est dans `dist/stage/AppxManifest.xml` : identite (`XBOX_PACKAGE_NAME`,
`XBOX_PUBLISHER`, `XBOX_VERSION`), `Windows.Universal` en `MinVersion 10.0.19041.0`, aucune
capacite, et **pas** de `runFullTrust` (refuse sur Xbox).

**Mesure du 2026-12-08** : `makemsix pack` produit le paquet (avec `AppxBlockMap.xml` —
`LfhSize` et empreintes par bloc — et `[Content_Types].xml`), `osslsigncode` ajoute
`AppxSignature.p7x`, et `osslsigncode verify -CAfile cert.pem` repond **Succeeded**. Ce qui
reste a valider sur la console : que le paquet y soit accepte (il faut une vraie application
UWP dedans) et que le certificat y soit installe.

### Le certificat

```sh
openssl req -x509 -newkey rsa:2048 -sha256 -days 3650 -nodes \
  -keyout monjeu.key -out monjeu.cer -subj "/CN=MonJeu" -addext "extendedKeyUsage=codeSigning"
openssl pkcs12 -export -out monjeu.pfx -inkey monjeu.key -in monjeu.cer -passout pass:"$CERT_PASSWORD"
```

Le certificat (ou son .cer) s'installe sur la console : sans lui, l'installation echoue en
`0x80073CF0`. La verification d'un paquet signe exige ce certificat comme racine :
`osslsigncode verify -CAfile monjeu.cer -in paquet.msix`.

### La voie Windows, pour la trace

`makeappx.exe` + `signtool.exe` restent utilisables (le script les prend s'ils sont la), mais
**ne tournent pas sous Wine** : mesure, Wine 10 comme Wine 11, `Rtl*GenericTableAvl` est un stub
de ntdll et `makeappx` sort en code 1 sans message. C'est cette impasse qui a mene au MSIX SDK.

### 8.1 Le paquet du vrai binaire, fabrique sous Linux (mesure 2026-12-08)

Avec le binaire reel du jeu (108 274 092 octets, le build Windows du port), la chaine Linux
produit :

```
xbox-package: packed with the MSIX SDK: dist/....msix
xbox-package: signed with osslsigncode
== package: dist/local.privategrove.sanandreas-0.1.0.0-x64.msix
```

| grandeur | valeur |
|---|---|
| paquet signe | **25 867 680 octets** (24,7 Mo, compresse depuis 108 Mo) |
| contenu | `ps3base.exe`, `Assets/icon.png`, `Assets/splash.png`, `AppxManifest.xml`, `AppxBlockMap.xml` (121 202 octets), `[Content_Types].xml`, `AppxSignature.p7x` |
| verification | `osslsigncode verify -CAfile cert.pem` -> **Succeeded** |
| sha256 du paquet | `b7a6d281…a5f4258` |

Ce que cela prouve : la chaine de paquet fonctionne sur le vrai binaire, sans Windows. Ce que
cela ne prouve pas : que le paquet demarre sur la console — le binaire dedans est un executable
de bureau Win32, pas une application UWP ; l'entree `App` du manifeste ne l'activera pas.

Piege trouve en le faisant (corrige dans les quatre scripts) : en `sh` POSIX, `. config.env`
cherche le fichier dans `PATH` quand le nom n'a pas de barre oblique, meme s'il est dans le
repertoire courant. Les scripts resolvent maintenant le chemin du fichier de configuration en
absolu avant de le charger.

### Mode « jeu » (5 Go) contre mode « application » (1 Go)

Un paquet sideloade est une **application** : 1 Go de memoire et une part du GPU. Le mode jeu
(5 Go, GPU entier) passe par le *Xbox Live Creators Program*, donc par une identite de magasin
et une soumission. Pour un usage prive, on vise 1 Go et on mesure ; le jour ou ce n'est pas
tenable, la decision se prend avec le chiffre en main.

## 9. Etape 6 -- deployer et lancer

```sh
# 1. lecture seule : la console repond-elle, et ou en est-elle ?
tools/xbox/deploy.sh --check --config monjeu.env --host <ip>

# 2. installation (modifie la console)
tools/xbox/deploy.sh --config monjeu.env --host <ip> \
                     --package dist/monjeu-1.0.0.0-x64.msix --cert monjeu.cer

# 3. lancement (AUMID calcule depuis les paquets installes)
tools/xbox/deploy.sh --launch --config monjeu.env --host <ip>
```

Sans authentification, comme sur la console de test : rien de plus a fournir. Avec
authentification : `--user <nom>` et `XBOX_DEVICE_PASSWORD` (jamais en argument).

**Ce que le portail d'une Series X a repondu, mesure le 2026-12-08** (et ce que le script fait
maintenant) :

| ce qu'on croyait | ce qui se passe vraiment |
|---|---|
| le jeton CSRF vient de `GET /api/auth/csrf-token` | cet endpoint **n'existe pas** (404) ; le jeton est un **cookie** pose par un GET sur `/api/app/packagemanager/packages`, et il doit etre envoye **deux fois** : `Cookie: CSRF-Token=...` **et** `X-CSRF-Token: ...`. Un seul des deux -> **403** vide |
| un `curl -F` suffit pour envoyer le paquet | 25 Mo en HTTP/2 avec l'en-tete `Expect:` de curl -> **403** ; `--http1.1 -H 'Expect:'` -> **202** `Deploy request accepted and being processed` |
| 202 veut dire installe | non : le verdict est dans `GET /api/app/packagemanager/state` (`Success: true`, ou un code d'erreur explicite) |
| le manifeste peut nommer l'editeur comme on veut | **0x8007000B** tant que le `Publisher` du manifeste n'est pas **exactement** le sujet du certificat signataire (pas de champs en plus) |
| l'app se lance avec `POST /api/taskmanager/app` | l'`appid` doit etre l'AUMID **en base64**, en parametre d'URL, avec un **corps vide** ; sinon 411 (`Length Required`) ou 400 (`Failed to decode expected base64 encoded parameter`) |

Et le resultat qui compte : un paquet contenant un **executable Win32** s'installe mais **ne se
lance pas** — `400 Failed to launch the application.` (`ErrorCode -2147219190`), parce qu'il n'y
a pas de point d'entree UWP a activer. C'est la couche UWP (section 7) qui fait la difference,
pas le paquet.

### 9.1 Verifier `deploy.sh` sans console (mesure 2026-12-08)

Le protocole du Device Portal se verifie sans console, avec un faux portail :

```sh
sh tests/deploy_contract.sh
```

Le test lance `tests/mock_deviceportal.py` en HTTPS sur le port 11443 avec un certificat
auto-signe, puis execute `tools/xbox/deploy.sh` contre lui et **verifie les requetes recues** :

```
ok   demande le jeton CSRF
ok   televerse le certificat
ok   televerse le paquet
ok   reutilise le jeton sur chaque POST
ok   authentifie chaque requete /api/
ok   envoie un corps non vide
```

Ce que cela prouve : la forme des requetes (authentification Basic, jeton CSRF reutilise, champ
`file` en multipart, chemins `/api/app/packagemanager/{certificate,package}`). Ce que cela ne
prouve pas : que la console repond la meme chose — un vrai portail peut exiger un en-tete ou un
champ de plus, et c'est la premiere chose a verifier avec la console.

## 10. Les fichiers du jeu

`broadFileSystemAccess` n'existe pas sur Xbox
([source](https://learn.microsoft.com/en-us/uwp/extension-sdks/uwp-limitations-on-xbox)) : les
donnees doivent etre **dans le paquet** ou dans `ApplicationData`. Le script de paquet les
copie dans `Game/` du paquet quand `XBOX_DATA_FILES` les liste ; `XBOX_DATA_DIR` dit ou elles
sont sur la machine de build.

Regle absolue, la meme que pour le depot : **aucun fichier du jeu n'est commite, envoye ou
publie**. Le paquet reste sur la machine du proprietaire.

## 10.1 Copier les fichiers du jeu sur la console

Trois routes, de la plus sure a la plus incertaine. La premiere est celle que ce guide
recommande.

1. **Dans le paquet** (recommande) : `XBOX_DATA_FILES` les liste, `package.sh` les copie dans
   `Game/` du paquet, et le deploiement installe tout d'un coup. Rien n'est copie a la main sur
   la console, et le contenu reste dans un fichier que seul le proprietaire possede.
2. **Dans `ApplicationData` par l'application** : le titre copie lui-meme ses fichiers depuis
   le paquet vers son dossier local au premier lancement, si le format l'exige (lecture
   sequentielle, fichiers modifies). Le code qui fait cette copie est du runtime, pas du jeu.
3. **Par l'explorateur de fichiers du Device Portal** : `https://<ip>:11443` -> *File* ->
   naviguer jusqu'au dossier de l'application. **Non verifie** : l'acces de l'explorateur au
   stockage local d'une application installee depend de la version du portail. A essayer et a
   noter ici ; si ca ne marche pas, revenir a la route 1.

Dans les trois cas : les fichiers du jeu ne quittent pas les machines du proprietaire, et le
`EBOOT.elf` n'est jamais copie sur la console -- le code du jeu est deja dans l'executable.

## 11. Ce qui depend du jeu

Tout est dans **un fichier** : `xbox.env` (modele : `tools/xbox/xbox.env.example`), place dans
le depot du jeu. La liste complete des cles, et ce qu'elles changent :

| cle | ce qu'elle decide |
|---|---|
| `XBOX_GAME_NAME` | nom affiche dans les journaux et la fenetre |
| `XBOX_TITLE_ID` | l'identifiant du disque que le VFS monte (`BLES…`) |
| `XBOX_PACKAGE_NAME` | identite MSIX (DNS inverse, minuscules) |
| `XBOX_PUBLISHER` / `XBOX_PUBLISHER_DISPLAY` | sujet du certificat / nom dans la liste d'applications |
| `XBOX_VERSION` | version du paquet (quatre nombres) |
| `XBOX_DATA_DIR` | ou sont les fichiers du disque sur la machine de build |
| `XBOX_DATA_FILES` | lesquels entrent dans le paquet |
| `XBOX_GENERATED_DIR` | le lift du jeu (`out/ppu`) |
| `XBOX_PROFILE` | le profil de jeu compile dans le runtime (`PS3BASE_PROFILE`) |
| `XBOX_CMAKE_ARGS` | arguments supplementaires du configure |
| `XBOX_ICON`, `XBOX_SPLASH` | images du manifeste (PNG) |
| `XBOX_ENV` | reglages passes au titre |

Deux choses ne se configurent pas et se **verifient** pour un nouveau jeu : le lift (le jeu
doit deja tourner sous Linux) et le profil de jeu (`runtime/src/game_profile.cpp`), s'il en a
un.

## 12. Pieges rencontres

Chaque ligne est un probleme reel, avec son symptome et sa cause. La liste vit dans
[pieges.md](pieges.md) et s'alimente a chaque etape ; le guide n'en garde que la lecture
utile.

## 13. Limites de la console en mode developpeur

| limite | valeur | source |
|---|---|---|
| execution | paquets **UWP x64** signes, rien d'autre | [mode developpeur](https://learn.microsoft.com/en-us/windows/uwp/xbox-apps/devkit-activation) |
| memoire, application | **1 Go** (5 Go si jeu *Creators Program*) | [allocation](https://learn.microsoft.com/en-us/windows/uwp/xbox-apps/system-resource-allocation) |
| CPU, application | part de 2 a 4 cœurs | idem |
| GPU, application | part du GPU (45 % documentes sur Xbox One) | idem |
| DirectX | D3D11 FL11.0 et **D3D12 FL11.0** | [walbourn](https://walbourn.github.io/directx-and-uwp-on-xbox-series-x-s/) |
| fichiers | pas de `broadFileSystemAccess` | [limitations](https://learn.microsoft.com/en-us/uwp/extension-sdks/uwp-limitations-on-xbox) |
| mode retail | inaccessible tant qu'on est en mode developpeur | mode developpeur |
| XRAD (13,5 Go) | reserve aux partenaires ID@Xbox, avec GDKX | [XRAD](https://docs.xbox.com/home/setup-install/retail-console-dev-kits) |

## 14. Ordre de travail recommande

1. Etape 0 (Linux) -- le jeu tourne. **Bloquant.**
2. Etape 1 (socle plateforme, Linux) -- tests verts.
3. Etape 2 (socle plateforme, Windows) -- build vert.
4. Etape 3 (Wine) -- les tests Windows tournent, puis le jeu s'affiche.
5. **Rendu : decision prise** -- wgpu (le miroir de `explore/rR2`), mesure et rendu correct en
   Vulkan sous Wine. Ce qui reste n'est pas le choix de l'API mais **l'autonomie** du backend
   (7.1) : sur la console il n'y a pas de Vulkan pour produire les donnees de tirage.
6. Etape 4 (fenetre/entrees UWP) -- ecrite, a compiler et brancher (7 et 7.3).
7. Etapes 5-6 (paquet sous Linux, deploiement verifie), puis les mesures sur la console : c'est
   la seule etape dont la sortie ne peut pas etre vue sans la console.

Une etape n'est finie que si la **sortie attendue** a ete vue. Un « ca devrait marcher »
n'est pas une etape.

## 15. Essai a blanc sur un second jeu (2026-12-08)

Le guide a ete rejoue sur un autre arbre PS3 deja porte (branche `perf/vulkan`,
`/root/Dev/ps3base2-travail/natif`, Minecraft), **sans lift disponible** : les etapes 1 et 2
seulement, ce qui est deja celles qui doivent marcher sur n'importe quel jeu.

### Ce qui a marche du premier coup

- les ancres du `CMakeLists.txt` sont identiques (ligne 44 pour `ps3base_ppu_ops`, ligne 46
  pour ses options) : le bloc `PS3BASE_PLATFORM_ONLY` s'insere sans conflit ;
- la configuration annonce `platform core and Windows tests only` ;
- les fichiers de plateforme se compilent sur cet arbre plus ancien.

### Ce qui a du etre change

| constat | correction apportee |
|---|---|
| trois tests de la liste n'existent pas dans cet arbre plus ancien (`stack_budget`, `lv2_clock`, `fiber_stack`) : la configuration echouait | la cible de test **nomme et saute** un source absent (`platform: skip <test> (missing <fichier>)`) au lieu de faire echouer le gate. Un source absent n'est pas un test en echec, et le saut est affiche |
| `runtime/fiber_stack.h` absent de l'arbre ancien | copie depuis la branche de plateforme ; en vrai, il arrive avec le merge |
| a l'edition de liens : `undefined reference to cw::note_hit` -- `reservation.cpp` de l'arbre ancien appelle une API de `codewatch` qui a change depuis | **conclusion du guide : on ne copie pas des fichiers entre branches.** Le travail de plateforme s'apporte par `git merge`/rebase de la branche, et l'ecart d'API se resout la, une fois, visiblement |

### Second temps (meme jour) : jusqu'au **binaire Windows** de Minecraft

Le lift de Minecraft existait dans l'arbre principal (`out-mc`, `bin/mc/mc.elf`). Le guide a donc
ete rejoue jusqu'au bout de l'etape 3, dans le meme bac a sable GPU que GTA. Trois ecarts, tous
mesures, tous traites.

**Ecart 1 -- un lift ancien ne compile pas contre un runtime neuf.** Premier essai avec le lift
de novembre : 821 erreurs, la premiere etant

```
libfs_000.cpp:598:14: error: 'bc_cond_at' is not a member of 'ppu'; did you mean 'bc_cond'?
```

Le code genere est couple a l'ABI du runtime : le recompilateur d'alors emettait
`ppu::bc_cond_at`, celui d'aujourd'hui emet `ppu::bc_cond`. Un lift se refait avec le
recompilateur **de l'arbre utilise** — mesure : quelques minutes pour 100 fichiers, 22 684
fonctions.

```sh
python3 recomp/ppu/codegen.py recomp/images-mc.json ref/nid_db.json /tmp/mc-lift/ppu
```

**Ecart 2 -- le garde-fou des tables optionnelles supposait « tout ou rien ».** Le lift de
Minecraft definit `landmarks` et `function_spans` mais pas `inline_hook_sites` ; l'ancien test
ajoutait la table de secours des qu'une des trois manquait, et cette table definissait les trois
— edition de liens en echec (`multiple definition of image::landmarks`). Corrige : chaque table
de secours est gardee par un drapeau que CMake pose **quand il trouve** le symbole
(`PS3BASE_HAS_LANDMARKS`, `PS3BASE_HAS_FUNCTION_SPANS`, `PS3BASE_HAS_INLINE_HOOK_SITES`).

**Ecart 3 -- l'emplacement du lift compte pour le garde-fou des exports.**
`check_export_coverage.py` resout les chemins d'ELF enregistres dans le lift
(`out-mc/gen/reloc/liblv2.elf`) contre la racine du depot : un lift range ailleurs fait echouer
le garde-fou avec `image file missing`. Il faut `<depot runtime>/out-<jeu>/gen/reloc/`, ou
`-DPS3BASE_EXPORT_GATE=OFF` en connaissance de cause.

**Resultat mesure :**

```
cmake -B build-mc -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
      -DCMAKE_BUILD_TYPE=Release -DPS3BASE_GENERATED_DIR=/workspace/mc/out-mc/ppu2/ppu \
      -DGOWA_SPU_GENERATED_DIR=/workspace/mc/out-mc/spu -DPS3BASE_GENERATED_OPT=-O0
cmake --build build-mc -j 4 --target ps3base
# [100%] Built target ps3base   ->  build-mc/ps3base.exe, 126 302 007 octets
```

**Non-regression (2026-12-08, apres ~2 000 lignes de changement)** : le meme arbre, avec le
backend wgpu, le talon sans wgpu, les correctifs de decompilateur et le refactor CMake, recreate
et relie le binaire Minecraft (`[100%] Built target ps3base`) et le jeu demarre toujours
(disque `BLES01976`, presenter Vulkan RADV, `cellAudioInit` a 0,2 s). Le guide vaut donc encore
pour un second jeu apres ces changements.

**Et il demarre.** Apres avoir pose l'ELF d'origine a l'endroit que le chargeur attend
(`bin/mc/mc.elf`, sans quoi le journal dit `loader: cannot read ./bin/mc/mc.elf` et le jeu
s'arrete), le binaire Windows de Minecraft monte son disque (`BLES01976 01.00`), cree sa chaine
Vulkan sur RADV, atteint **flip 1 a 11 s** puis initialise `cellAudio` a 63 s. L'ecran de jeu
n'a pas ete capture (le rendu etait sur la carte, sans Xvfb), mais le jeu tourne.
Sans une ligne de code propre a Minecraft, le meme arbre produit donc **le binaire Windows d'un
deuxieme jeu**. Restent dependants du jeu : son lift, son `xbox.env`, et son execution (l'ecran
de depart de Minecraft n'a pas ete verifie ici).

### La lecon, ecrite dans le guide

La couche plateforme est un **ensemble versionne** (fichiers + contrat de tests), pas une
liste de rustines. Sur un nouveau jeu : rebaser l'arbre du jeu sur la branche de plateforme,
puis ne remplacer que le fichier de configuration. Copier des fichiers un par un casse des
contrats internes sans le dire, et l'erreur apparait a l'edition de liens, loin de sa cause.

**Essai de capture sur l'application (2026-12-08)** : lancee (`launch=200`), puis capturee 12 s
plus tard — l'image montre **Dev Home**, pas la coquille : le jeu a plante dans sa premiere seconde
et l'accueil a repris le premier plan. Une capture ne prouve donc quelque chose que si
l'application **reste** au premier plan ; a verifier dans l'image avant de la garder, et ne jamais
conserver une capture de Dev Home (elle affiche les comptes du proprietaire).

### 5.105 Desinstaller = efface LocalState (donnees du jeu) ; jamais desinstaller pour revenir a une version (2026-12-10)

Mesure : apres desinstallation du paquet Grove (DELETE `/api/app/packagemanager/package`),
`LocalState` est vide au lancement suivant (journal : `loader: cannot read .../LocalState/bin/gta/EBOOT.elf`,
ecran = splash bleu uni de la coquille, processus vivant a 0 % CPU). Les 2,1 Gio de donnees
(`bin/gta`, `out-gta/gen/reloc`, `disc/PS3_GAME/...`) televersees une fois ne survivent pas a une
desinstallation. **Pour revenir a une version anterieure : reinstallar par-dessus (update,
version inferieure refusee si une plus haute est installee -> desinstaller la plus haute,
reinstaller l ancienne, PUIS reteleverser les donnees).** Ne jamais desinstaller sans prevision
de reteleverser.

Recopie (bac Harbor -> console, sans reboot) : `POST /api/filesystem/apps/file` avec, pour un
fichier en sous-dossier, `path=%5CLocalState%5Cbin%5Cgta&filename=EBOOT.elf` (le dossier va dans
`path`, PAS dans `filename` : `filename=bin/gta/EBOOT.elf` repond 200 mais n ecrit rien de lisible,
verifie par GET derriere). Le transfert des 21 fichiers (1,9 Gio) prend ~70 s depuis le bac.
Verification : GET du meme chemin, taille egale a la source (EBOOT.elf 8111224 octets).
Piege associe : `tools/xbox/deploy.sh --launch` redemarre la console quand le lancement echoue
sans processus (`no process alive: restarting the console`) -- a interdire par defaut ; lancer
par l API directe (`POST /api/taskmanager/app?appid=<base64 AUMID>`, cookie+header CSRF).

### 5.106 Empaquetage distant complet quand le disque local est plein (2026-12-11)

Symptome : la machine de travail est a 100 % (quelques centaines de Mio libres) ; aucun paquet,
binaire intermediaire ou journal volumineux ne doit y etre ecrit. Recette prouvee (0.8.188 a
0.8.204) : **tout se construit, se compose, se signe et s installe depuis le bac Harbor**
(`gta-xbox-win`, ne jamais le supprimer sans accord explicite du proprietaire).

1. Construire la DLL dans le bac (`cmake --build build-win -j6 --target ps3base_uwp`, cache
   existant). Garder la copie de la DLL derriere `build_rc=0` + md5 + `strings | grep -c` sur
   le banc de test : un echec de compilation ne doit jamais laisser passer l ancien binaire.
2. Synchroniser un fichier source par un petit serveur HTTP lecture-seule ephemere sur la
   machine locale (port libre, tue apres transfert, verifie ferme). Les gros fichiers restent
   dans le bac ; seuls les sources (~300 Ko) et les captures (~1 Mo) transitent.
3. Stage = copie du stage sain precedent (`cp -r stage<N-1> stage<N>`), remplacer la seule
   DLL changee, monter `Version=` du manifeste, verifier Grove/DLL/wgpu par md5.
4. Outils dans le bac : venv `pymsix` (`makemsix`) + `osslsigncode`. Piege mesure :
   `LD_LIBRARY_PATH=$BINDIR` avec un glob dans l affectation n est PAS expanse ; resoudre
   d abord `BINDIR=$(echo .../site-packages/msix/bin)`. `makemsix` exige `libicuuc.so.74` :
   sur un bac Debian (ICU 76), telecharger le classeur Ubuntu Noble avec
   `deb [trusted=yes] http://archive.ubuntu.com/ubuntu noble main universe`,
   `apt-get download libicu74`, extraire les `.so.74` dans le repertoire bin de msix.
   Un symlink 76 -> 74 echoue (`undefined symbol ..._74`) : ne pas insister.
5. Certificat : transfere depuis la machine locale par le meme serveur ephemere lecture-seule,
   tue apres usage. Signature dans le bac : `osslsigncode sign -certs gta.cer -key gta.key`.
6. Verification avant installation : lister les entrees du paquet signe (zipfile) et comparer
   les md5 de `ps3base_uwp.dll`, `Grove.exe`, `wgpu_native.dll`, `AppxSignature.p7x`.
7. Installation depuis le bac (voir 5.108), jamais de desinstallation (voir 5.105).

Regle disque associee : ne rien supprimer sur la machine locale sans l accord du proprietaire ;
les paquets signes locaux anciens restent tant que le nettoyage n est pas autorise.

### 5.107 Piege `libstdc++-6.dll` : le double encodage qui fait croire a un portail mort (2026-12-11)

Symptome : apres installation distante, `/ext/screenshot` repond HTTP 500
`Failed to take screenshot` (`-2147024809`), le jeu semble fige sur la licence, et trois
lancements ne changent rien. Cause mesuree (0.8.186/187) : le runtime importe
`libstdc++-6.dll` ; dans le paquet sains, l entree s appelle `libstdc%2B%2B-6.dll`
(encodage MSIX des `+`). Si le fichier est fetche sous le nom deja encode
`libstdc%2B%2B-6.dll`, `makemsix` le re-encode en `libstdc%252B%252B-6.dll` : le chargeur
ne le trouve jamais et le journal de la coquille dit
`runtime: LoadLibrary ps3base_uwp.dll failed`. Autres variantes du meme piege : stage sans
`libstdc++-6.dll` du tout (0.8.186).

Correctif : nommer le fichier stage au nom litteral `libstdc++-6.dll` AVANT `makemsix pack`,
puis verifier dans le paquet signe que l entree est exactement `libstdc%2B%2B-6.dll`
(une seule couche d encodage).

Diagnostic differentiel a retenir : un screenshot 500 n est pas une preuve portail. Avant de
blamer le portail ou un gel du jeu, lire le segment courant de `grove-start.log` (depuis le
dernier `OnLaunched entered`) et chercher `LoadLibrary ... failed`. Ici, la capture 500 etait
un simple effet de bord d une DLL runtime jamais chargee.

### 5.108 Installation par le portail : la requete POST exige `?package=` (2026-12-11)

Forme prouvee :

```sh
curl -k --http1.1 -H 'Expect:' -H "Cookie: CSRF-Token=$CSRF" -H "X-CSRF-Token: $CSRF" \
  -F file=@grove-<version>-signed.msix \
  "https://<console>:11443/api/app/packagemanager/package?package=grove-<version>-signed.msix"
```

Sans le parametre `?package=<basename>`, le portail repond
`{"Reason" : "Missing or invalid package parameter"}` et l etat peut encore afficher un ancien
Success : toujours poller `/api/app/packagemanager/state` apres le POST, puis verifier la liste
des paquets et les donnees (`EBOOT.elf` par GET, taille comparee) AVANT de lancer.
Sans les en-tetes CSRF, le POST repond 403.

Televersement de fichier neuf (banc de test, donnees) : le nom de fichier doit etre sur la
partie multipart elle-meme, `-F 'file=@<src>;filename=<base>'` ; un `filename=` en champ de
formulaire, un nom seulement dans l URL, ou un chemin vide donnent POST 200 avec fichier perdu
(GET 404 derriere). Pour un fichier en sous-dossier, le dossier va dans `path`
(voir 5.105), jamais dans `filename`.

Lancement : `POST /api/taskmanager/app?appid=<base64(AUMID)>`, corps vide,
`Content-Length: 0`, cookie + en-tete CSRF ; confirmer le PID dans
`/api/resourcemanager/processes`. Ne jamais appeler `/api/control/restart` sans demande
explicite. Installation par-dessus uniquement : une version inferieure est refusee
(`-2147009274`), on renumerote vers le haut, on ne desinstalle pas (5.105).

### 5.109 Vitesse en jeu : ce qui a vraiment compte, et les fausses pistes fermees (2026-12-11)

Bilan mesure sur GTA (console, captures HUD ouvertes, fenetres alignees coquille + flips RSX +
sonde couture) : de 12,6 images nouvelles/s (0.8.176) a 27,5-29,5/s avec fenetres a 30,4-30,8/s
(0.8.199b/203b), objectif 30/s = 33 ms. Les corrections gardees, dans l ordre d effet :

- **Tampons CPU de staging** (uniforms, puis vertex/index) verses en un seul
  `wgpuQueueWriteBuffer` avant les submits : le poste dominant par tirage (miroir 513 -> 43 us).
- **Cache de bind groups** cle textures/samplers ; le cache n est vide que si le ring est
  frais (reprise de pool = meme tampon, cache conserve) : 12,6 -> 12,8/s puis socle commun.
- **Lecture de trame async pipe-linee** (anneau de 3 tampons GPU->CPU, publication non bloquante
  des trames terminees, latence 1 trame pour la coquille) : 12,6 -> 14,5-15,0/s. Le thread FIFO
  ne doit jamais attendre un map : prouve par l A/B sans lecture (flips 12,4 -> 15,5/s).
- **Chunks de submits en regime async** : 100 -> 200 -> 400 draws gardes ; **800 rejete**
  (coquille 12,8-15,4/s malgre un ledger plus court) et **1 submit/trame rejete** (2,8/s) :
  le timing des submits est porteur, dans les deux sens. Ne pas regrouper davantage.
- **Verser le tampon stage AVANT chaque submit qui reference le ring.** Un flush seulement si
  le tampon depasse 8 Mio a gele la licence sur trois lancements (0.8.196, retire en 0.8.197) :
  des chunks intermediaires soumettaient des draws pointant des slots ring pas encore verses.
- **`getenv` par appel sur les chemins chauds** (cinq occurrences mesurees) : lu une fois en
  `static const`. Le plus grave : un `getenv` a chaque iteration de la boucle FIFO coutait
  38 % du thread (hors-paquet 40,1 % -> 2,1 %, images 17 -> 28/s en 0.8.190). Meme pattern
  par draw (SKIP_UNTEXTURED, MIRROR_PROBE), par unite (TEX_SRGB), par vue texture (TEXDBG :
  phase bind 2,70 -> 0,69 ms). Auditer `getenv` dans `draw`/`bind_for`/`sampler_for`/renderer
  a chaque chantier ; les sites bornes par une fenetre 5 s ou un `if (trace)` sont benigns.
- **Hash de contenu partage** : le renderer calcule deja un hash des octets guest au decode ;
  le backend ne doit pas re-hacher les octets decodes par draw (upload 1-2 us -> <0,2 us/appel).
- **Memos de dernier hit** : dernier pipeline (cle entiere comparee en un memcmp), memo sampler
  teste AVANT le `find` de la carte, index `(offset,main)` des cibles au lieu du scan lineaire.
  Gains faibles a nuls mesures, risques nuls : garder seulement si l image est identique.
- **Travail mort retire** : anneau de diagnostic DrawRec gate par une variable, copie UniCache
  d une reutilisation desactivee depuis 0.8.142.

Falses pistes fermees par mesure (ne pas rouvrir sans preuve nouvelle) : lecture FIFO directe
ou mot a mot (gain nul), emission vblank (exacte : 300/5 s, moy 16,68 ms), couture coquille
(la coquille lit les trames publiees 1 pour 1, couture = flips), cache d unites `bind_for`
(aucune variation), `unit_view` recreee par draw (deja creee une fois), texture partagee
D3D11 (handle NT refuse `0x80070057`, handle legacy accepte mais pas d interop HAL exportee
par wgpu-native livre), frequence de chunk > 400 (voir ci-dessus).

Discipline de mesure associee : l horloge du jeu ne discrimine plus la vitesse quand elle est
temps reel ; l arbitre est **images nouvelles/s + ms/trame sur 30 s de jeu, capture ouverte**.
Les flips RSX et les presentations se rapportent separement, jamais melanges. Une fenetre carte
ou pause qui suit le script de pad se mesure, s ecart, et se remesure apres sortie : on ne la
cite jamais comme resultat. Le gel de licence au premier lancement (Present1 bloque au boot,
guéri par terminate + relance) est un artefact connu, a traiter par une relance avant de
conclure a une regression.

### 5.110 Pile de micro-corrections a risque nul en attente de mesure (0.8.207 a 0.8.219, 2026-12-11)

Contexte mesure : la console est laissee a Maxime en session 0.8.206 (PID actif, captures
differentes en lecture seule sur plusieurs tours). Pendant ce temps, treize micro-corrections
a risque nul ont ete commitees, construites et signees dans le bac Harbor, **sans aucune
installation**. Ordre impose quand la console sera libre : installer et mesurer dans l ordre,
une version a la fois, capture ouverte a chaque verdict ; ne jamais sauter plusieurs ecrans
en une installation, et renumeroter seulement avec du code neuf.

| version | correction (une par version) | paquet signe (bac) |
|---|---|---|
| 0.8.207 | `texture_regs()` releve une fois par unite et par draw (second releve supprime) | `34087e6d` |
| 0.8.208 | Remplissage `DrawInputs.texture_scale` retire (champ sans consommateur) | `4b2fe54d` |
| 0.8.209 | Declaration `texture_scale` retiree de l ABI `DrawInputs` | `6a4e0090` |
| 0.8.210 | Champs stencil morts retires (`stencil_mask`, `stencil_test`) | `51a90519` |
| 0.8.211 | Champs Texture morts retires (`mip_levels`, `srgb`, `mip_pitch`) | `76289bee` |
| 0.8.212 | `make_buffer()` morte gatee `#if 0` (definie, jamais appelee) | `a78e105a` |
| 0.8.213 | Compteurs d appels chauds gates (`PS3BASE_CALL_COUNTERS`) | `eb644996` |
| 0.8.214 | Sondes ledger/chunk gatees (`PS3BASE_LEDGER_PROBE`) | `9d6e92f4` |
| 0.8.215 | Horloges drawprof `t0..t3` + accumulateurs gates (meme drapeau) | `2f6ec67b` |
| 0.8.216 | Horloges fin de draw + bloc sonde drawcall gates | `9f157936` |
| 0.8.217 | Bornes de fenetre ledger gatees (`lg_entry`, `lg_n`, `lg_chunk_begin`) | `07497dbd` |
| 0.8.218 | Borne de sortie ledger gatee (`lg_exit`) | `8b9815f1` |
| 0.8.219 | `StageTimer` + `pre_t0` gates par le meme drapeau | `ae354be0` |

Regle associee (generalisee par cette pile) : un instrument de mesure laisse dans le chemin
chaud doit etre gate par une variable lue une fois (`static const bool`), jamais retire
silencieusement -- la production ne le paie pas, le diagnostic reste disponible en le posant.
Meme regle pour les compteurs atomiques par appel et les champs de structure sans
consommateur : verifier par grep sur tout l arbre (backend + renderer + headers) avant de
retirer, et garder la semantique GPU identique (memes appels, memes octets).

Verification avant installation (chaque version, dans le bac) : `build_rc=0`,
`strings ps3base_uwp.dll | grep -c PS3BASE_VPAD_FILE` >= 1, stage copie du stage sain
precedent, entree `libstdc%2B%2B-6.dll` unique dans le paquet signe (voir 5.107), donnees du
jeu verifiees par GET avant/apres (voir 5.105/5.108).
### 5.112 Entree en jeu a froid qui marche (11 decembre 2026) + reference 231

- **Sequence prouvee a froid (Console 0.8.230/231, captures neuves purgees a chaque etape)** :
  licence « LA VIE EST MERVEILLEUSE » -> Cross (menu principal, verifier « Start Game ») ->
  Cross (logo/credits Rockstar, plein ecran) -> Cross (ecran de chargement quasi noir) ->
  attente 40-60 s sans appui -> rue HUD (minimap Jefferson + CJ). Le step2 direct ne donne
  PAS la rue : il donne le logo Rockstar. Attendre le chargement est obligatoire.
- **Gel licence connu** : parfois la premiere relance reste figee sur la licence
  (`pres=0.5/s`, `pres1=2000ms`, md5 identique entre captures) ; remede prouve :
  terminate + relance une fois, puis reprendre la sequence ci-dessus depuis la licence.
- **Pause plein ecran** : la carte pause tourne a ~2,8/s sur les versions saines ; ne jamais
  conclure sur la cadence depuis la pause. Un parcours scripte ne doit agir qu en jeu
  (HUD verifie par capture ouverte), sticks seuls (gauche marche, droit camera), jamais de
  croix directionnelle qui navigue dans les menus.
- **Reference du test decisif course** : 0.8.231 = Grove enregistreur 227 (`74579915...`) +
  DLL sticks sans attente (`30d26d8a...`). 0.8.230 etait la meme coquille avec la DLL 226 :
  reference sans attente MAIS sans sticks (un parcours sticks y est ignore).
  La seule difference attendue entre 231 et sa suite 232 est l attente GPU bloquante.

- **Reference 231 mesuree (11 decembre, bac 08:24:29 sticks pousses en jeu HUD verifie)** :
  premier glitch jeu a `seq=4323` (`flat% moy 20.0 max 100.0 | diff moy 22.96 max 110.57`) ;
  transition magenta totale a la ligne suivante `seq=4324 flat% moy 100.0` (image entierement
  magenta, HUD seul visible sur capture Maxime 09:33 cote console). En parallele la chute de
  presentation est brutale : `pres 10.3/s` puis `2.2/s (ms 445.6, pire 1016)`, ensuite
  `0.3/s (ms ~3000, pire 32984)` et jusqu a `0.1/s (ms 19850)`. Compteurs au moment du jeu
  sain juste avant : `live objects bindgroups ~4728 buffers ~7929 samplers 50 views_map 2037
  texcache_bytes 237664964` ; `destroy counts ring pool 1 (crees 1 detruits 0 grandis 1)` ;
  `counters pipelines 167 (created 167)` ; flips ~104-124/5 s. Video assemblee dans le bac :
  `/workspace/out231/ref231_jeu.mp4` (56,2 s, 1,7 Mio, 1686 trames BGRA concatenees depuis
  `rec_000.bin`..`rec_010.bin`, format relu `640x360`) ; fichiers bruts conserves dans le bac,
  rien de gros copie sur noext. Le test 0.8.228/232 (attente GPU) n a PAS ete lance a la
  demande de Maxime : il reste a faire avec le meme protocole HUD verifie.

### 5.111 Retour image TV (11 decembre 2026) : rouge prouve, quad en crash, canaux DXGI (0.8.221 a 0.8.225)

Retour Maxime devant la TV sur la 0.8.206/0.8.224 : « le jeu tourne a 27 fps mais ABSOLUMENT
TOUT est glitche » -- photo : image dans un rectangle ~2/3 d ecran en haut a gauche sur fond
bleu, CJ peau bleue/jean brun, sol/route blanc-beige uni, curseur rond console visible,
sous-titres un peu abimes. La vitesse (~28/s) est suffisante : priorite image, une correction
a la fois, chacune verifiee sur capture en jeu ET en mouvement (regle ajoutee apres coup :
les mesures de vitesse nocturnes etaient faites CJ immobile, scene figee).

- **Reproduction mouvement 0.8.206 (avant toute retouche)** : licences/cartes saines, rue avec
  HUD, geometrie coherente entre captures espacees de 2 s ; aucun saut/scintillement/object aux
  mauvaises places observe. Defauts constants = ceux de la photo (corner, R/B inverse, sol
  clair uniforme, curseur). La pile 207-219 a ete STOPPEE sur ce retour (jamais installee).
- **a1) Test isole rouge 0.8.222 -- PROUVE** : swapchain 1920x1080, RTV cree a chaque trame
  depuis le back buffer courant (GetBuffer, FLIP_SEQUENTIAL : jamais de RTV conserve),
  ClearRenderTargetView rouge uni, Present1. Capture portail 1920x1080 entierement rouge
  (255,0,0 verifie au pixel + image ouverte). La chaine RTV->Present 1080p fonctionne ; le
  noir historique 0.8.122-0.8.128 ne venait pas d elle.
- **a2) Quad echantillonnant 0.8.223 -- RETIRE, crash reproductible** : blobs VS/PS compiles
  non nuls journalises (580/644 o), RTV ok, fs=1, srv=1, back 1920x1080 dans grove-start.log,
  viewport 1920x1080, OMSetRenderTargets juste avant Draw(3). Malgre tout le processus
  disparait en ~3 s a chaque lancement (licence figee sur DevHome en capture puis plus aucun
  Grove ; relance : meme issue, prouvee deux fois). Le draw fullscreen tue le processus sur
  cette console. **Prochaine etape avant de retenter le plein ecran** : recuperer le rapport
  WER du crash 0.8.223 via le portail (`/api/wer/reports`, `/api/wer/report/files`,
  `/api/wer/report/file` ; dumps `/api/debug/dump/usermode/dumps`, activables par
  `/api/debug/dump/usermode/crashcontrol`) pour nommer code d exception / module fautif /
  adresse au lieu de deviner. En attendant : image en coin conservee (0.8.224 = contenu 206).
- **b) Ordre des canaux 0.8.225 (committe, mesure interrompue par l arret du harnais)** : le
  readback runtime est BGRA brut (memcpy depuis la cible BGRA8Unorm ; en 0.8.115 le scaler CPU
  de la coquille faisait l echange 2,1,0 vers le back buffer BGRA). Le chemin GPU 0.8.121 a
  supprime cet echange -> CJ bleu/jean brun. Correction retenue PAR LE FORMAT (cout nul, pas
  de scaler CPU pixel-par-pixel) : swapchain + staging + texture source en
  DXGI_FORMAT_R8G8B8A8_UNORM, memes octets uploades sans les toucher (CopyResource exige le
  meme format des deux cotes) ; le GPU interprete les octets BGRA comme RGBA. Base restauree
  saine a0afdbb3 (0.8.186 corner + sonde couture), pas la source quad 0.8.221-223. Paquet signe
  en bac `010263e7...` (Grove `104afee1...`), installe par-dessus le 224 le 11 decembre
  (lance bac 07:07, PID 5496, EBOOT 8111224 avant/apres) ; captures boot/jeu prises mais
  **non ouvertes/verifiees au moment de l arret** (fenetres journal licence 58,9-60/s, pas le
  regime jeu). A rouvrir en premier au redemarrage : `/tmp/couleur225_jeu1.png` (bac
  `/workspace/uwpx/couleur225_jeu*.png`) + fenetres jeu alignees, CJ/murs/ciel vs PC, images/s
  ~inchagees attendues.
- **c/d restants** : curseur (CoreWindow PointerCursor = null, jamais cable : l ancien
  commentaire citait une API inexistante sur SwapChainPanel) ; sol/route blanc-beige uni
  (rendu du sol/terrain, puis textures R/B restantes comparees au PC Windows).
- **Arret harnais (11 decembre)** : runs/serveurs arretes proprement (mes 8890/8831 libres,
  aucun bac supprime), `/tmp/shell` nettoye sur accord (6,9 Go -> 234 Mio ; gardes 0.8.115
  + 0.8.183 + 0.8.185). Prochaine etape unique : rouvrir les captures 225, trancher garde/retire,
  puis (c) curseur, puis (d) sol ; le plein ecran seulement apres le rapport WER.

