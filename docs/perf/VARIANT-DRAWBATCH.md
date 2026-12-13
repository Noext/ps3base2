# VARIANT-DRAWBATCH — draws contigus de même état coalescés en un DrawIndexed (build only, aucun run)

Branche `perf/drawbatch` depuis `76ae9448` (= `c36ba73b`), commit
`90f06687` (drawbatch + histogramme portable appliqué depuis
`docs/perf/hist-portable.patch`, sentinelle `sessionframes` seule,
inerte quand désarmé). Ordre 4 du `RECORD-PLAN` (poste `DrawIndexed`,
17,7 ms de `draw` sur `76ae9448`).

## Mécanisme

`draw()` appelle `db_try_intake()` en tête (`wgpu_backend.cpp`, bloc
~l.4865). Un draw éligible est **copié** (sommets, indices, les 4 blocs
uniformes — les pointeurs `DrawInputs` meurent à la sortie de l'appel
RSX : ring append-only, `conv` thread-local réutilisé, `vs`/`fs` sur
pile) et **différé** ; son bind group est capté sans émission
(`g_batch_capture` dans `bind_for()`, les deux sites `SetBindGroup` —
hit cache BG et création — capturent au lieu d'émettre, tous les effets
de bord de `bind_for` restent ceux de l'historique). Les refus retombent
sur le corps historique inchangé, précédé d'un flush du batch en attente
(ordre de compositing préservé).

Flush aux barrières : `end_pass()` (point unique couvrant
chunk/resize/readback), `stageu_flush()` (point de sortie du ring, garde
anti-récursion `g_db_flush_active`), `clear()`, `present_frame()`,
`read_frame()`. Émission (`db_emit_batch`) : un `SetPipeline`, un
`SetBindGroup` (groupe + offsets dynamiques du premier segment), une
constante de blend, les vertex buffers concaténés par slot, un index
buffer recollé (chaque index + `vertex_count` cumulé des segments
précédents ; les indices sont déjà biaisés à `vmin` et `base_vertex` est
commun, porté par le seul `DrawIndexed` final). Fallback si un
`ring_upload` échoue : réémission segment par segment aux offsets
enregistrés à l'intake.

## Éligibilité stricte (tout refus est compté et journalisé)

Même objet pipeline, `vp_hash`/`fp_hash` (64 bits pleins),
`vertex_inputs`, `base_vertex`, constante de blend, contenu **et** taille
des 4 uniformes égaux (`memcmp` contre la copie du premier segment),
même pointeur de bind group **et** mêmes offsets dynamiques capturés,
slots pleins (aucun trou — le stand-in zéro historique n'est pas
batchable), numérotation dense, cible stable (offset/main/formats/
taille inchangés), `PS3BASE_WGPU_BG_CACHE` **activé** (hors cache,
`bind_for` crée un groupe neuf par draw aux offsets du draw : la fusion
réémettrait ceux du premier — refus systématique sinon), aucun env
`SPARSE_SLOTS`/`ALIAS_SLOT`/`CONST_ATTR`/`SKIP_UNTEXTURED`, `g.ready &&
g.color_view`. Bornes : 64 draws/batch, 1 MiB d'index recollé, 4 MiB de
sommets/slot ; dépassement = refus `size`.

Compteurs (fenêtre 5000 draws + à chaque refus borné à 20 lignes) :
`drawbatch: merged=N emitted=M refused=K saved_calls=C (window: … state=S size=Z other=O)`.
Kill-switch : `PS3BASE_DRAW_BATCH=0` = historique exact (intake et
flushes no-op).

## Artefact déposé

`_candidates/gta/drawbatch-0329.dll` (63 601 152 o, md5
`352d46967cc4a4e7f22adf782fd23430`, relu en flux NAS = bac = local) +
`drawbatch-0329.json`. Build-id `drawbatch-0329`.

Bac neuf `gta-drawbatch-0329` (`sbx_ulapgqss3q`, xlarge, source clonée
GitHub `origin` public `perf/drawbatch` @`90f06687`, code par
`git push` direct — aucun bundle/archive >50 Mo sur noext), recette
corrigée POSIX (toolchain explicite md5 `8374f61c…`, `poll_wait.h`
build-local md5 `d213cbd5…`, `out-gta` + wgpu md5 `f4c6a94c…` repris en
flux du bac `gta-timeres-hist-0205`, `PS3BASE_GENERATED_DIR=out-gta/ppu`,
`GOWA_SPU_GENERATED_DIR=out-gta/spu`), cible unique `ps3base_uwp`,
`RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip `--strip-all`.

Préflight `--profile gta` : `VERDICT: OK` (12 DLL importées ==
référence, `KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`,
`14-posix`, build-id exact à l'ancre, delta PE = 0). Chaînes binaires :
`drawbatch:` (5 ASCII + 5 UTF16LE), `sessionframes` (2+2),
`GOWA_FRAMES_HIST` (3+3), `PS3BASE_DRAW_BATCH` (1 ASCII).

## Ce que la session prouve

Critère `RECORD-PLAN` (fenêtre, n) : `% ≥3 vb` et `% ≥4 vb` des images
(`frames.bin` GFRM1 + `hist_*` du résumé frametimeline, sentinelle
`sessionframes` armée) + **`Δ draw ms`** mécanisme entre B et A
contemporaine (`timeres`/draw ledger). Compteur propre du levier :
`drawbatch: merged/emitted/refused/saved_calls` — `saved_calls` =
`DrawIndexed` évités ; si `merged` reste ~0 (ou refus `other` « BG cache
off » dominant sans `PS3BASE_WGPU_BG_CACHE`) le levier est disculpé sans
effet image, et la session doit être relancée avec le cache BG activé
pour mesurer le vrai taux de fusion. **Contrôle pixel obligatoire** :
readback/captures comparés B vs A (une erreur de fusion — slots épars,
offsets dynamiques divergents, ordre inversé — se voit) ; draws/img
inchangés exigés.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, fenêtre
effective divergente > 10 %, build-id mismatch, `drawbatch:` absent ou
`merged=0` avec refus massif non expliqué, `DEVICE LOST`/crash
(restaurer `c36ba73b` avant relance). Kill-switch :
`PS3BASE_DRAW_BATCH=0` = historique exact.

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=352d46967cc4a4e7f22adf782fd23430 \
B_SIZE=63601152 \
EXPECT_B_ID=drawbatch-0329 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/drawbatch-0329.dll'
```

Même commande avec `--dry-run` d'abord (pré-contrôles seuls), puis sans
`--dry-run`. Variables d'environnement de la manche B :
`PS3BASE_DRAW_BATCH` unset (=1, batch actif) et
`PS3BASE_WGPU_BG_CACHE=1` (requis pour fusionner — hors cache, refus
systématique compté `other`) ; bras A sans ces variables. Budget BA par
défaut 480 s (2 manches, une session, format mécanisme, sans ABBA ni
`--require-aa`). Restauration `c36ba73b` après chaque manche prouvée par
md5 en flux (exit 3 = restauration non prouvée ⇒ arrêt).

**Rendu identique par construction** : mêmes sommets (copies octet pour
octet), même ordre (flush avant tout refus/barrière), même état
(non-fusion si pipeline/hash/uniformes/groupe/offsets diffèrent) ;
seule la granularité d'émission change (N `DrawIndexed` → 1). Aucun run
effectué ici.
