# VARIANT-BINDMEMO-HIST — bindmemo + histogramme portable (build only, aucun run)

Branche `perf/bindmemo-hist` depuis `perf/bindmemo` (`abc6b330` =
`cba98c07` sur `76ae9448` = `c36ba73b`), commit `aad9fbac` (patch
histogramme portable, sentinelle seule, inerte quand désarmé).
La ligne `bindmemo: skipped … emitted … (cumul)` et les invalidations
(`clear_bind_cache`, `bind_cache_evict`, `drop_views_of`,
`make_targets` ×2, `shutdown` via `clear_bind_cache`, compteur de
passe à chaque `begin_pass` réel) sont inchangées — vérifié par
`git diff` : aucun hunk bindmemo touché par le patch (seuls hunks hist
dans `wgpu_backend.cpp` : include `frametimeline.h`, `StageuTimer`
dans `stageu_flush`, submit encadré `submit_begin`/`submit_end`).

Motif (`RECORD-QUEUE.md`) : `bindmemo-2142` (`faf1af27…`) ne porte pas
`sessionframes` (0 hit ASCII+UTF16LE, `bindmemo:` oui) → impossible de
donner `% ≥3 vb` et `% ≥4 vb` par image (le juge du levier
`record`/`bind`). Ce combiné fournit le bras B `--probe frames-hist`
du levier bindmemo, contre A officielle `frames-hist-2332`.

## Artefact déposé

`_candidates/gta/bindmemo-hist-0327.dll` (63 592 960 o, md5
`a46e52947b2e5ac0feefe3b212ffac29`, relu en flux NAS = bac) +
`bindmemo-hist-0327.json` (md5 `7ce2dcb56639e7b60aeb01bb404cd2f1`,
5522 o, relu en flux, conforme). Build-id `bindmemo-hist-0327`,
`PS3BASE_BUILD_ID=bindmemo-hist-0327`.

Bac neuf `gta-bindmemo-hist-0325` (`sbx_ehggvekhwr`, xlarge, source
clonée GitHub `origin` public `perf/bindmemo-hist` @`aad9fbac`, code
amené par `git push` direct — aucun bundle/archive >50 Mo sur noext),
recette corrigée POSIX (toolchain explicite md5 `8374f61c…`,
alternatives mingw basculées `-posix`, `Thread model: posix` vérifié,
`poll_wait.h` build-local md5 `d213cbd5…`, `out-gta` + wgpu repris
bac→bac du bac `gta-timeres-hist-0205` en flux Harbor signé, md5
tgz vérifiés `49529c48…`/`52a00fa9…`, wgpu dll `f4c6a94c…`), dossier
`build-bindmemo-hist-0327` neuf, cible unique `ps3base_uwp`,
`RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`,
strip `x86_64-w64-mingw32-strip --strip-all`.

Dépôt NAS en flux : liens signés Harbor (`sandbox_repo_serve`
download) récupérés sur noext par `curl` et déposés via l'auth RW
noext (`smbclient -A /root/.config/xbox-smb-rw.auth … put
/dev/stdin`), sans fichier local durable ni `/tmp` >50 Mo ; md5
relus en flux NAS identiques au bac (`a46e5294…` / `7ce2dcb5…`).

Preflight `--profile gta` dans le bac : `VERDICT: OK` (12 DLL
importées == référence, `KERNEL32=77`, `WINMM=1`, exports 6/6
(`ps3base_uwp_main`), `wgpu_native=51`, build-id exact à l'ancre,
delta PE = 0, `.text 0x39e1c00`, taille 63 592 960 o, aucun
`TlsAlloc`/`ConditionVariable`, GCC 14-posix présent). Chaînes
binaires (ASCII + UTF-16LE, strip `--strip-all`) : `bindmemo:`
(1 ASCII), `PS3BASE_BIND_MEMO` (1 ASCII), `sessionframes`
(3 ASCII + 1 UTF16LE), `GOWA_FRAMES_HIST` (3 ASCII + 1 UTF16LE),
`sessionframes armed` (2 ASCII), build-id (1 ASCII).
`xbox-hist-verify.py smb:_candidates/gta/bindmemo-hist-0327.dll
--counters 'bindmemo:'` en flux NAS : **ARMABLE** (exit 0) — le
pré-contrôle binaire `--probe frames-hist` accepte donc ce bras B,
contrairement à `bindmemo-2142` (0 hit `sessionframes`/
`GOWA_FRAMES_HIST`, exit 2 ABSENTE) qui mourrait avant toute mesure vb.

## Ce que la session prouve

Critères (famille **b**, levier `record`/`bind` —
`xbox-record-delta.py` + `xbox-vb-dist.py`, fenêtre `ly-` +5,2→+62,2 s,
A contemporaine `frames-hist-2332`, ordre BA, 2 manches) :

| Métrique | Attendu si le mémo mord | Réf. |
|---|---|---|
| **% ≥3 vb** (images à 3 vblanks, 33,4–50 ms, vivier draw de `WAIT-VS-DRAW` : 18 %) | **↓** vs A (k/n, pts, IC95 par image) | `VERDICT-VB`/`VB-DIST` |
| **% ≥4 vb** (≥50 ms) | **↓** | 8,6 % en pool |
| **Δ draw ms** (B−A, `xbox-record-delta.py` : bootstrap blocs, IC95) | **↓ significatif** (IC95 exclut 0), décomposition `record` vs reste | critère `RECORD-PLAN` : IC95 exclut 0, ≥1 ms/img pour adoption |
| `bindmemo: skipped/emitted` (cumul `bind_for`) | `skipped` croissant en scène (draws consécutifs même groupe+`dyn[4]`) ; `PS3BASE_BIND_MEMO=0` ⇒ `skipped` = 0 historique | `VARIANT-BINDMEMO` |
| preuve pixel | rendu **identique** à `c36ba73b` (capture appariée, classe P1 mémo : contre-épreuve kill-switch) | ci-dessous |

Histogramme (sentinelle `LocalState\sessionframes` seule) :
`session/frames.bin` (`GFRM1`, 80 o/rec : `gap,draw,bind,record,…`),
`session/frametimeline.csv` (1 ligne/image : `gap_ms`, `draw_ms`,
`put_wait_us`, `sema_wait_us`, `sync_wait_us`, `stageu_us`,
`submit_us`), `session/frametimeline-summary.txt` (`hist_*` buckets +
`gap_ms p50/p90/p95/p99/max`, `hist_total`). Preuve
`sessionframes armed` dans `session/ps3base.log`.

**Borne faible — à lire avant tout run** : le gain de poste sourcé
sur `76ae9448` (`DRAW-COST@ec0b1939`, `RECORD-CLAIMS-AUDIT`) est
≈0,36 µs/draw ≈ **0,38 ms/img** (borne supérieure de poste, non
testée). L'effet attendu est donc **sous le seuil d'une session
simple** (1 ms/img requis par `RECORD-PLAN` ; bruit de manche
typiquement >0,38 ms). Ce test sert à **confirmer ou écarter**, pas
à espérer : `skipped > 0` avec Δ draw IC95 inclusif et `% ≥3/≥4 vb`
inchangés = levier présent mais sous le bruit ⇒ écarté en solo
(conservé comme candidat d'empilement seulement si un levier
`record` plus gros passe d'abord) ; `skipped = 0` = mémo inopérant
(`dyn` change par draw, cf. `RECORD-QUEUE` : à distinguer de
`statememo` écarté) ⇒ rejeté sans appeal. Ne pas présenter un
Δ vb non significatif comme un gain.

Verdict sur la session BA complète :

- **Confirmer** : `skipped` > 0 croissant, Δ draw < 0 avec IC95
  excluant 0 (même <1 ms/img, documenté comme sous le seuil
  d'adoption solo), `% ≥3 vb` et `% ≥4 vb` en baisse concordante,
  pixel identique.
- **Écarter** : `skipped` = 0 (inopérant), ou Δ draw / % vb inchangés
  avec IC95 inclusif ample (sous le bruit, borne 0,38 ms/img),
  ou pixel divergent (voir risque).
- **Disculper le poste** : `skipped` > 0 mais `record`/draw
  inchangés ⇒ le coût `SetBindGroup` n'est pas le poste (le lookup
  `bind_for` reste).

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged` (INTERDIT comme preuve), `hist_total` ≠
flips fenêtre, fenêtre effective divergente > 10 %, build-id
mismatch, `bindmemo:` absent ou `skipped`/`emitted` non monotones,
`DEVICE LOST`/crash (restaurer `c36ba73b` avant relance). Kill-switch
sans rebuild : `PS3BASE_BIND_MEMO=0` = historique exact octet pour
octet ; sentinelle `sessionframes` seule arme l'histogramme.

## Risque — groupe périmé (preuve pixel obligatoire)

Le risque clé du mémo (inchangé vs `bindmemo-2142`) : un groupe
périmé servi après un clear/une éviction si une invalidation manquait
(`clear_bind_cache`, `bind_cache_evict`, `drop_views_of`,
`make_targets`, `shutdown`, `begin_pass`) = mauvais bind group lié
silencieusement, rendu faux sans crash. La session doit donc inclure
la **preuve pixel** (rendu identique à `c36ba73b`, classe P1 mémo)
**avant** toute lecture des % vb ; contre-épreuve
`PS3BASE_BIND_MEMO=0` sans rebuild si divergence. Les invalidations
sont conservées inchangées dans ce combiné (vérifié par diff), donc
le risque est celui de `cba98c07`, pas un risque nouveau du patch hist.

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/xbox-proof
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=a46e52947b2e5ac0feefe3b212ffac29 \
B_SIZE=63592960 \
EXPECT_B_ID=bindmemo-hist-0327 BUDGET=480 \
  ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/bindmemo-hist-0327.dll'
```

Même commande avec `--dry-run` d'abord (pré-contrôles seuls), puis
sans `--dry-run`. Budget BA par défaut 480 s (2 manches, une session,
format mécanisme, sans ABBA ni `--require-aa` sauf `aa-noise.json`
valide). Restauration `c36ba73b` après chaque manche prouvée par md5
en flux (exit 3 = restauration non prouvée ⇒ arrêt). Kill-switch à
chaud : `PS3BASE_BIND_MEMO=0` = historique exact ; sentinelle
`sessionframes` seule arme l'histogramme.

**Rendu identique attendu** : par construction le mémo ne saute que
le `SetBindGroup` redondant (même groupe, même index, même passe,
même génération, mêmes `dyn[4]`) — si la clé est exacte, aucun pixel,
aucun ordre de draw ne change ; les hooks histogramme sont no-op
désarmés (1 branche/hook, 0 `now_ns()`, 0 ligne/fichier/allocation).
Identique attendu ≠ prouvé : la preuve pixel reste exigée ci-dessus.
Aucun run dans cette livraison.
