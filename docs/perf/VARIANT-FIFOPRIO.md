# Variante — priorité hôte du seul thread FIFO (`perf/fifoprio`)

Base `76ae9448` (= `c36ba73b`) + `5c58350c`, 2 fichiers, zéro `lv2/object.h`
(`diff --stat` : `runtime/src/lv2/rsx.cpp` +38/-1,
`runtime/src/platform/uwp_entry.cpp` +15). Famille **b** (anti-spike,
attente au flip) : `WAIT-MAP.md` (`807f3cbf`) + `FLIP-WAIT-EVIDENCE.md`
(`4a5a6984`) placent l'attente sur le thread FIFO (`pending_flip`/tick
vblank) ; `PERFRAME-REGRESSION.md` montre que le **résidu** `gap − draw ≥
24,6 ms` prédit les images lentes (**F1 0,72**) bien mieux que le travail
de draw. Si ce résidu est un réveil d'ordonnanceur, la priorité du thread
FIFO est le levier direct — et elle ne change pas un pixel.

## Paquet (NAS)

`_candidates/gta/fifoprio-0210.dll(.json)` (+ `-preflight.txt`),
gta/BLES02219, GCC 14-posix (`Thread model: posix`, bac neuf
`fifoprio-posix` `sbx_34couwqqjg`), strippée. 63 579 648 o
(`.text` 0x39df200 ; témoin `witness-1950` 63 578 112 o / 0x39dedc0).
md5 `2492e66a03924f5b21962d3069815398` (relu en flux après dépôt, depuis
le bac et relecture NAS). Build-id `fifoprio-0210` lu dans la DLL
(1 occurrence, ancre exacte du préflight). Préflight **OK** (exit 0) :
delta PE 0, 6 exports, `libwinpthread-1.dll` présente, KERNEL32 **77**,
wgpu 51, aucun `TlsAlloc`/`ConditionVariable`, GCC 14-posix.

**Imports vs témoin** : 12/12 DLL identiques fonction par fonction
vs `witness-1950` (c36ba73b sans patch, md5 `078a9bb5…`) — KERNEL32=77
des deux côtés, `SetThreadPriority` déjà présent dans le témoin
(`host.cpp`), `GetThreadPriority`/`SetPriorityClass` absents des deux
côtés. Aucun import ajouté par cette variante (à la différence de
`procprio-2117`, 78).

Chaînes présentes dans la DLL : `fifoprio-0210` (build-id),
`fifoprio: prio=%d set=%s get=%d err=%d off=%d`,
`fifoprio 5s: idle_sleeps … spin_hits …`,
`PS3BASE_FIFO_PRIO` (×3), `fifoprio_off`.

## Antécédent qui choisit le niveau

Sur `76ae9448`, le thread FIFO est **déjà** en
`THREAD_PRIORITY_HIGHEST` (`rsx.cpp:510`, `host::set_priority`) — c'est
documenté dans les fiches `ppuprio`/`guestprio` (« Le FIFO RSX est déjà
en `HIGHEST` »). Poser `HIGHEST` serait un **no-op**. Le seul niveau
dynamique supérieur en classe `NORMAL` est
**`THREAD_PRIORITY_TIME_CRITICAL` (15)** : c'est celui choisi, un cran
au-dessus de `HIGHEST` (relatif 14 → 15 dans la table Win32), pas un
saut de classe processus.

## Changement (un seul)

`fifo_thread()` (`runtime/src/lv2/rsx.cpp`) pose
`THREAD_PRIORITY_TIME_CRITICAL` **uniquement pour le thread FIFO**
(`RSX FIFO`), au démarrage de ce thread, avant la boucle d'exécution.
Aucun autre thread n'est touché : ni les threads PPU guest, ni l'audio,
ni le processus (pas de `SetPriorityClass`). Aucune affinité
(`fifoaffinity` est une variante distincte). Kill-switch
`PS3BASE_FIFO_PRIO=0` (sentinelle `LocalState\fifoprio_off` dans
`uwp_entry.cpp`, même patron que `probe_gpu`/`ppuprio_off` ;
`env.txt` n'est pas lu) : sans rebuild, le FIFO reste à `HIGHEST` =
comportement `76ae9448` exact.

Journal au démarrage du thread FIFO :
`fifoprio: prio=… set=ok get=…` (`get` = valeur demandée si `set=ok` ;
pas de `GetThreadPriority` pour ne pas ajouter d'import KERNEL32).
Par fenêtre 5 s : `fifoprio 5s: idle_sleeps …/s spin_hits …/s
spin/sleep … total_spin …` — `spin_hits` = yields d'`idle_wait` avant
le sleep, `idle_sleeps` = sleeps ; le ratio dit si le réveil est
dans le spin ou dans le sleep.

## Critère de décision (session Xbox, A/B même minute)

Levier famille b : on ne juge **pas** sur `draw`. On juge sur le
résidu d'attente :

| Métrique | Attendu si le résidu est un réveil FIFO | Réf. c36ba73b |
|---|---|---|
| `wait_ms` / résidu `gap − draw` | **↓** (images avec résidu ≥24,6 ms en baisse) | résidu prédit F1 0,72 |
| `gap` par image (médiane) | ↓ ou stable, resserré | frame méd. 39,8 ms |
| spikes/min (≥50 ms) | **↓** | 2,8 % ≥50 ms |
| p99.9 `gap` | **↓** | — |
| `draw` ms | **inchangé** (témoin négatif : si `draw` bouge, ce n'est pas ce levier) | 22,0 ms |
| `fifoprio: prio=15 set=ok` au boot | présent (sinon variante inerte : rejeter) | — |
| `idle_sleeps`/`spin_hits` 5 s | `idle_sleeps/s` ↓ si le réveil était retardé | sleeps/s 123–203 (`WAIT-MAP`) |

**Verdict** : adopter si résidu/`wait_ms` et spikes-min/p99.9 baissent
à `draw` constant. Rejeter si aucun effet (le résidu n'est pas un
retard de réveil du FIFO) ou si le prix ci-dessous apparaît.

## Risque — famine audio/PPU à surveiller

`TIME_CRITICAL` est le niveau dynamique maximal : si le FIFO sature un
cœur (spin `idle_wait` 256 yields puis sleep 1 ms), il peut affamer
les threads PPU et **l'audio**. Surveiller dans la session :
`audiops3` (crachis/trous audio), fps global (baisse = famine),
`idle_sleeps/s` anormalement bas avec CPU FIFO à 100 %. Filet sans
rebuild : poser `LocalState\fifoprio_off` (vide) → retour `HIGHEST`
exact. Si famine observée : rejeter la variante (ne pas monter
davantage).

## Image identique, par construction

Aucun pixel, aucun ordre de draw, aucune valeur guest ne change : seul
l'ordonnanceur hôte choisit quand le thread FIFO tourne. Le rendu est
**identique par construction** ; seule la cadence des réveils
(`pending_flip`, tick vblank, `put`) peut changer. C'est le seul
levier de la famille qui ne peut pas dégrader l'image — il ne peut
que la retarder ou la rendre à l'heure, ou affamer l'audio/PPU
(risque ci-dessus).

## Recette corrigée (bac neuf, POSIX)

Code par GitHub : branche `perf/fifoprio` poussée sur `origin`
(`5c58350c`), `git clone` dans le bac — jamais de bundle sur noext.
`out-gta` (ppu 83 cpp, `spu_registry.cpp` md5 `ce0d697d…`) reçu du NAS
`_candidates/gta` en flux (`smbclient` **dans le bac**) ;
wgpu-native v29 (`guestprio-wgpu.tgz`, `wgpu_native.dll` md5
`31dbe7d2…`) reçu du NAS en flux ; `poll_wait.h` build-local (md5
`d213cbd5ed18a964b744462d52d482e3`, requis par `rsx_renderer.cpp:2`,
absent de `76ae9448`). Bac neuf `fifoprio-posix` (`sbx_34couwqqjg`),
`rm -rf build`, cmake 3.31.6, ninja 1.12.1, **mingw 14-posix**
(`gcc/g++-posix` explicites via `toolchain-posix.cmake`),
`RelWithDebInfo`, `-DPS3BASE_BUILD_UWP_DLL=ON`, profil
`gta`/`BLES02219`, `-DPS3BASE_BUILD_ID=fifoprio-0210`,
`-DPS3BASE_EXPORT_GATE=OFF`, `ninja -j8 ps3base_uwp` (306/306),
`strip --strip-all`. Dépôt DLL par `smbclient` **dans le bac** vers
`_candidates/gta/` (md5 relu en flux). Aucun run, console non touchée.
