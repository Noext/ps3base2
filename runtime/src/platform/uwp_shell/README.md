# La coquille UWP de l'application Xbox

Ce repertoire est le **seul** domicile des sources de la coquille (le `.exe` qui heberge le
panneau XAML et le runtime). Il existe parce que, pendant plusieurs tours, il n'existait nulle
part : la coquille ne vivait que dans le bac a sable Harbor, un fichier qui marchait a ete perdu,
et il a fallu le reecrire de memoire -- ce qui a coute une regression (« apres redemarrage, le
lancement echoue toujours », guide 5.45).

## Regles

1. **Chaque version installee sur la console est un commit**, avec son numero de version dans le
   message (`coquille: 0.1.8.1 -- capture du stderr`).
2. Le paquet `.msix` d'une version **qui fonctionne** se garde comme reference, hors git (binaire
   de 30 Mo) : c'est la base a laquelle revenir quand une modification casse tout.
3. La coquille n'execute **aucune** promesse sur wgpu sans journal : elle redirige son propre
   `stderr` vers `shell-stderr.log` des la premiere ligne (`shellerr.cpp`). Sans cela, un abandon
   Rust dans wgpu la tue sans un mot et le dernier `gpu:` affiche est la seule preuve.

## Fichiers

| fichier | role |
|---|---|
| `main.cpp` | point d'entree `wWinMain`, activation XAML |
| `our_app.h/.cpp` | la classe `App` : `OnLaunched`, chargement du runtime par `LoadLibraryW`, thread du jeu |
| `panel_gpu.cpp` | la coquille possede la surface : instance, adaptateur, peripherique, swapchain, copie des images du runtime |
| `grove_gpu.h` | ce que `panel_gpu.cpp` expose (`grove_gpu_start`, `grove_present_runtime_frames`) |
| `shellerr.cpp` | redirection de `stderr` vers `shell-stderr.log` |
| `logfile.cpp` | ecriture du journal applicatif dans `LocalState` |

## Construction

```sh
XWIN=/workspace/xwin WGPU_DIR=/workspace/wgpu-hdr tools/xbox/build-shell.sh build/shell
```

Sortie : `build/shell/Grove.exe`, a mettre dans le paquet avec `ps3base_uwp.dll` et
`wgpu_native.dll`.
