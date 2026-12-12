# V8 ppuprio — priorité hôte du producteur guest

## Paquet (rebuild posix 2041)

- **Artefact** : `ppuprio-posix-2041.dll` — profil `gta`/BLES02219, wgpu,
  cible `ps3base_uwp` (mingw64 **posix**, bac Harbor neuf `ppuprio-posix`), strippée.
- **Taille** : 63 579 136 octets (witness-1950 : 63 578 112, +1 024 ;
  interleave-1720 : 63 587 840).
- **md5** : `80b0b453c00cab1f4dd6aa0c6dbc63ac`
- **Id runtime** : `ppuprio-posix-2041` (chaîne présente 1× dans la DLL,
  voisinage `\0unversioned\0-dirty\0id %s\0build\0` ; le préflight affiche
  « unversioned (explicite) » — faux positif de son heuristique d'ancre,
  `ID UNVERSIONED` présent dans le voisinage la court-circuite).
- **PE Time/Date** : `Sat Dec 12 20:01:55 2026 UTC`.
- **Sections** : `.text 0x39df000` (interleave-1720 `0x39e0e00`,
  witness-1950 `0x39dedc0`, flipdecouple-1656 `0x39dfa80`) ;
  `.data 0x5800`, `.rdata 0x16e600`.
- **Dépôt NAS** : `//192.168.100.100/xbox-dev/_candidates/gta/ppuprio-posix-2041.dll(.json)`
  (+ `-preflight.txt` au même endroit) ; md5 relu en flux après dépôt.
- **Recette corrigée** : arbre vierge `76ae9448` (`git archive`) + seul
  patch `e458dfb0` (`thread.cpp` +21, `uwp_entry.cpp` +15, `git apply`
  vérifié, aucun `lv2/object.h`) ; `poll_wait.h` build-local (md5
  `d213cbd5ed18a964b744462d52d482e3`, requis par `rsx_renderer.cpp:2`) ;
  `out-gta` (ppu 83 cpp) + wgpu-native v29 copiés ; bac neuf
  `ppuprio-posix`, `rm -rf build`, cmake 3.31.6, ninja 1.12.1,
  **mingw 14-posix** (`Thread model: posix`), `RelWithDebInfo`,
  `-DPS3BASE_EXPORT_GATE=OFF`, `-j8`, `strip --strip-all`.
  Aucun run, console non touchée.
- `ppuprio-1811` / `e458dfb0-2026-12-12` (md5 `64877ba5…`) : build
  **win32** (sans `libwinpthread`, KERNEL32 88, `TlsAlloc`/
  `*ConditionVariable`), **REFUSÉE au préflight et crashée au boot**
  — remplacée par ce rebuild posix. Ne pas tester 1811.

## Préflight (requis avant session)

`python3 tools/dll-preflight.py --profile gta ppuprio-posix-2041.dll` →
**VERDICT: OK** (sortie : `ppuprio-posix-2041-preflight.txt` sur le NAS).
Modèle MinGW **posix** détecté (300× `GCC: (GNU) 14-posix`, aucun
`14-win32`), ensemble DLL 12/12 OK, `libwinpthread-1.dll` présente,
KERNEL32 **77**, `ps3base_uwp_main` exporté (6/6), `wgpu_native.dll` 51 fonc.,
build-id présent (affiché « unversioned (explicite) » par l'heuristique
d'ancre du préflight ; la valeur réelle `ppuprio-posix-2041` est dans la DLL),
delta PE = 0.

## Diff imports/exports vs référence c36ba73b

Exports **identiques** à la référence (6/6). Imports : **12 DLL des deux
côtés**, 11 identiques fonction par fonction vs `c36ba73b`
(KERNEL32=77 inclus). Seul écart : `libstdc++-6.dll` (161 = 161) :
`_M_replace`/`_M_append` à la place de `resize` (char/wchar), internes
`std::string` — artefact de la recette posix, présent aussi sur
`flipdecouple-1656`/`interleave-1720`/`witness-1950` (qui démarrent),
pas imputable au levier. `IMPORTS_IDENTICAL` au sens strict = **False**
(ce seul écart documenté).

## Changement (un seul)

`guest::body()` (`runtime/src/thread.cpp`) pose
`THREAD_PRIORITY_ABOVE_NORMAL` sur chaque thread PPU guest.
Le FIFO RSX est déjà en `HIGHEST` (`rsx.cpp:510`) ; le producteur
(`MainThread`, `RenderQueue`) restait en `NORMAL` : son `put` tardif
attendait la CPU derrière le fond. Aucune affinité (placement `off`
sur Xbox). Kill-switch `PS3BASE_PPU_PRIO=0` (sentinelle
`LocalState\ppuprio_off` dans `uwp_entry.cpp` ; `env.txt` n'est pas lu) :
sans rebuild, retour au comportement `c36ba73b`.

## À voir

Production plus régulière : `gap_prod_to_draw` ↓, spikes de
sérialisation ↓, fps stable. Réf. c36ba73b : draw 22,0 ms, frame
39,8 ms, 2,8 % ≥50 ms.

## Risque

Famine fond/audio si le guest sature un cœur ; surveiller
`audiops3`. Si aucun effet : les trous ne sont pas de la préemption hôte.
