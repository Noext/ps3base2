# Sondes de plateforme Xbox

Deux programmes minimaux qui repondent, avant d'ecrire le rendu, aux questions qui peuvent
couter des semaines :

## `wgpu_probe.c` -- wgpu-native fait-il du rendu sur cette machine ?

Instance, adaptateur, peripherique, un rendu de 4x4 pixels (clear), copie vers un tampon,
lecture des pixels. Pas de shader, pas de chaine de permutation : c'est le minimum qui prouve
que le chemin graphique complet fonctionne.

```sh
# Windows (release GNU de wgpu-native), sous Wine ou sur Windows :
x86_64-w64-mingw32-gcc -O2 -o probe.exe wgpu_probe.c -Iinclude -Llib -lwgpu_native \
    -lws2_32 -luserenv -lbcrypt -lntdll -lole32 -loleaut32
WINEDLLOVERRIDES="d3d12,d3d12core=n,b" wine probe.exe

# Linux (release Linux de wgpu-native), backend Vulkan :
gcc -O2 -o probe probe.c -Iinclude -Llib -lwgpu_native -lpthread -ldl -lm
LD_LIBRARY_PATH=$PWD/lib ./probe
```

Sortie attendue quand ca marche :

```
adapter: backend=6 vendor=radv desc=Mesa 25.0.7
device ok
pixel0 = 25 204 51 255 (attendu ~25 204 51 255)
PASS: D3D12 render+readback works
```

(Le texte de succes parle de D3D12 par heritage : c'est le meme programme pour les deux
backends ; seul `opts.backendType` change.)

Mesure du 2026-12-08 : **Vulkan natif : PASS**. **D3D12 sous Wine + vkd3d-proton 2.14 et 3.2 :
adaptateur enumere (`backend=4`), puis `FAIL: no device -- Parent device is lost`, avec dans le
journal vkd3d `d3d12_pipeline_state_init_compute: ... hr 0x80070057` : la compilation du
shader interne de vkd3d echoue et le peripherique tombe. Le chemin D3D12 demande donc soit une
autre version de Wine, soit un reglage de vkd3d, soit un essai sur Windows/console.

## Notes

- `wgpuInstanceWaitAny` de la release v29 **panique** (`src/unimplemented.rs:233`,
  `panic_cannot_unwind`) : la sonde attend avec `WGPUCallbackMode_AllowProcessEvents` +
  `wgpuInstanceProcessEvents`, ce qui est de toute facon le mode d'une boucle de jeu.
- Sous Wine, `WINEDLLOVERRIDES` doit nommer **les deux** DLL : `d3d12,d3d12core=n,b`.
  Avec seulement `d3d12`, Wine charge sa DLL `d3d12core` et meurt sur
  `unimplemented function d3d12core.dll.D3D12GetInterface`.
