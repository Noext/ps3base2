# Variante — résolution des timers Win32 (`perf/timeres`)

Base `76ae9448` (= `c36ba73b`) + `49ae9664`, 2 fichiers, zéro rendu,
zéro logique de tick (`diff --stat` : `hostsleep.cpp` +98,
`uwp_entry.cpp` +8, 0 suppression).

## Paquet (NAS)

`_candidates/gta/timeres-2345.dll(.json)`, gta/BLES02219, GCC
14-posix (`toolchain-posix.cmake`, bac neuf `timeres-xl` (xlarge), dossier
`build-fresh` neuf), strippée `x86_64-w64-mingw32-strip --strip-all`.
Build-id `timeres-2345` lu dans la DLL (1 occurrence). md5
`991bc91ee5dd92a6073ca64dfcfb3ab4`, taille 63 579 648 o, `.text
0x039df200` (witness-1950 : 63 578 112 o, `.text 0x39dedc0` : +1 536 o,
`.text` +848 o — patch seul). Préflight `--profile gta` **OK**
(bac `timeres-xl`, sortie `preflight.log` du bac) : 12 DLL dont
KERNEL32=77, `WINMM.dll=1` inchangé (déjà dans le jeu de référence),
`libwinpthread-1.dll` présente, delta PE 0/COFF seule, 6 exports dont
`ps3base_uwp_main`, build-id présent, wgpu_native 51, modèle MinGW
posix, GCC 14-posix. Dépôt NAS relu : md5 NAS = md5 bac (`991bc91e…`,
`cmp` OK).
Bac-only (hors commit) : `poll_wait.h` (md5 `d213cbd5…`),
`cmake/toolchain-posix.cmake` (md5 `8374f61c…`),
`out-gta` + `third_party/wgpu-native` repris des builds prouvés.

## Changement

Famille b (attente au flip). `FLIP-WAIT-EVIDENCE` (`4a5a6984`) établit :
le flip n'attend aucun vsync Xbox ni fence ; il attend le tick logiciel
59,94 Hz (`vblank_thread`, `sleep_until_ns(16 683 333 ns)`), aligné en
moyenne mais dispersé de ±3 ms par image (distance médiane au multiple
de 16,68 ms = 2,4–3,6 ms) → des images glissent d'un vblank entier.

État mesuré à `76ae9448` : `sleep_until_ns` Win32 attend déjà sur un
`CreateWaitableTimerEx` `CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`
(`hostsleep.cpp:22-25`), et `host::init_timers()` appelle déjà
`timeBeginPeriod(1)` une fois depuis `main()` (`host.cpp:306`,
`main.cpp:271` ; `winmm` lié, `CMakeLists.txt:84/345`). Ce qui n'était
**pas** garanti : que la période 1 ms reste en vigueur quand les
threads vblank/audio dorment réellement (une autre bibliothèque du
processus peut appeler `timeEndPeriod`, et un timer haute-résolution
sans période processus 1 ms réveille toujours sur le tick système), et
rien ne mesurait l'erreur de réveil.

Ce patch : réaffirme `timeBeginPeriod(1)` paresseusement au premier
sommeil temporisé (`sleep_us`/`sleep_until_ns`), résolu dynamiquement
depuis le `winmm` déjà lié (0 nouvelle DLL dans la table d'imports —
vérifié : WINMM=1 avant et après), résultat `TIMERR` journalisé avec
`timeGetDevCaps` (premier mot, aucun layout recopié). Sonde
`timeres: wake_err_us p50=… p95=… max=… n=60 period_us=…` dans
`sleep_until_ns` : erreur de réveil = `now_réveil − steady_ns_attendu`
(µs, clampée ≥0), fenêtre de 60 ticks, tri par insertion. La fenêtre
couvre les trois appelants (vblank 16,68 ms, audio 5,33 ms,
fps-unlock) ; `period_us` (médiane de la fenêtre) sépare les cadences.
Défaut explicite `PS3BASE_TIMER_RES=1` posé dans `uwp_entry.cpp`
seulement si la variable est absente (un `=0` opérateur est respecté).
Kill-switch `PS3BASE_TIMER_RES=0` : aucun `timeBeginPeriod`, sonde
éteinte, chemin historique octet pour octet. Logique du tick et rendu
inchangés.

## Attendu

Images ≥50 ms par minute en baisse et p99 en baisse sur route
identique ; les images à 3 vblanks devraient diminuer. Ligne
`timeres: wake_err_us …` : preuve directe que l'échéance est mieux
tenue (p95/max en baisse vs la dispersion ±3 ms de `FLIP-WAIT-EVIDENCE`).
Contrôle A/B : même route, `PS3BASE_TIMER_RES=0` = référence.

## Contrôles avant livraison (bac)

- `git diff --stat 76ae9448..49ae9664` : `hostsleep.cpp` +98,
  `uwp_entry.cpp` +8, zéro `lv2/`, zéro rendu.
- Préflight `--profile gta` OK : 12 DLL dont KERNEL32=77, WINMM=1
  (inchangé, déjà dans le jeu de 12), 6 exports, build-id lu, GCC 14-posix.
- Taille 63 579 648 o, `.text 0x039df200` (witness-1950 : 63 578 112 o,
  `.text 0x39dedc0` ; delta = patch seul).
- `strings` DLL : build-id `timeres-2345`, `PS3BASE_TIMER_RES`,
  `timeBeginPeriod`, `timeres: wake_err_us p50=%lld …` présents.
- Dépôt NAS par `smbclient` lancé dans le bac vers `_candidates/gta/`,
  md5 relu en flux et comparé au md5 du bac. Aucun run console.
