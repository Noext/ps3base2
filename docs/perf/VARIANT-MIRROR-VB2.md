# VARIANT-MIRROR-VB2 — mirror-lite + GVBS1 exact (bras B session propre, build only, aucun run)

Branche `perf/mirror-vb2` depuis `76ae9448` (`c36ba73b`) : empilement linéaire vérifié
(`76ae9448` → `bdc566d7` → cherry-pick `f7e126d4` → commit build).
`bdc566d7` porte le port wgpu `mirror-lite` gaté par kill-switches
`PS3BASE_MIRROR_LITE*` (défaut allumé si unset, lu paresseusement au premier draw)
+ histogramme portable (sentinelle `sessionframes` seule dans `uwp_entry`,
timer `StageuTimer` adapté à la double voie `stageu_flush`, submit final de
`present_frame`). Cherry-pick `f7e126d4` (`perf(vblanksync)`, patch-id identique
à `b7b0e244` du bras A) ajoute la sonde `GVBS1` ; commit `c261db25` ajoute
`poll_wait.h` (md5 `d213cbd5…`, requis par `rsx_renderer.cpp` de `76ae9448`,
absent de l'arbre GitHub, reprise inchangée de `400a9b02`).

Émetteur `frames.bin` unique, vérifié en code : quand la sonde est armée,
`rsx_renderer` ne fait que stasher l'image `GFRM1` (`stash_gfrm`) et
`emit_pending()` (thread FIFO) est le seul écrivain — il écrit la paire
adjacente `GFRM1[n]` puis `GVBS1[n]` (80 o chacun, `flip_seq` = `frame` du CSV)
une fois `flip_done` scellé, flushée à chaque paire. L'ancien écrivain direct
de `mirror-lite` (qui écrivait seul dans `frames.bin` sans `GVBS1`, d'où les
vb estimés `round(gap/16 667)`) est remplacé, pas doublé : un seul émetteur,
aucun doublon. Désarmé, le chemin historique direct est inchangé.

Kill-switch : `PS3BASE_MIRROR_LITE=0` = `76ae9448` exact (chaque lot
`_BGKEY/_BE/_STAGEU/_PROBES/_DUMMY/_CLOCKS/_MISC/_COUNTERS` retombe sur le
chemin historique). La sonde `GVBS1` reste active dans les deux cas : elle est
armée par la sentinelle `sessionframes`/`GOWA_FRAMES_HIST`
(`frametimeline::armed()` = `env_on()`), indépendante du kill-switch mirror —
c'est une mesure, pas un levier.

## Artefact déposé

`_candidates/gta/mirror-vb2-0902.dll` (63 613 440 o, md5
`c65006824d3d798625c5666285bfbba4`, relu en flux NAS = bac) +
`mirror-vb2-0902.json` (md5 flux `c7315ca3c4287156b40c536424ace8e5`, conforme).
Build-id `mirror-vb2-0902`, `PS3BASE_BUILD_ID=mirror-vb2-0902`.

Bac neuf `gta-mirror-vb2-0859` (`sbx_5s52np75dz`, xlarge, clone GitHub direct
`perf/mirror-vb2` @`c261db25` — aucun bundle/archive >50 Mo sur noext),
recette corrigée POSIX (toolchain explicite md5 `8374f61c…`, `poll_wait.h`
md5 `d213cbd5…`, `out-gta` + `wgpu-native` repris du bac du bras A
`gta-frames-vb2-0836` via liens signés Harbor, md5 archives `52a00fa9…`/
`046a785a…` vérifiés), cible unique `ps3base_uwp`, `RelWithDebInfo`,
`EXPORT_GATE=OFF`, `PS3BASE_BUILD_UWP_DLL=ON`, profil `gta`/`BLES02219`,
`-j8`, strip `--strip-all`. Build terminé 08:11, dépôt NAS 09:12 (avant 10:00).

Preflight `--profile gta` (outil à jour, ancre exacte, md5 `ef0b268a…`) :
`VERDICT: OK` (12 DLL importées == référence, `KERNEL32=77`, `wgpu_native=51`,
exports 6/6, delta PE = 0, build-id `mirror-vb2-0902` lu à l'ancre exacte,
`ABI threading : OK`, toolchain `14-posix` présent, `13-win32` artefact
toléré). Chaînes binaires (ASCII + UTF-16LE, relu dans le bac = NAS) :
`mirrorlite:` (1 ASCII), `GVBS1` (1 ASCII), `sessionframes` (3 ASCII + 1
UTF16LE), `GOWA_FRAMES_HIST` (3 ASCII + 1 UTF16LE), `sessionframes armed`
(2 ASCII), `PS3BASE_MIRROR_LITE` (9 ASCII), `counters:` (1 ASCII).

Gardes NAS (flux SMB, lecture seule) : `xbox-nas-verify.py mirror-vb2-0902`
→ **ARMABLE** (exit 0, `SF+ GOWA+ ARM+ cpt 5/5`, md5 lu = md5 bac ;
`env.txt` absent, informatif — l'armement réel est la sentinelle) ;
`xbox-hist-verify.py smb:_candidates/gta/mirror-vb2-0902.dll` → **ARMABLE**
(exit 0 ; compteurs déduits du JSON : `mirrorlite:`, `counters:`, `armed:`,
`vblanksync:`, `PS3BASE_MIRROR_LITE`, `hash_hits`).
Dépôt par `smbclient put` en flux (lien signé Harbor → `put /dev/stdin`),
puis relecture indépendante depuis le NAS (`get … /dev/stdout | md5sum` =
md5 bac, taille conforme ; `DEPOSIT-PROTOCOL.md`).

## Rôle : bras B de la session propre (bras A = `frames-hist-vb2-0838`)

Cette DLL est le bras **B** de la session propre de confirmation `mirror-lite`
(bras A = `frames-hist-vb2-0838`, md5 `bcd3b1aec8c8050fd6978519c431e589`,
63 596 032 o : `76ae9448` + histogramme portable + `GVBS1`, mesure seule).
Le couple A/B porte donc `GVBS1` des deux côtés : les seuils `≥3 vb`/`≥4 vb`
se lisent en vb exacts (delta du compteur de ticks `g_vb_seq` entre deux
`flip_done`, sans `round()`), y compris le critère de confirmation
`≥3 vb` sans l'erreur d'estimation (~26 % mal classées, biais ≈−6 pts) qui
plafonnait `mirror-lite-hist-0452`. Le Δ exact est comparable au Δ exact ;
le Δ estimé ne l'est qu'à lui-même.

**Avertissement** : ne pas mélanger un bras exact et un bras estimé dans un
même Δ. `mirror-lite-hist-0452` (vb estimés) reste valide pour les
comparaisons historiques déjà situées en estimé ; dès que `≥3 vb`/`≥4 vb`
décide, apparier `frames-hist-vb2-0838` (A exact) avec `mirror-vb2-0902`
(B exact + mirror). Un Δ exact-contre-estimé hérite du biais d'estimation
côté estimé et ne prouve rien.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou paires
`GFRM1`/`GVBS1` désalignées, `hist_source=log-averaged`, `hist_total` ≠ flips
fenêtre, fenêtre effective divergente > 10 %, build-id mismatch, `mirrorlite:`
absent ou `hash_hit_pct` ≠ ~99 %, `DEVICE LOST`/crash (restaurer `c36ba73b`
avant relance). Aucun run, aucune console dans cette livraison.
