# Recette de build — forensique (aucun run)

Base `76ae9448` (=réf `c36ba73b`) + levier seul ; code généré identique (`out-gta/ppu`, 85 fichiers) ; wgpu-native v29.0.1.1 ; aucun `-flto`.

- Saines : `c36ba73b`, `flipdecouple-1656` (bac `unif-uwp-xl`), `vtxcache2-1839` (bac neuf). GCC **14-posix**, 12 DLL dont `libwinpthread-1.dll`, KERNEL32 77. Tailles 63 582 720 / 64 439 808 o, `.text` `0x39dfa80` / `0x3aaf400`.
- Crashées à 0,1 s : `precreate-1711b/c`, `chunk1600-1811`, `vtxcache2-1838`, `asyncpipe-1837`, `texthreads-1811`, `e458dfb0`. Bacs `precreate-uwp*`, `asyncpipe-1837`, `ppuprio-1811` : GCC **14-win32**, 11 DLL sans winpthread, KERNEL32 88 (`TlsAlloc`, `*ConditionVariable`). 64,48–64,49 Mo, `.text` `0x3abxxxx`.

Type (`RelWithDebInfo -O2` vs `Release -O3`), `WGPU_DIR`, strip, `EXPORT_GATE` et cache varient sans effet : `precreate-1711c` (bac/cache neufs) crashe encore — bac win32.

Cause : thread model win32 (TLS/`ConditionVariable` statiques `__gthr_win32_*`) incompatible Xbox ; crash après build-id, au premier usage threading. Exonérés : LTO absent, `-O`, wgpu, code généré.

Recette imposée :

1. Bac neuf, `g++-mingw-w64-x86-64-posix` ; exiger `14-posix`/`Thread model: posix`, rejeter win32.
2. Branche `76ae9448`+levier (+`poll_wait.h` si absent) ; `PS3BASE_GENERATED_DIR=<out-gta>/ppu`.
3. `cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPS3BASE_BUILD_UWP_DLL=ON -DPS3BASE_UWP_PROFILE=gta -DPS3BASE_UWP_TITLE_ID=BLES02219 -DWGPU_DIR=<wgpu v29.0.1.1> -DPS3BASE_BUILD_ID=<id> -DPS3BASE_EXPORT_GATE=OFF` ; `ninja ps3base_uwp` ; `strip --strip-all`.
4. Gate : `libwinpthread-1.dll` présent, KERNEL32≤78, ni `TlsAlloc` ni `InitializeConditionVariable` ; livrer `libstdc++-6.dll`, `libgcc_s_seh-1.dll`, `libwinpthread-1.dll`.
