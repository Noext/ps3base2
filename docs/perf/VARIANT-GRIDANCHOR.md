# VARIANT-GRIDANCHOR — grille ancrée `t0 + k·P` (BUILD only, aucun run)

Famille **b** (flip-wait). Branche `perf/gridanchor`, commit candidat
`a41410d6` sur `76ae9448` (= `c36ba73b`). **Aucun run, aucune console.**

## Paquet (NAS, relu en flux)

`_candidates/gta/gridanchor-0011.dll` + `.json`, dépôt
`smbclient` depuis le bac `gta-gridanchor-0104` (`sbx_4umh56vex3`,
xlarge, neuf) vers `//192.168.100.100/xbox-dev/_candidates/gta/`.

- **md5 DLL `afdfe955e4eac2d9119753c3d6782319`**, taille **63 580 672 o**
  (witness-1950 : 63 578 112 o, **Δ +2 560 o**).
- **md5 JSON `25c67df8ad14f0fefb1f4b411dd7a66d`**, 2 477 o.
- **`.text` `0x039df500`** (`VirtualSize`, objdump) ; témoin `0x39dedc0`,
  **Δ `0x740` (+1 856 o)** ; le pré-vol affiche `SizeOfRawData`
  `0x39df600` (Δ `0x840`, +2 112 o — arrondi fichier `0x100`).
  Taille et `.text` ≈ témoin : patch seul.
- **Préflight `--profile gta` OK** : 12 DLL == référence,
  `libwinpthread-1.dll` présente (11), `KERNEL32=77`, aucun import
  interdit, delta PE 0 (COFF seule), 6 exports dont
  `ps3base_uwp_main`, `wgpu_native.dll` 51, build-id `gridanchor-0011`
  lu à l'ancre exacte, modèle MinGW posix, GCC 14-posix.
- **Relecture NAS en flux** (depuis le bac puis depuis noext,
  `smbclient -Tc - | tar -xOf - | md5sum`, aucune copie locale) :
  bac = NAS = JSON pour la DLL et le JSON.
- Recette témoin corrigée : `cmake/toolchain-posix.cmake`
  (md5 `8374f61c…`, GCC 14-posix), `poll_wait.h` build-local
  (md5 `d213cbd5…`, absent de l'arbre `76ae9448`), `out-gta`
  (118 Mo) + `third_party/wgpu-native` (13 Mo) repris du bac témoin
  `witness-posix` par lien Harbor signé, md5 vérifiés,
  `PS3BASE_BUILD_UWP_DLL=ON`, `PS3BASE_EXPORT_GATE=OFF`,
  `PS3BASE_BUILD_ID=gridanchor-0011`, `-j8`, `strip --strip-all`.

## Changement (`runtime/src/lv2/rsx.cpp` seul, +131/−6)

Mécanisme unique : **échéance suivante = `t0 + k·P`** (k incrémenté),
jamais `now + P` ; échéance déjà passée de ≥ 1 période = **pas de
sommeil** + **resync de `k` sur l'horloge** (k saute à la première
échéance future, échéances intermédiaires consommées **sans**
rattrapage en rafale) ; retard < 1 période = `deadline + P`.
**Aucun saut de trame** (chaque paquet `0x102` produit un
`present` + `flip_done`, chaque itération du tick émet un tick
complet), **aucun changement de rendu**. Deux grilles ancrées à
l'identique dans ce fichier, sonde commune :

- **Limiteur fps-unlock du flip** (`case 0x102`) : historique
  `next_flip = (next_flip && now − next_flip < P) ? next_flip + P :
  now + P` — dès qu'une échéance est manquée d'au moins une période,
  la grille se ré-ancre sur `now + P`, donc sur le retard, à chaque
  image (dispersion ±3 ms/image de FLIP-WAIT-EVIDENCE). C'est le site
  gouvernant sur Xbox : `GOWA_FPS_UNLOCK=1` appliqué par
  `settings::apply_env()` (défaut `fps_limit=1`, confirmé en log de
  session réel), donc `hooks::fps_unlock_active()` est vrai et le
  flip attend ici, pas sur `pending_flip`/tick vblank. `P = 1e9 /
  fps_unlock_target() / time_scale()` (REFRESH_HZ invité si sain
  20–130, sinon 59,94).
- **Tick vblank 59,94 Hz** (`vblank_thread`) : historique
  `next += P` depuis `t0` (déjà ancré en principe, contrairement à
  la description « `now + P` » du brief d'origine qui ne vaut que
  pour le limiteur ci-dessus) — mais `P = period_ns / time_scale()`
  est **tronqué** à chaque itération (`period_ns = 16 683 333 ns`)
  et `sleep_until_ns` passe sous Win32 par le `deadline_ns`
  `thread_local` de `sleep_us` : la grille peut dériver quand même
  si la période tronquée n'est pas la vraie. Même discipline
  `t0 + k·P` + resync sans dormir.

**Sonde** `gridanchor: err_us p50=… p95=… max=… k_resync=… n=…
period_us=…` par fenêtre de 60 ticks (les deux sites alimentent la
même fenêtre `thread_local`) : `err` = réveil réel lu juste après
`sleep_until_ns` moins l'échéance absolue visée, en µs ;
`p50/p95/max` sur `|err|` ; `k_resync` = ticks de resync de la
fenêtre ; `period_us` = période médiane de la fenêtre.

**Kill-switch** `PS3BASE_GRID_ANCHOR=0` : chemins historiques octet
pour octet sur les deux sites (`next_flip + P` / `now + P`,
`next += P`), sonde éteinte. Contre-épreuve sans rebuild.

## Critère de jugement

**Primaire (mécanisme)** :

- `err_us` **p95 et max en baisse** vs ±3 ms historiques : la grille
  ne se ré-ancre plus sur le retard, donc la dispersion
  `p50` stable, `p95/max` ↓, `k_resync` rare et borné ;
- nombre d'**images à 3 vblanks en baisse** (`hist_50_66_7`, gaps
  [50,0 ; 66,7) ms — 3 vblanks ≈ 50,05 ms à 59,94 Hz).

**Secondaire** : `spikes/min` (images ≥ 50 ms/min, route identique),
`max` et p99.9 des gaps. FPS jamais juge.

**Risque connu, assumé** : un retard ≥ 1 période consomme les
échéances intermédiaires sans rattrapage (comportement voulu :
aucun tick synthétisé, aucun `sleep_until_ns` sur échéance
passée). Si le limiteur fps-unlock ne tournait pas
(`GOWA_FPS_UNLOCK` absent), seul le tick vblank serait ancré —
les sessions Xbox prouvées appliquent `GOWA_FPS_UNLOCK=1`.

## Provenance / état de branche

- Candidat livré = **`a41410d6` seul** (mechanisme seul, fidèle au
  brief). Le commit `fc0d1624` (patch histogramme portable
  `frames-hist`, sentinelle `sessionframes`) a été poussé par un
  tiers sur `perf/gridanchor` **après** ce build et n'est **pas**
  dans ce binaire (chaînes `GOWA_FRAMES_HIST`/`sessionframes`
  absentes de la DLL livrée) ; sa fiche
  `docs/perf/VARIANT-GRIDANCHOR-HIST.md` décrit cet empilement
  instrumenté, **non livré** — ne pas l'associer à `gridanchor-0011`.
- Le JSON compagnon est relu égal sur NAS (`25c67df8…`) ; son champ
  `preflight` annonçait `.text` +1 824 o (VirtualSize lu avant
  arrondi final) — valeur vérifiée : **+1 856 o** (`0x740`), voir
  en-tête. Le md5 `afdfe955…` fait foi.
- `docs/progress.md` non touché (discipline 1 ligne + preuve par
  milestone : pas de run, critère non vert — ce ticket est build seul).
