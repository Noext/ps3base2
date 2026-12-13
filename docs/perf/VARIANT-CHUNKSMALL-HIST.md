# VARIANT-CHUNKSMALL-HIST — chunk réglable + histogramme portable (BUILD only, aucun run)

Branche `perf/chunksmall-hist` depuis `perf/chunksmall` : candidate
`92fc2557` = `22302a54` (code chunksmall `a940b5f0` + corrections
namespace/cast `404da0f7`/`d2ea69e2`) + cherry-pick `74b84722`
(histogramme portable, arbre identique). Base `76ae9448` (= `c36ba73b`).
**Aucun run, aucune console.**

Motif : `chunksmall-0200.dll` (md5 `6a14cee12d7b5e714ad761421078feea`,
63 582 208 o, déposée NAS) expose la sonde `chunksmall:` mais **pas**
`sessionframes`/`GOWA_FRAMES_HIST` (commit hist poussé après ce build)
→ aucune distribution des vblanks ni p99.9, alors que c'est justement
le levier (`flip_wait`) à juger en distribution. Ce combiné fournit
le bras B `--probe frames-hist` du levier chunksmall.

## Paquet déposé (flux NAS relu)

- `_candidates/gta/chunksmall-hist-0201.dll` : **63 595 520 o**, md5
  **`63ccefd9d530b3f1594a5592e6972449`**, `.text` VirtualSize
  `0x039e2200`. Δ vs `chunksmall-0200` : +13 312 o (patch hist seul).
  Déposé en flux (`curl` lien signé Harbor → `smbclient` auth noext,
  `/dev/stdin`, aucun fichier local >50 Mo) ; md5 relu en flux NAS =
  bac = JSON.
- `_candidates/gta/chunksmall-hist-0201.json` : md5
  **`9b329094cbcec366082508c151fab83d`**, 3 576 o (`fields_to_extract` :
  ligne `chunksmall:`, sentinelle `chunk_draws`, armement hist, sorties
  `frames.bin`/`frametimeline.csv`/`-summary.txt`).
- **Préflight `--profile gta` OK** : 12 DLL == référence,
  `libwinpthread-1.dll` présente (11), `KERNEL32=77`, aucun import
  interdit, `wgpu_native.dll` 51, 6 exports dont `ps3base_uwp_main`,
  build-id `chunksmall-hist-0201` lu à l'ancre exacte, delta PE 0,
  GCC 14-posix (`13-win32` artefacts .o tolérés).
- **Chaînes présentes** (relu en flux) : `chunksmall:` ×1,
  `sessionframes` ×3 ascii + ×1 utf16le, `GOWA_FRAMES_HIST` ×3 ascii
  + ×1 utf16le, `chunk_draws` ×3, `PS3BASE_CHUNK_DRAWS` ×3,
  `sessionframes armed` ×2, `flip_wait_ms`/`submit_ms`/`draw_ms` ×2,
  `draws_frame`/`present_ms` ×1, build-id ×1.

## Build (bac neuf POSIX, recette corrigée)

Bac Harbor **neuf** `gta-chunksmall-hist-build` (`sbx_wxylskdwtp`,
xlarge), arbre `/workspace/src` (clone GitHub `origin` public
`perf/chunksmall-hist` `92fc2557` par `git push` direct — dépôt `dev`
privé inaccessible au bac sans jeton, branche poussée sur `origin`
public comme les autres variantes hist ; aucun bundle/archive >50 Mo
sur noext), `cmake/toolchain-posix.cmake` (md5 `8374f61c…`, GCC
14-posix), `poll_wait.h` build-local (md5 `d213cbd5…`), `out-gta` +
`third_party/wgpu-native` (md5 `f4c6a94c…`) repris du bac témoin
`gta-timeres-hist-0205` par liens signés bac→bac (md5 vérifiés),
`RelWithDebInfo`, `PS3BASE_BUILD_UWP_DLL=ON`, `PS3BASE_EXPORT_GATE=OFF`,
`PS3BASE_UWP_PROFILE=gta`, `PS3BASE_UWP_TITLE_ID=BLES02219`,
`PS3BASE_GENERATED_DIR=out-gta/ppu`, `GOWA_SPU_GENERATED_DIR=out-gta/spu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/gen/spu`,
`WGPU_DIR=third_party/wgpu-native`, cible `ps3base_uwp` seule, `-j8`,
`x86_64-w64-mingw32-strip --strip-all`,
`PS3BASE_BUILD_ID=chunksmall-hist-0201`.

## Mécanisme (inchangé, chunksmall `22302a54`)

- `runtime/src/gpu/wgpu_backend.cpp` : borne de chunk réglable sans
  rebuild. Priorité **`PS3BASE_CHUNK_DRAWS`** > `PS3BASE_WGPU_CHUNK_DRAWS`
  (historique, toujours forcé à 400 par l'entrée) > défaut **400** ;
  bornage `[1,100000]`, 0/invalide = historique. Borne relue à chaque
  frontière de chunk (1 `getenv` par chunk). Cycle
  `stageu_flush / end_pass / wgpuCommandEncoderFinish / wgpuQueueSubmit`
  **inchangé octet pour octet** ; seules les frontières de soumission
  changent. **Aucun changement de rendu.**
- `runtime/src/platform/uwp_entry.cpp` : sentinelles `LocalState\chunk_draws`
  (premier entier, borné `[1,100000]`, posé au boot dans
  `PS3BASE_CHUNK_DRAWS`) et `LocalState\sessionframes` (hist, ci-dessous).
- `runtime/src/lv2/rsx.cpp` : sonde `flip_wait` seule (durée du
  `sleep_until_ns` fps-unlock + boucle `pending_flip`, cumulée par
  fenêtre) ; `runtime/src/gpu/wgpu_backend.cpp` : sonde `chunksmall:`
  par fenêtre de 60 presents (`chunk`/`submits_frame`/`submit_ms`/
  `draw_ms`/`flip_wait_ms`/`draws_frame`/`present_ms`/`frames`).
  Kill-switch sonde `PS3BASE_CHUNK_SMALL=0` (borne toujours lue).

## Ajout histogramme portable (mesure seule, `74b84722`)

Patch `docs/perf/hist-portable.patch` (`git cherry-pick` sans conflit,
hunks `wgpu_backend.cpp`/`lv2/rsx.cpp`/`uwp_entry.cpp` conservant les
lignes chunksmall intactes — vérifié au diff).

- `frametimeline.{h,cpp}` : gaps par image, 5 buckets demi-ouverts
  `[<16,7 / [16,7,33,4) / [33,4,50) / [50,66,7) / ≥66,7 ms)`,
  p50/p95/p99/max, `frames.bin` GFRM1 + `frametimeline.csv` +
  `frametimeline-summary.txt` sous `LocalState\session\`.
- Armement : sentinelle vide `LocalState\sessionframes` seule
  (`uwp_entry.cpp`, 0 `env.txt`) → `GOWA_FRAMES_HIST=1` (+ alias
  `GOWA_FRAMETIMELINE=1`), `GOWA_SESSION_DIR`, preuve
  `sessionframes armed` dans `session/ps3base.log` ; désarmé : 1
  branche/hook, 0 `now_ns()`, aucun fichier (inerte).
- Aucun rendu/attente/chunk modifié : hooks no-op désarmés ; armé,
  `steady_clock`+`fprintf`/`fflush` par image (coût de mesure connu,
  cf. `HIST-PORTABLE.md`).

## Balayage et critère de jugement

Balayage **sans rebuild** (même DLL) : poser `LocalState\chunk_draws`
= `400`, puis `200`, puis `100` (et sentinelle `sessionframes` pour
l'hist), un boot par valeur, A/B même séance/console (fenêtre
comparable à `frames-hist`). Juger sur, vs chunk 400 :

- **`flip_wait_ms` en baisse** (primaire, mécanisme, sonde `chunksmall:`) ;
- **distribution des vblanks** (`frames.bin` GFRM1 relu en flux,
  `hist_source=frames.bin` exigé — jamais `log-averaged`) : buckets
  ≥33,4 ms et ≥66,7 ms en baisse, **p99.9** et max des gaps en baisse ;
- **`spikes/min`** (images ≥50 ms/min) en baisse ;
- **coût CPU attendu** : un submit plus fréquent coûte du CPU par
  soumission (chunk 200 ≈ 2×, 100 ≈ 4× les `Finish`/`Submit` par
  frame) — surveiller `draw_ms`/`submit_ms` en hausse ; si
  `flip_wait`/`gap`/spikes baissent nettement plus que
  `draw_ms`+`submit_ms` ne montent, le bras est gagnant ; si
  `flip_wait` ne bouge pas, le bras est neutre (le retard est ailleurs).

Contre-épreuve sans rebuild : `PS3BASE_CHUNK_SMALL=0`. Invalidateurs :
`sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, build-id
mismatch, `chunksmall:` absent ou `chunk=` ≠ valeur posée.

**Rendu identique par construction** : runtime seulement, jamais le
rendu (mêmes flips, mêmes draws) — les hooks histogramme sont no-op
désarmés (1 branche/hook, 0 `now_ns()`, 0 ligne/fichier/allocation) et
seules les frontières de soumission changent (cycle inchangé).

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=63ccefd9d530b3f1594a5592e6972449 \
B_SIZE=63595520 \
EXPECT_B_ID=chunksmall-hist-0201 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/chunksmall-hist-0201.dll'
```

Même commande avec `--dry-run` d'abord, puis sans. Sentinelles à poser
avant lancement : `sessionframes` (hist) + `chunk_draws` (`400`/`200`/
`100`, un boot par valeur — le balayage chunk se fait par boots
successifs de la manche B, `--probe frames-hist` ouvre l'hist).

## Provenance / état de branche

- Candidat livré = `92fc2557` sur `76ae9448` (`perf/chunksmall-hist`,
  poussé sur `Noext/ps3base2-dev` **et** `Noext/ps3base2`
  — `origin` public pour le clone bac). `docs/progress.md` non touché
  (build seul, critère non vert — pas de run).
- Distinction : `chunksmall-0200.dll` (`6a14cee1…`, sans hist) ne porte
  ni `sessionframes` ni `GOWA_FRAMES_HIST` — cette fiche décrit
  l'empilement `92fc2557`, seul jugeable en distribution par image
  (`--probe frames-hist` impossible sur `chunksmall-0200`).
- Fichiers build-locaux **non commités** (comme les précédents) :
  `cmake/toolchain-posix.cmake`, `runtime/include/runtime/poll_wait.h`,
  `third_party/wgpu-native/`, `out-gta/` — repris du témoin.

Aucun run, aucune console.
