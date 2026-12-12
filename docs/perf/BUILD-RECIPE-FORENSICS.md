# Recette de build — forensique ligne à ligne (aucun run)

Base commune : `76ae9448` (= réf. `c36ba73b`) + levier seul ;
code généré identique (`out-gta/ppu`, 85 fichiers) ; wgpu-native
v29.0.1.1 des deux côtés ; **aucun `-flto`** nulle part.

| DLL | bac | toolchain | type / -O | `WGPU_DIR` | imports | taille / `.text` |
|---|---|---|---|---|---|---|
| `c36ba73b` (réf., boote) | — | 14-**posix** | — | wgpu v29 | 12 DLL, `libwinpthread-1` | 69 076 418 / `0x3aad4b0` |
| `flipdecouple-1656` (boote) | `unif-uwp-xl` | 14-**posix** | RelWithDebInfo `-O2 -g` | `/workspace/unifie/...` | 12 DLL, `libwinpthread-1`, KERNEL32 77 | 63 582 720 / `0x39dfa80` |
| `vtxcache2-1839` (boote) | `vtxcache2-1839` (neuf) | 14-**posix** | Release `-O3` | `rt/third_party/...` | 12 DLL, `libwinpthread-1`, KERNEL32 77 | 64 439 808 / SizeOfCode `0x3aaf400` |
| `precreate-1711b/c`, `chunk1600-1811`, `vtxcache2-1838`, `asyncpipe-1837`, `texthreads-1811`, `e458dfb0` (crash 0,1 s) | `precreate-uwp` (+`-c`, `asyncpipe-1837`, `ppuprio-1811`) | 14-**win32** | Release `-O3` (texthreads `-O2`) | `rt/third_party/...` | **11 DLL, pas de winpthread**, KERNEL32 88 (`TlsAlloc`, `*ConditionVariable`, `TryEnterCriticalSection`) | 64 480 768–64 490 496 / `0x3abxxxx` |

Strip `--strip-all` et `EXPORT_GATE` varient sans effet. Même un
rebuild « bac/cache neufs » (`precreate-1711c`, bac `precreate-uwp-c`)
reste crashé : son bac est toujours en win32.

## Cause

**Thread model win32 vs posix.** En win32-threads, MinGW lie le
threading en statique sur TLS/`ConditionVariable` Win32
(`__gthr_win32_*`) ; en posix il importe `libwinpthread-1.dll`.
Le crash survient après la ligne build-id (donc après `DllMain`),
au premier usage threading. Exonérés : LTO (absent), `-O2/-O3`
(`texthreads -O2` crashe, `vtxcache2 -O3` boote), wgpu, code généré.

## Recette corrigée (à imposer à toutes les variantes)

1. Bac neuf ; `apt install g++-mingw-w64-x86-64-posix` ; vérifier
   `x86_64-w64-mingw32-g++ --version` = `14-posix` et
   `Thread model: posix`. **Rejeter tout 14-win32.**
2. Source = branche sur `76ae9448` + levier seul (+ `poll_wait.h`
   si absent) ; `PS3BASE_GENERATED_DIR=<out-gta>/ppu` (+ SPU dirs).
3. `cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake
   -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPS3BASE_BUILD_UWP_DLL=ON
   -DPS3BASE_UWP_PROFILE=gta -DPS3BASE_UWP_TITLE_ID=BLES02219
   -DWGPU_DIR=<wgpu-native v29.0.1.1> -DPS3BASE_BUILD_ID=<id≠unversioned>
   -DPS3BASE_EXPORT_GATE=OFF` ; `ninja ps3base_uwp` ;
   `strip --strip-all`.
4. Gate préflight : `libwinpthread-1.dll` présent, KERNEL32 ≤ 78,
   aucun `TlsAlloc`/`InitializeConditionVariable` ; livrer
   `libstdc++-6.dll` + `libgcc_s_seh-1.dll` + `libwinpthread-1.dll`.
