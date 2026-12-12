# PREFLIGHT-ABI — `dll-preflight.py` durci (threading MinGW)

Outil : `tools/dll-preflight.py` (copie de `/root/Dev/ps3/dll-preflight.py`,
utilisée par `lego-session-guardee.sh`/`sceller-dll.sh` via `$PREFLIGHT`) :
`python3 dll-preflight.py [--profile gta|lego] <dll>` — 0 = OK, 1 = refusé,
2 = illisible. Cause prouvée (2026-12-12) : une DLL MinGW **win32** (sans
`libwinpthread`) crashe au boot contre la `libstdc++-6.dll` posix livrée
(`std::mutex`/`filebuf` de tailles différentes, premier objet touché :
`settings::load`). L'ancien pré-vol (delta PE + export + wgpu≥40) laissait
passer ces DLL ; il refusait en outre la référence `c36ba73b` (queue COFF).

## Profil `gta` (défaut ; auto-détecté si `BLES02219`/`bin/gta`) — bloquant

- `libwinpthread-1.dll` importée ; `KERNEL32.dll` = **77** fonctions
  (réf. `c36ba73b`/`vtxcache2-1839`) ; aucun `TlsAlloc`/`TlsSetValue`/
  `InitializeConditionVariable`/`WakeConditionVariable`/`SleepConditionVariable*`
  (+ `TlsFree`/`WakeAllConditionVariable`) dans les imports ;
- ensemble des DLL importées == les 12 de `dll-gta-ref-c36ba73b.dll`
  (comparaison insensible à la casse ; fonctions ajoutées dans une DLL
  déjà présente tolérées, ex. `wgpuDeviceCreateRenderPipelineAsync`) ;
- étiquettes `GCC: (GNU) *` : `14-posix` requis, `14-win32` refusé
  (`13-win32` toléré : artefacts `.o` du builder, présents aussi en réf.) ;
- 6 exports nommés + `ps3base_uwp_main`, build id présent (valeur ou
  `unversioned` explicite — cas de la référence). Extraction à l'ancre
  exacte : `ps3base_build_id` est la chaîne directement adjacente avant
  `unversioned`, lui-même adjacent à `id %s` (bloc
  `<id>\0unversioned\0[-dirty\0|ID UNVERSIONED\0-dirty\0]id %s\0build\0` ;
  le littéral `ID UNVERSIONED` est décorrélé). `unversioned` explicite
  seulement si aucun id plausible n'est adjacent — jamais via une fenêtre
  arbitraire (l'ancien `anchor+40` donnait un faux « unversioned » pour
  tout id ≥17 car., ex. `asyncpipe-posix-2043`). Tests :
  `tools/test_dll_preflight_build_id.py` ;
- `delta PE == 0`, sauf queue = table COFF seule
  (`PointerToSymbolTable` juste après les sections, table des chaînes
  terminant le fichier) : c'est le cas de `c36ba73b`/`precreate-1659`.

## Profil `lego` (auto-détecté si `NPUB31708`/`bin/lego`) — ABI en alerte

La prouvée `a34257f7` est elle-même win32 (KERNEL32 90, `GCC 14-win32`) et
boote : l'ABI ci-dessus y est affichée en **AVERTISSEMENT**, jamais bloquante.
Restent bloquants : delta PE, 6 exports + `ps3base_uwp_main`, wgpu≥40,
build id, ensemble des DLL == profil lego (11 DLL). Forcer
`--profile gta` sur une DLL LEGO la refuse (utile en diagnostic).

## Validation corpus (2026-12-12, lecture seule, aucun run console)

| DLL | md5 (8) | verdict | motifs |
|---|---|---|---|
| `dll-gta-ref-c36ba73b.dll` | `c36ba73b` | **OK** | réf. posix ; queue COFF admise ; build id « `unversioned` explicite » (aucun id adjacent) accepté |
| `async-20261212.dll` (NAS) | `b188c1f6` | **OK** | id `async-20261212` lu à l'ancre exacte (flux NAS) |
| `ppuprio-20261212.dll` (NAS) | `d27e9798` | **OK** | id `ppuprio-20261212` lu à l'ancre exacte (flux NAS) |
| `asyncpipe-posix-2043.dll` (NAS) | `1b8589ed` | **OK** (extraction) | id long (20 car.) désormais lu ; l'ancien `anchor+40` lisait « unversioned » |
| `vtxcache2-1839.dll` (NAS `_candidates/gta/`) | `57268e84` | **OK** | même ABI que la réf. |
| `interleave-1720.dll` (NAS, relu md5 `5edcf7f7…`) | `5edcf7f7` | **OK** | posix, 12/12 DLL |
| `asyncpipe-1837.dll` (NAS) | `28d1a0b6` | REFUSÉ | pas de `libwinpthread`, KERNEL32 87, TLS/CondVar, `14-win32` |
| `texthreads-1811.dll` (NAS) | `fdb55195` | REFUSÉ | idem |
| `e458dfb0-2026-12-12.dll` = ppuprio-1811 (NAS) | `64877ba5` | REFUSÉ | idem |
| `precreate-1659.dll` (worktree) | `a39bea11` | REFUSÉ | idem (+ queue COFF admise) |
| `dll-lego-proven-a34257f7.dll` | `a34257f7` | OK (profil lego) | win32 : 4 avertissements ABI |

Non récupérables au moment du contrôle (aucune copie locale >50 Mo
conservée, absentes du NAS `_candidates/gta/`) : `precreate-1711*`,
`chunk1600-1811`, `flipdecouple-1656` — à revalider dès redépôt
(`pe_all.txt` historique : `precreate-1711c` win32, KERNEL32 87, sans
`libwinpthread` → sera refusé). Sorties complètes :
`/tmp/opencode/preflight-abi/*.txt` (référence : `dll-gta-ref-c36ba73b.txt`).

Conséquence : toute candidate GTA construite par le bac win32 par défaut
(`x86_64-w64-mingw32-g++`) est refusée avant session ; reconstruire avec
`x86_64-w64-mingw32-g++-posix` (cf. `abi-proof.md`).
