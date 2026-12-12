# Variante — priorité hôte ciblée `MainThread`/`RenderQueue` (`perf/guestprio`)

Base `76ae9448` (= `c36ba73b`) + `6eaa7668`, 2 fichiers, zéro `lv2/`
(`diff --stat` : `runtime/src/thread.cpp` +23, `runtime/src/platform/uwp_entry.cpp` +15).

## Paquet (NAS)

`_candidates/gta/guestprio-2220.dll(.json)` (+ `-preflight.txt`),
gta/BLES02219, GCC 14-posix (`Thread model: posix`, bac neuf
`guestprio-posix` `sbx_2qzm6cwuia`), strippée. 63 579 136 o
(`.text` 0x39df000, identique à `ppuprio-posix-2041` ; témoin
`witness-1950` 63 578 112 o / 0x39dedc0). md5
`4e0140d6f4d291a3a939117e8d52d52b` (relu en flux après dépôt, depuis
le bac et depuis noext). Build-id `guestprio-2220` lu dans la DLL
(1 occurrence). Préflight **OK** : delta PE 0, 6 exports,
`libwinpthread-1.dll` présente, KERNEL32 **77**, wgpu 51.

**Imports vs témoin** : 12/12 DLL identiques fonction par fonction
vs `witness-1950` (c36ba73b sans patch) — KERNEL32=77 des deux
côtés, `SetThreadPriority` déjà présent dans le témoin (`host.cpp`),
`SetPriorityClass` absent des deux côtés. Aucun import ajouté par
cette variante (à la différence de `procprio-2117`, 78).

## Changement (un seul)

`guest::body()` (`runtime/src/thread.cpp`) pose
`THREAD_PRIORITY_ABOVE_NORMAL` **uniquement** si le nom du thread
guest est `MainThread` ou `RenderQueue` — les deux producteurs du
FIFO RSX. Tous les autres threads PPU guest (audio, workers, spurs)
restent en `NORMAL`, contrairement à `ppuprio` (`e458dfb0`) qui les
montait tous. Le FIFO RSX est déjà en `HIGHEST` (`rsx.cpp`) ; le
producteur restait en `NORMAL` : son `put` tardif attendait la CPU
derrière le fond. Aucune affinité (placement `off` sur Xbox).
Kill-switch `PS3BASE_GUEST_PRIO=0` (sentinelle
`LocalState\guestprio_off` dans `uwp_entry.cpp`, même patron que
`probe_gpu`/`ppuprio_off` ; `env.txt` n'est pas lu) : sans rebuild,
retour au comportement `c36ba73b`.

## Attendu

Production plus régulière : `gap_prod_to_draw` ↓, spikes de
sérialisation ↓, trous d'attente ↓, fps stable. Réf. c36ba73b :
draw 22,0 ms, frame 39,8 ms, 2,8 % ≥50 ms. **Audio stable attendu** :
les threads audio restent `NORMAL` (contrairement à `ppuprio` et à
`procprio`) ; surveiller `audiops3` quand même. Si aucun effet : les
trous ne sont pas de la préemption hôte sur les producteurs.

## Recette corrigée (bac neuf, POSIX)

Code par GitHub : branche `perf/guestprio` poussée sur `origin`
(`6eaa7668`), `git clone` dans le bac — jamais de bundle sur noext.
`out-gta` (ppu 83 cpp, `spu_registry.cpp` md5 `ce0d697d…`) et
wgpu-native v29 (`pollless-wgpu`) reçus du NAS `_candidates/gta`
en flux (`smbclient` **dans le bac**) ; `poll_wait.h` build-local
(md5 `d213cbd5ed18a964b744462d52d482e3`, requis par
`rsx_renderer.cpp:2`, absent de `76ae9448`) ; dépôt final de la DLL
par `smbclient` dans le bac (`put`, jamais sur noext).
`rm -rf build`, cmake 3.31.6, ninja 1.12.1, **mingw 14-posix**
(`gcc/g++-posix` explicites via `toolchain-posix.cmake`),
`RelWithDebInfo`, `-DPS3BASE_BUILD_UWP_DLL=ON`, profil
`gta`/`BLES02219`, `-DPS3BASE_BUILD_ID=guestprio-2220`,
`-DPS3BASE_EXPORT_GATE=OFF`, `ninja -j8 ps3base_uwp` (317/317),
`strip --strip-all`. Aucun run, console non touchée.

Note bac : le `sandbox_create` initial a été refusé (storage Harbor
85,1 % > limite 85 %) ; 4 bacs arrêtés anciens supprimés
(`fifoaffinity-uwp`, `ps3-wine-d3d12`, `chunk1600-uwp`,
`vtxoffload-uwp`), puis création OK.
