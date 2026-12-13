# VARIANT-FIFOPROBE — sonde par itération du thread FIFO (BUILD only, aucun run)

Famille **attente / tick manqué**. Branche `perf/fifoprobe`, commit candidat
`d4ebdc23` sur `76ae9448` (= `c36ba73b`). **Aucun run, aucune console.**
Mesure seule, aucun levier.

Motif (brief `GRIDANCHOR-RESULT`, à venir) : la grille est précise
(`err_us` p95 ≈ 800 µs sur `gridanchor-0011`), donc le tick n'est pas le
problème ; les stalls coïncident avec des fenêtres où le mécanisme
resynchronise 60 ticks d'affilée — signe que le **thread FIFO lui-même**
est en retard ou désordonnancé. Cette sonde instrumente la boucle du
thread FIFO pour trancher entre charge, déscheduling et retard de réveil.

## Paquet (NAS, relu en flux)

`_candidates/gta/fifoprobe-0237.dll` + `.json`, dépôt `smbclient` depuis
le bac neuf `gta-fifoprobe-0237` (`sbx_rdznf3j3zw`, xlarge, POSIX) vers
`//192.168.100.100/xbox-dev/_candidates/gta/`.

- **md5 DLL `4fd92389c80b70a171531ab4e0c12f71`**, taille **63 582 720 o** (witness-1950 :
  63 578 112 o, gridanchor-0011 : 63 580 672 o, **Δ +4 608 o vs témoin**).
- **md5 JSON `79b29d408e8412194693f4c817406a8e`**, 4 034 o.
- **`.text` `0x039dfd40`** (`VirtualSize`, objdump) ; témoin `0x39dedc0`, **Δ `0x1e80` (+7 808 o)** : la sonde seule.
- **Préflight `--profile gta` OK** : 12 DLL == référence,
  `libwinpthread-1.dll` présente (11), `KERNEL32=77`, aucun import
  interdit, delta PE 0 (COFF seule), 6 exports dont
  `ps3base_uwp_main`, `wgpu_native.dll` 51, build-id `fifoprobe-0237`
  lu à l'ancre exacte, modèle MinGW posix, GCC 14-posix. (détail au §
  « Build livré »)
- **Relecture NAS en flux** (bac = NAS = JSON, `smbclient -Tc - |
  tar -xOf - | md5sum`, aucune copie locale durable >50 Mo sur noext).
- Recette témoin corrigée : `cmake/toolchain-posix.cmake` build-local
  dans le bac (md5 `8374f61c…`, GCC 14-posix), `poll_wait.h` build-local
  (md5 `d213cbd5…`, absent de l'arbre `76ae9448`), `out-gta` (118 Mo) +
  `third_party/wgpu-native` (13 Mo, md5 wgpu_native `f4c6a94c…`)
  repris du bac témoin `gta-timeres-hist-0205` par liens signés
  `sandbox_repo_serve` (`outgta.tgz` 10 349 712 o, `wgpu.tgz`
  4 858 702 o, md5 vérifiés), `PS3BASE_BUILD_UWP_DLL=ON`,
  `PS3BASE_EXPORT_GATE=OFF`, `PS3BASE_BUILD_ID=fifoprobe-0237`, `-j8`,
  `strip --strip-all`. Code amené par `git push` direct
  (`origin/perf/fifoprobe` @`d4ebdc23`), clone GitHub dans le bac —
  aucun bundle/archive >50 Mo sur noext.

## Sonde (`runtime/src/lv2/rsx.cpp` seul, +92/−1)

Par itération de `fifo_thread` (paquets **et** idle-inclus : sans
l'idle, les fenêtres ne verraient que le travail utile et le retard de
réveil après les 256 yields + `sleep_us(idle_us)` resterait invisible),
relevé en µs via `host::qpc()/qpf()` (compteur monotone) :

- `t_entree` : entrée de boucle ;
- `t_fin_travail` : fin du bloc paquet (ou juste après yield/sleep) ;
- `t_debut_sommeil` : juste avant `host::sleep_us(idle_us)` ;
- `t_reveil` : juste après.

Calculs par itération : **temps de travail**
(`t_fin_travail − t_entree`), **sommeil demandé** (`idle_us` passé à
`sleep_us`, 0 sur un yield), **sommeil réel**
(`t_reveil − t_debut_sommeil`), **retard de réveil** (réel − demandé,
borné ≥ 0). Journal par fenêtre de 60 itérations (1 `LOG_INFO`) :

```text
fifoprobe: work_us p50=… p95=… max=…, sleep_req_us=…, sleep_real_us=…, wake_late_us p50=… p95=… max=…, iters=60
```

**Aucun changement de comportement** : ni grille, ni priorité, ni
spin/sleep modifiés — seuls des relevés d'horloge ajoutés.
**Kill-switch** `PS3BASE_FIFOPROBE=0` : sonde éteinte, chemin
historique octet pour octet (aucune lecture d'horloge ajoutée).

## Ce que la sonde tranche

À corréler, **dans le même run**, avec les fenêtres où `gridanchor`
resynchronise 60 ticks d'affilée (stalls) — `err_us` p95 ≈ 800 µs
disculpe déjà la grille :

| Observation (fenêtre de stall) | Verdict |
|---|---|
| `wake_late_us` p95/max élevé, `work_us` court | **réveil/ordonnanceur** : le thread est réveillé tard (timer, quantum, priorité effective) — levier type `fifoprio`/spin borné près de l'échéance, pas la grille |
| `sleep_real_us >> sleep_req_us` | **déscheduling** : descheduled pendant le sommeil (préemption longue, contention) — le retard est dans l'attente, pas dans le travail |
| `work_us` p95/max long | **charge** : le thread FIFO est en retard par son propre travail (paquet lourd, décompilation, contention) — la grille ne peut rien y faire |
| tout court | le thread FIFO est innocent : chercher côté producteur (guest) ou consommateur (present) |

Invalidateurs : lignes `fifoprobe:` absentes ou `iters` ≠ 60 durable,
`DEVICE LOST`/crash (restaurer `c36ba73b` avant relance). Contre-épreuve
sans rebuild : `PS3BASE_FIFOPROBE=0` doit reproduire le comportement
historique (mêmes flips ; seule la sonde disparaît).

## Coût

3 lectures `steady_clock` par itération (entrée, fin de travail, début
de sommeil) contre 1 historique tous les 4096 tours ; insertion triée
dans 60 entrées par fenêtre (tri `work` + re-tri `late`, O(60) borné) ;
1 `LOG_INFO` par fenêtre ; 0 allocation, 0 syscall supplémentaire
(`qpc` = `QueryPerformanceCounter`). Le kill-switch supprime tout.
Surcharge attendue négligeable devant un thread qui fait déjà
`__rdtsc()` ×2 par paquet et un `qpc()`/4096 tours — la sonde ne doit
pas elle-même créer le retard mesuré (à vérifier : `wake_late_us` ne
doit pas gonfler quand `PS3BASE_FIFOPROBE` est actif vs inactif sur la
même charge).

## Build livré

Bac Harbor neuf `gta-fifoprobe-0237` (`sbx_rdznf3j3zw`, xlarge,
POSIX), clone `git` direct de `perf/fifoprobe` @`d4ebdc23` (aucun
bundle/archive sur noext ; entrées reprises du bac témoin
`gta-timeres-hist-0205` par liens signés). Recette témoin :
`cmake/toolchain-posix.cmake` (GCC 14-posix explicite, md5
`8374f61c…`), `RelWithDebInfo`, `PS3BASE_BUILD_UWP_DLL=ON`,
`PS3BASE_EXPORT_GATE=OFF`, `PS3BASE_UWP_PROFILE=gta`,
`PS3BASE_UWP_TITLE_ID=BLES02219`,
`PS3BASE_GENERATED_DIR=/workspace/src/out-gta/ppu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=/workspace/src/out-gta/spu_native`,
`GOWA_SPU_GENERATED_DIR=/workspace/src/out-gta/spu`,
`WGPU_DIR=/workspace/src/third_party/wgpu-native`, cible
`ps3base_uwp` seule, `-j8`,
`x86_64-w64-mingw32-strip --strip-all`,
`PS3BASE_BUILD_ID=fifoprobe-0237`. Artefact :
`_candidates/gta/fifoprobe-0237.dll` + `.json` (`fields_to_extract`).
Préflight `dll-preflight.py --profile gta` **OK** (rc 0, voir § Paquet).
Chaînes binaires (NAS relu en flux) : `fifoprobe:` ×1 ASCII, `wake_late_us` ×1, `sleep_req_us` ×1,
`sleep_real_us` ×1, `work_us` ×1, `PS3BASE_FIFOPROBE` ×1,
build-id `fifoprobe-0237` ×1 (DLL strippée, relue en flux NAS).
