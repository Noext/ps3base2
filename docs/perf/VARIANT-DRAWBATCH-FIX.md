# VARIANT-DRAWBATCH-FIX — correctif du crash `drawbatch-0329` (build only, aucun run)

Branche `perf/drawbatch`, commits `289b95ab` (correctif) + `327189e6`
(déclaration anticipée, casse-build). Base `90f06687` (`drawbatch-0329`,
md5 `352d4696…`, 63 601 152 o) sur `76ae9448` (= `c36ba73b`).

## Crash de la session 0329 (cause)

Session `drawbatch-0329` (analyse `/tmp/opencode/drawbatch-analysis/`) :
manche B arrêtée **deux fois pendant la navigation B** (« l'app s'est
arrêtée pendant la nav B »), `flips` figés à 241, `draws=?`, deux
déblocages tentés (crosses supplémentaires puis restart) en échec,
**aucun `ps3base.log` produit**. Les autres DLL atteignent le monde.

`drawbatch-0329` ne journalise que **1 refus** (`different pipeline`,
t≈14,2 s, logs B-nav et B-nav2) et **0 ligne compteur** — pas de preuve
de fusion, mais le crash survient dans le chemin batch. Causes identifiées
dans `90f06687` (`runtime/src/gpu/wgpu_backend.cpp`, émission coalescée) :

1. **Indexation bind-slot au lieu d'attribut-slot (cause principale).**
   `db_emit_batch` et les replis indexaient `vbytes[]`, `vlen[]`, `vb[]`,
   `voff[]` par le slot de bind **dense** (`bind_slot`) alors que l'intake
   remplit par le slot d'attribut **déclaré** (`i`, bit de
   `vertex_inputs`). Pour tout draw dont la numérotation dense diffère de
   la déclarée (ex. entrées `{0,3}` : bind 1 = attribut 3), l'émetteur lit
   des buffers vides/nuls, lie en taille 16 à l'offset 0 et émet
   `DrawIndexed` dessus — comportement indéfini sur le chemin de
   validation d3d12. Les cas `{0}` et `{0,1,2,3}` passaient par accident
   (bind = attribut).
2. **Bind groups capturés libérables avant émission.** Un batch en attente
   tient des `WGPUBindGroup` captés depuis le cache BG ; un remplacement
   de ring frais ou une éviction de texture (`clear_bind_cache`) les
   libérait → pointeur pendant à l'émission.
3. **Réentrance d'émission.** Un upload pendant l'émission pouvait
   remplacer le ring → vidage du cache → flush imbriqué → récursion du
   batch sur lui-même.
4. **Cap cumulé en unités mélangées.** `para_bytes` additionnait des
   octets de sommets par slot dans une unité ni par-slot ni totale ; le
   cap vérifiée à l'émission (par slot) pouvait donc être dépassée sans
   refus à l'intake.
5. **Barrières incomplètes.** `make_targets` (changement d'attachement) et
   `shutdown` ne flushaïent pas en premier ; `clear`/`present_frame`/
   `read_frame`/`end_pass` flushaïent déjà.

Cas déjà couverts avant correctif : `index_count == 0` et
`vertex_count == 0` refusés avant toute copie.

## Correctif (commit `289b95ab`, + `327189e6`)

- `attr_slot[16]` parallèle à `bind_slot[16]` dans `DbSeg` ; intake remplit
  `attr_slot = i` ; émission et les **deux** replis lisent
  `vbytes[attr]`, `vlen[attr]`, `vb[attr]`, `voff[attr]` ; garde sur buffer
  nul (`vb == nullptr` → refus compté, pas d'émission) ; le buffer construit
  doit égaler exactement le total comptabilisé (`buf.size() == total`),
  sinon repli segment-par-segment.
- `clear_bind_cache()` flushe **avant** de libérer (premier appelant) ;
  déclarations anticipées au-dessus (`327189e6` — le build POSIX s'arrêtait
  à `wgpu_backend.cpp:116`, `drawbatch_flush` non déclaré : la déclaration
  canonique est plus bas, près de `bg_cache_enabled()`).
- Garde `g_db_emit_active` : `drawbatch_flush`/`db_emit_batch` deviennent
  no-op pendant une émission en cours (pas de récursion via ring→cache).
- Caps cumulés vérifiés **dans l'unité allouée** à l'intake : sommets par
  slot ≤ 4 MiB (`kBatchMaxVertexBytes`) **et** indices total ≤ 1 MiB
  (`kBatchMaxIndexBytes`) séparément ; `para_bytes` conservé comme borne
  mémoire seule (`≤ 16×4 MiB + 1 MiB`). Débordement `vbase` refusé au lieu
  d'enrouler.
- Barbères flush-first ajoutées : `make_targets`, `shutdown` (en plus de
  `end_pass`, `clear`, `present_frame`, `read_frame`, `stageu_flush`
  existantes). `db_discard_batch()` centralise la remise à zéro.
- **Repli sûr** : tout refus d'intake flushe le batch en attente avant
  l'émission historique du draw refusé (rien n'est émis avant un flush
  complet) ; les replis d'émission sont gardés contre les buffers nuls ;
  capture `bind_for` exigée à `dyn_count == 4` (cache BG actif) sinon refus.

## Artefact déposé

`_candidates/gta/drawbatch-fix-0525.dll` (63 601 664 o, md5
`03e08663f5c976d2e0c74945a66a234a`, relu en flux NAS = bac = local —
dépôt `curl` lien signé bac → pipe `smbclient`, aucun fichier >50 Mo
persistant sur noext, aucun serveur HTTP local, aucun `http.server`).
Build-id `drawbatch-fix-0525` (`PS3BASE_BUILD_ID=drawbatch-fix-0525`),
branche `perf/drawbatch` @ `327189e6` (fix `289b95ab` + déclaration).

Bac neuf `gta-drawbatch-fix-0518` (`sbx_ipmpb3nse2`, xlarge, source clonée
GitHub `origin` public `perf/drawbatch`, code par `git push`/`fetch`
direct — aucun bundle/archive >50 Mo sur noext), recette POSIX reprise du
bac `gta-timeres-hist-0205` en flux (toolchain explicite md5 `8374f61c…`,
`poll_wait.h` build-local md5 `d213cbd5…`, `out-gta` + wgpu md5 `f4c6a94c…`),
cible unique `ps3base_uwp` (`PS3BASE_BUILD_UWP_DLL=ON`, profil `gta`,
title `BLES02219`), `RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`,
strip `--strip-all`. Build vert (`BUILD_RC=0`, 127/127 après le correctif
de déclaration ; 1er essai arrêté à `wgpu_backend.cpp:116`).

Préflight `--profile gta` : `VERDICT: OK` (12 DLL importées ==
référence, `KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`,
`14-posix`, build-id exact à l'ancre, delta PE = 0). Chaînes binaires :
`drawbatch:` (1 ASCII), `sessionframes` (3 ASCII + 1 UTF16LE),
`GOWA_FRAMES_HIST` (3+1), `PS3BASE_DRAW_BATCH` (1 ASCII),
`drawbatch-fix-0525` (1 ASCII).

## Ce que la session doit prouver

Rejouer la session 0329 avec ce bras B (même commande, `B_MD5`/`B_SIZE`/
`EXPECT_B_ID` remplacés ci-dessous). Preuve attendue, dans l'ordre :

1. **L'app atteint le monde** (navigation B complète, fenêtre 20 s
   `ly-@0.20:25` produite) — le crash « arrêtée pendant la nav B,
   flips figés » ne se reproduit plus.
2. **`drawbatch: merged>0`** dans `ps3base.log` manche B (fenêtre
   5000 draws), avec `emitted>0`, `saved_calls ≈ merged−emitted` cohérent,
   ruptures `state/size/other` sans domination `other` « BG cache off »
   (sinon levier inactif, pas un crash). `PS3BASE_WGPU_BG_CACHE=1` est posé
   par le build lui-même (`uwp_entry.cpp`) ; ne rien pousser côté env.
3. **Aucune ligne** `batch emitted without BG cache`,
   `batch fallback: segment vertex buffer missing` ni
   `capture reported unexpected dyn count` en nombre — ces compteurs
   `other` signalent une capture rejouée à tort.
4. Contrôle pixel obligatoire (`t0`/`t20` B vs A, `xbox-capture-diff.py`) :
   une erreur de fusion résiduelle (slots, offsets, ordre) se voit à
   l'image ; tout `divergent` rejette le levier même si les compteurs sont
   verts.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, fenêtre divergente >10 %, build-id mismatch,
`drawbatch:` absent, `merged=0` non expliqué, `DEVICE LOST`/crash
(restaurer `c36ba73b` avant relance), pixel divergent. Kill-switch :
`PS3BASE_DRAW_BATCH=0` = historique exact.

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=03e08663f5c976d2e0c74945a66a234a \
B_SIZE=63601664 \
EXPECT_B_ID=drawbatch-fix-0525 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/drawbatch-fix-0525.dll'
```

Même commande avec `--dry-run` d'abord (pré-contrôles seuls), puis sans.
Variables manche B : `PS3BASE_DRAW_BATCH` unset (= actif),
`PS3BASE_WGPU_BG_CACHE=1` posé par le build. Restauration `c36ba73b` après
chaque manche prouvée par md5 en flux (exit 3 = arrêt). Aucun run effectué
dans cette préparation.
