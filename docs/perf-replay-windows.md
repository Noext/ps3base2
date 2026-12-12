# Rejeu de capture Windows (perf-replay.exe)

Binaire hors console qui rejoue une capture de draws réelle
(`DRAW_CAPv1`, produite sous Linux par `PS3BASE_DRAW_CAPTURE`) contre le
backend wgpu compilé pour Windows (D3D12), sans presenter, sans jeu.
Pendant minimal Windows du rejeu intégré
(`gpu::wgpu::replay_capture`), pour mesurer l'encodage D3D12 sur la VM
RYZEN9-VM. Cible optionnelle `PS3BASE_WINREPLAY=ON` (ne pollue pas ps3base).

## Build (dans Harbor uniquement — jamais sur noext)

```bash
apt-get install -y g++-mingw-w64-x86-64 cmake ninja-build
# wgpu-native v29 windows x86_64 (gnu) :
curl -L -o /tmp/wgpu-win.zip \
  https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.1.1/wgpu-windows-x86_64-gnu-release.zip
mkdir -p wgpu-win && unzip -o /tmp/wgpu-win.zip -d wgpu-win   # -> wgpu-win/include + lib/libwgpu_native.dll.a
cmake -S . -B build-winreplay \
  -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64-toolchain.cmake \
  -DWGPU_DIR=$PWD/wgpu-win -DPS3BASE_WINREPLAY=ON -G Ninja
cmake --build build-winreplay            # -> build-winreplay/perf_replay_win.exe
```

Vérification des dépendances (seules DLL système + `wgpu_native.dll` ;
`dxcompiler.dll`/`dxil.dll` sont chargées par wgpu au runtime) :

```bash
x86_64-w64-mingw32-objdump -p build-winreplay/perf_replay_win.exe | grep -i "DLL Name"
```

## Usage sur la VM

```cmd
cd C:\agent-gta
perf-replay.exe capture-cutscene.gta 3
type draw_replay.csv
```

Imprime par répétition le mur par frame/draw et la ventilation par étape
(draw/pre/bind/uniform/units/upload/key/set/present, `replay_counters` en
delta) et écrit `draw_replay.csv`. `PS3BASE_WGPU=1` est posé par le binaire ;
ne pas poser `PS3BASE_WGPU_PRESENT` (aucune fenêtre créée, encodage+submit
seuls). Le rejeu ne doit pas être lancé pendant qu'un jeu tourne sur la VM.
