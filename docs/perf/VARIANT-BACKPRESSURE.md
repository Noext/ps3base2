# VARIANT-BACKPRESSURE — où l'invité attend le GPU (mesure seule, aucun run)

Préalable au choix entre (GPU wait dominant → réduire le travail en vol) et
(waits faibles → profiler le PPU) pour les 16–45 ms manquantes par image
(`GUEST-BOUND.md` : `draw` ≈ 24 ms médian, gap 40–70 ms, reste 16–46 ms
invité non attribué ; signe (b) : `put_wait` monté à 9,59 ms dans
`finishgate` pendant que le travail en vol grossissait).

## Ce que la sonde mesure

Branche `perf/backpressure` depuis `76ae9448` (`= c36ba73b`), commit
`27b928f7` (+ sonde, aucun changement de rendu ni de sémaphore). Armée par
`PS3BASE_BACKPRESSURE` (lue paresseusement, l'UWP pose l'environnement
après le chargement de la DLL ; désarmée = une branche prédictible par
point d'entrée, comme les hooks frametimeline). Fenêtre de 60 bornes de
trame (`present_frame` sur le chemin wgpu, `begin_frame` sur le chemin
Vulkan — la session imprime le chemin qui a présenté), ligne unique remise
à zéro après émission :

```
backpressure: ring_wait_ms p50/p95/max fence_wait_ms p50/p95/max put_wait_ms p50/p95/max sema_wait_ms p50/p95/max stalls=n queue_proxy_max=m ring_miss=k
```

Quatre familles d'échantillons (µs, triés par fenêtre, valeurs en ms) :

- **`put_wait`** — étirement de famine FIFO : premier `get==put` observé
  dans `lv2::fifo_thread` → premier paquet suivant (même définition que
  frametimeline ; un échantillon par étirement, le `put_wait` niveau trame
  est la somme des étirements). C'est le « l'invité n'a rien mis dans la
  file » — s'il est long, la production attend autre chose que le GPU.
- **`sema_wait`** — durée de `semaphore_wait()` (méthode 0x68, mot différent
  de la valeur attendue) : le thread FIFO attend le relâchement GPU du mot
  sémaphore. Un échantillon par acquire raté, y compris ~0.
- **`fence_wait`** — toute attente bloquante sur achèvement GPU que le
  thread de rythme peut toucher : `vkWaitForFences` de `presenter::
  begin_frame` (chemin Vulkan) et `CommandEncoderFinish` +
  `QueueSubmit` de fin de trame `wgpu::present_frame` (chemin wgpu — voir
  ci-dessous pourquoi).
- **`ring_wait`** — sur le chemin wgpu il n'y a **aucune** attente de ring :
  `ring_take_pooled()` rend `nullptr` quand aucun ring du pool n'est libéré
  et l'appelant crée un nouveau buffer (« jamais d'attente de fence »).
  Le substitut observable mesuré est la durée de ce
  `wgpuDeviceCreateBuffer` sur miss du pool — le coût payé à la place de
  l'attente d'une fence. Deux compteurs l'accompagnent : `ring_miss`
  (miss avec pool non vide, pas le démarrage) et `queue_proxy_max`
  (`submits_issued − submits_done`, théorie de file de la même famille que
  `finishgate-nth`, sampled à chaque `present_frame`). Sur le chemin
  Vulkan, l'attente fence **est** l'attente de slot, donc `ring_*` reste à 0.

`stalls=n` = nombre d'échantillons ≥ 1 ms toutes familles confondues dans
la fenêtre (seuil explicite, choisi pour être comparable au 9,59 ms du
`finishgate` : un `put_wait` de cette taille compte 1).

## Lecture — la décision que la mesure tranche

À appliquer par fenêtre stable, hors boot, sur la même session que les
autres compteurs (draw CPU, flips) :

| Observation | Lecture | Décision |
|---|---|---|
| `ring_wait`+`fence_wait`+`sema_wait` p95 ≪ gap (16–45 ms) **et** `queue_proxy_max` petit (0–2) **et** `ring_miss` ~0 | Aucune attente GPU mesurable : la file est vide quand la production en a besoin | Le manque est du travail CPU invité (PPU hors draw) ou des blocages non-GPU (verrous/I/O/audio, cas (c)) → **profiler le PPU** (échantillonnage des piles PPU entre deux soumissions), pas de levier file |
| `queue_proxy_max` élevé (3+) et/ou `ring_miss` régulier, avec `fence_wait`/`ring_wait` p95 de l'ordre du gap | La production bute sur le GPU : submits non terminés, rings créés au lieu d'attendre | **Backpressure** → réduire le travail en vol (moins de soumissions/chunks en attente, profondeur de file bornée), pas le CPU ; confirmer par A/B |
| `put_wait` p95 domine (étirements FIFO longs) avec waits GPU faibles | L'invité ne produit pas (`get==put` prolongé) — famine, pas attente | Le manque est en amont du FIFO (production PPU) → profiler le PPU ; un `put_wait` croissant avec la file en vol (signe `finishgate`) pointe au contraire vers la ligne précédente |
| `sema_wait` p95 domine | Le thread FIFO attend le mot sémaphore relâché par le GPU | Attente d'achèvement déguisée : même décision que backpressure (réduire le travail en vol / la profondeur), en nommant le site d'acquire |

Seuils de lecture suggérés : somme des p95 des trois waits GPU approchant
la moitié du gap (≥ 8–20 ms) = backpressure dominante ; < 2 ms = waits
négligeables, le reste est du CPU invité. `stalls` donne le nombre de
waits ≥ 1 ms par fenêtre de 60 — si `stalls` est de l'ordre de quelques
centaines, les waits portent la fenêtre ; s'il est ~0, ils ne portent rien.

Antécédents : `finishgate-nth` (`queue_proxy = submits_issued −
submits_done`, `inflight_max`) a établi que la fin de trame wgpu n'attend
jamais une fence (`ring_take_pooled` crée) ; `GUEST-BOUND.md` a nommé les
trois explications (a) travail PPU, (b) backpressure, (c) blocages. Cette
sonde est l'instrument qui les sépare sur la base `76ae9448` : elle
chronomètre les trois waits au lieu de les déduire.

## Build livré (bac neuf POSIX, recette témoin corrigée)

Bac Harbor **neuf** `gta-backpressure-0245` (`sbx_uwoufymxde`, xlarge,
Debian 13 de base + cmake 3.31.6/ninja/mingw-w64-posix installés dans le
bac), clone `git` direct de `perf/backpressure` @`27b928f7` depuis GitHub
(aucun bundle/archive sur noext ; `out-gta` + `wgpu-native` repris du bac
témoin par lien signé `gridanchor-inputs.tgz`, md5
`6e97f80530e6937401de45eafb77879d` vérifié des deux côtés).
Recette témoin : `cmake/toolchain-posix.cmake` (md5 `8374f61c…`, GCC
14-posix explicite), `RelWithDebInfo`, `PS3BASE_BUILD_UWP_DLL=ON`,
`PS3BASE_EXPORT_GATE=OFF`, `PS3BASE_UWP_PROFILE=gta`,
`PS3BASE_UWP_TITLE_ID=BLES02219`, `GENERATED_DIR=out-gta/ppu`,
`SPU_NATIVE_GEN_DIR=out-gta/gen/spu`, `GOWA_SPU_GENERATED_DIR=out-gta/spu`,
`WGPU_DIR=third_party/wgpu-native`, cible `ps3base_uwp` seule, `-j8`,
`x86_64-w64-mingw32-strip --strip-all`
(+ `runtime/include/runtime/poll_wait.h` build-local md5 `d213cbd5…`,
même provenance que le témoin — requis par `rsx_renderer.cpp:2`, absent de
`76ae9448`).
`PS3BASE_BUILD_ID=backpressure-0245`. Artefact :
`_candidates/gta/backpressure-0245.dll` (md5
`82a3a4887a73a3a1e64edd6ad1b13653` relu en flux NAS = bac = JSON,
63 585 280 o, `.text 0x39e0340`) + `.json` (`fields_to_extract`, md5
`412e673c…` relu en flux, conforme). Dépôt NAS par `smbclient` lancé
dans le bac (87 Mo/s). Préflight `dll-preflight.py --profile gta` **OK**
(rc 0, bac `gta-backpressure-0245`, sortie `preflight.log` du bac) :
12 DLL dont `KERNEL32=77`, `libwinpthread-1=11`, `wgpu_native=51`,
exports 6/6 dont `ps3base_uwp_main`, delta PE = 0/COFF seule, build-id
`backpressure-0245` lu à l'ancre exacte, GCC 14-posix. Chaînes binaires
(bac et NAS relus en flux) : `backpressure:` ×1 ASCII,
`backpressure-0245` ×1 ASCII. Aucun run console dans cette livraison.
