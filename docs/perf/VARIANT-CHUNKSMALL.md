# VARIANT-CHUNKSMALL — chunk de soumission réglable (BUILD only, aucun run)

Famille **b** (flip-wait, bras inverse du finishgate). Base `76ae9448`
(= `c36ba73b`), branche `perf/chunksmall`, candidate **`22302a54`**
(code `a940b5f0` + corrections namespace/cast). **Aucun run, aucune console.**

Motivation : `FINISHGATE-MECHANISM` (775c5198, A=`frames-hist-2332` vs
B=`finishgate-fix-0038`) a montré que supprimer les `Finish` de chunk
(1 seul submit/image) dégrade `draw→submit` (+4,80 ms), `flip_wait`
(+5,11 ms) et `gap` (+4,06/+2,79 ms moy/p99) malgré `draw` −6,60 ms :
le coût est par-image, pas par saturation. Le bras symétrique — soumettre
**plus souvent** (chunk plus petit) — n'a jamais été testé.

## Paquet

- **Bac neuf POSIX** `gta-chunksmall-build` (`sbx_f7tdehfato`, xlarge),
  recette corrigée : `cmake/toolchain-posix.cmake` (md5 `8374f61c…`,
  GCC 14-posix), `poll_wait.h` build-local (md5 `d213cbd5…`, absent de
  `76ae9448`), `out-gta` + `third_party/wgpu-native` repris du bac
  témoin `witness-posix` (liens signés, md5 vérifiés),
  `-DPS3BASE_GENERATED_DIR=/workspace/src/out-gta/ppu`
  `-DGOWA_SPU_GENERATED_DIR=…/spu`
  `-DPS3BASE_SPU_NATIVE_GEN_DIR=…/gen/spu`,
  `PS3BASE_BUILD_UWP_DLL=ON`, `PS3BASE_EXPORT_GATE=OFF`,
  `PS3BASE_BUILD_ID=chunksmall-0200`, `-j8`, `strip --strip-all`.
  Cible `ps3base_uwp` seule (la cible de test `mmapper_conformance`
  échoue sous MinGW hors sujet : `setenv`).
- **DLL** `/tmp/chunksmall-0200.dll` dans le bac : **63 582 208 o**,
  md5 **`6a14cee12d7b5e714ad761421078feea`**, `.text` VirtualSize
  `0x039df8c0` (raw `0x39dfa00`). Témoin `gridanchor-0011` : 63 580 672 o
  / `0x039df500` — Δ +1 536 o seulement (patch seul).
- **JSON** `/tmp/chunksmall-0200.json` : md5
  **`bffac89034500d7d8e5e7eacb4721d64`**, 2 3xx o.
- **Préflight `--profile gta` OK** : 12 DLL == référence,
  `libwinpthread-1.dll` présente, `KERNEL32=77`, aucun import interdit,
  `wgpu_native.dll` 51, 6 exports dont `ps3base_uwp_main`, build-id
  `chunksmall-0200` lu à l'ancre exacte, delta PE 0, GCC 14-posix
  (`13-win32` artefacts .o tolérés).
- **Chaînes présentes** : `chunksmall-0200`,
  `chunksmall: chunk=%llu submits_frame=… submit_ms=… draw_ms=…
  flip_wait_ms=…`, `PS3BASE_CHUNK_DRAWS`, `chunk_draws`.

### Dépôt NAS : BLOQUÉ (accès refusé)

Dépôt demandé : `smbclient` depuis le bac vers
`//192.168.100.100/xbox-dev/_candidates/gta/`. Résultat :

```
NT_STATUS_ACCESS_DENIED opening remote file \_candidates\gta\chunksmall-0200.dll
NT_STATUS_ACCESS_DENIED opening remote file \_candidates\gta\chunksmall-0200.json
```

Lecture anonyme OK (`ls`, `get … -` fonctionnent, ex. `gridanchor-0011.json`
relu en flux), écriture refusée — y compris depuis le bac témoin
`gta-gridanchor-0104` qui avait déposé `gridanchor-0011` (test `small-test.txt`
→ même refus). Le partage exige une authentification non disponible dans
ces sessions. **Aucun fichier >50 Mo n'a été écrit dans `/tmp` local, aucun
serveur HTTP** : la DLL reste dans le bac
(`gta-chunksmall-build:/tmp/chunksmall-0200.dll`, md5 ci-dessus).
À déposer dès qu'un credential SMB est disponible, puis relire les md5 en
flux (`smbclient -Tc - | tar -xOf - | md5sum`) avant tout run.

## Changement (+177/−11, 3 fichiers ; +corrections build)

- `runtime/src/gpu/wgpu_backend.cpp` : borne de chunk réglable sans
  rebuild. Priorité **`PS3BASE_CHUNK_DRAWS`** (nouveau) >
  `PS3BASE_WGPU_CHUNK_DRAWS` (historique, toujours forcé à 400 par
  l'entrée) > défaut **400** = historique ; bornage `[1,100000]`,
  0/invalide = historique. La borne est **relue à chaque frontière de
  chunk** (1 `getenv` par chunk, ~2–10 par frame). Le cycle
  `stageu_flush / end_pass / wgpuCommandEncoderFinish / wgpuQueueSubmit` du
  chunk est **inchangé octet pour octet** ; seules les frontières de
  soumission changent. **Aucun changement de rendu.**
- `runtime/src/platform/uwp_entry.cpp` : sentinelle
  `LocalState\chunk_draws` (premier entier du fichier, borné `[1,100000]`)
  posée au boot dans `PS3BASE_CHUNK_DRAWS` — balayage 400 → 200 → 100
  **sans rebuild** (nouveau boot par valeur). Absent/illisible = 400
  historique, journalisé (`chunk stays 400`).
- `runtime/src/lv2/rsx.cpp` : sonde `flip_wait` seule (mesure, aucune
  ligne d'attente/flip altérée) : durée du `sleep_until_ns` du limiteur
  fps-unlock + boucle `pending_flip`, cumulée par fenêtre. Correction
  build : le namespace de déclaration est au scope global (fermeture
  `lv2`, `gpu::wgpu`, réouverture) — `namespace ::gpu` est invalide.

**Sonde** `chunksmall: chunk=… submits_frame=… submit_ms=…/frame
draw_ms=…/frame flip_wait_ms=…/frame draws_frame=…
present_ms=…/frame frames=…` par fenêtre de 60 presents (2 lectures
d'horloge par draw/submit, gatées) ; `draw_ms` = temps CPU `draw()` de la
fenêtre (coût CPU extra du chunk plus petit, à surveiller) ;
`submit_ms` = temps CPU `wgpuQueueSubmit` (chunk + frame).
**Kill-switch sonde** `PS3BASE_CHUNK_SMALL=0` (la borne reste lue :
comportement gardé, compteur éteint).

## Balayage et critère de jugement

Balayage **sans rebuild** (même DLL) : poser
`LocalState\chunk_draws` = `400`, puis `200`, puis `100`, un boot par
valeur, A/B même séance/console (fenêtre comparable à `frames-hist`).
Juger sur, vs chunk 400 :

- **`flip_wait_ms` en baisse** (primaire, mécanisme) ;
- **`gap` moyen/p99.9 en baisse** ;
- **`spikes/min` (images ≥50 ms/min) en baisse**, `max` en baisse ;
- **coût CPU extra sur `draw_ms`/`submit_ms`** : un submit plus fréquent
  coûte du CPU par soumission ; si `draw_ms`+`submit_ms` hausse mais
  `flip_wait`/`gap`/spikes baissent nettement plus, le bras est gagnant ;
  si `flip_wait` ne bouge pas, le bras est neutre (le retard est ailleurs).

Contre-épreuve sans rebuild : `PS3BASE_CHUNK_SMALL=0`.

## Provenance / état de branche

- Candidat livré = `22302a54` sur `76ae9448` (`perf/chunksmall`,
  poussé sur `Noext/ps3base2-dev`). `docs/progress.md` non touché
  (build seul, critère non vert — pas de run).
- Le commit tiers `74b84722` (histogramme portable `frames-hist`,
  sentinelle `sessionframes`) a été poussé sur `perf/chunksmall`
  **après** ce build et n'est **pas** dans `chunksmall-0200.dll`
  (chaînes `GOWA_FRAMES_HIST`/`sessionframes` absentes de la DLL livrée,
  vérifié `strings`). Ne pas l'associer à ce paquet ; un empilement
  chunksmall+hist exigerait un rebuild.
- Fichiers build-locaux **non commités** (comme les précédents) :
  `cmake/toolchain-posix.cmake`, `runtime/include/runtime/poll_wait.h`,
  `third_party/wgpu-native/`, `out-gta/` — repris du témoin.
