# VARIANT-TEXMEMO2-HIST — mémo bind textures + histogramme portable (BUILD only, aucun run)

Branche `perf/texmemo2-hist` depuis `perf/texmemo2` (`aa8d7179`),
commit `bd2ee4d2`. Base `76ae9448` (= `c36ba73b`).
**Aucun run, aucune console.**

Motif : `texmemo2-2134.dll` (md5 `a0e5b18b887ac0864abfeba05ebeb16e`,
63 581 184 o, NAS `_candidates/gta/`) expose la sonde `texmemo:`
(`saved`/`emitted`) mais **pas** la sonde `sessionframes`
(ni `frames.bin` GFRM1, ni `frametimeline.csv` / `-summary.txt`)
— donc ni `% ≥3 vb` ni `% ≥4 vb` par image (les deux chiffres
exigés par le superviseur, `VERDICT-VB.md`), ni `Δ draw ms` par
image. Ce combiné fournit le bras B `--probe frames-hist` du
levier texmemo2, seul jugeable en distribution des vblanks.

## Paquet déposé (flux NAS relu)

- `_candidates/gta/texmemo2-hist-0322.dll` : **63 594 496 o**, md5
  **`29eef997bff37169c464c244bf90b050`**, `.text` VirtualSize
  `0x039e2140`. Δ vs `texmemo2-2134` (63 581 184 o,
  `a0e5b18b…`) : +13 312 o (patch hist seul). Déposé en flux
  (`curl` lien signé Harbor → `smbclient` auth noext,
  `/dev/stdin`, aucun fichier local >50 Mo) ; md5 relu en flux
  NAS = bac = JSON.
- `_candidates/gta/texmemo2-hist-0322.json` : md5
  **`0e126edf628cba0ccb0b991784105c40`**, 4 270 o
  (`fields_to_extract` : ligne `texmemo:`, armement hist,
  sorties `frames.bin`/`frametimeline.csv`/`-summary.txt`,
  kill-switch).
- **Préflight `--profile gta` OK** : 12 DLL == référence,
  `libwinpthread-1.dll` présente (11), `KERNEL32=77`, aucun
  import interdit, `wgpu_native.dll` 51, 6 exports dont
  `ps3base_uwp_main`, build-id `texmemo2-hist-0322` lu à l'ancre
  exacte, delta PE 0, GCC 14-posix (13-win32 artefacts .o
  tolérés).
- **Chaînes présentes** (relu en flux NAS) : `texmemo:` ×1,
  `texmemo: saved` ×1, `sessionframes` ×2 ascii + ×1 utf16le,
  `GOWA_FRAMES_HIST` ×3 ascii + ×1 utf16le,
  `GOWA_FRAMETIMELINE` ×2, `sessionframes armed` ×2, build-id
  ×1.

## Build (bac neuf POSIX, recette corrigée)

Bac Harbor **neuf** `gta-texmemo2-hist-0322` (`sbx_zmhioanek3`,
xlarge), arbre `/workspace/src` (clone GitHub `origin` public
`perf/texmemo2-hist` `bd2ee4d2` par `git push` direct — aucun
bundle/archive >50 Mo sur noext), `cmake/toolchain-posix.cmake`
(md5 `8374f61c…`, GCC 14-posix, `Thread model: posix` vérifié),
`poll_wait.h` build-local (md5 `d213cbd5…`), `out-gta` +
`third_party/wgpu-native` (md5 `f4c6a94c…`) repris du bac témoin
`gta-timeres-hist-0205` par liens signés bac→bac (md5 vérifiés),
`RelWithDebInfo`, `PS3BASE_BUILD_UWP_DLL=ON`,
`PS3BASE_EXPORT_GATE=OFF`, `PS3BASE_UWP_PROFILE=gta`,
`PS3BASE_UWP_TITLE_ID=BLES02219`,
`PS3BASE_GENERATED_DIR=out-gta/ppu`, `GOWA_SPU_GENERATED_DIR=out-gta/spu`,
`PS3BASE_SPU_NATIVE_GEN_DIR=out-gta/gen/spu`,
`WGPU_DIR=third_party/wgpu-native`, cible `ps3base_uwp` seule,
`-j8`, `x86_64-w64-mingw32-strip --strip-all`,
`PS3BASE_BUILD_ID=texmemo2-hist-0322`.

Incident bac : le premier bac neuf `gta-texmemo2-hist-build`
(`sbx_bijftt4mtd`) a été supprimé (`deleting` → absent) pendant
le build, sans erreur du compilateur (activité quasi nulle au
moment de l'effacement) ; rebuild complet dans le bac neuf
ci-dessus, source et étage identiques (md5 vérifiés des deux
côtés). Aucune DLL issue du bac supprimé n'a été livrée.

## Mécanisme (inchangé, texmemo2 `aa8d7179`)

- `runtime/src/gpu/wgpu_backend.cpp` : `bind_for` garde par unité
  la dernière paire (vue, sampler) et la sert sans re-lookup si
  la clé complète est identique : `pixels`, `content_hash`
  (haché source du renderer, recalculé à chaque décodage : un
  contenu réécrit change la clé), `vk_format`, `width`/`height`,
  `bytes`, `bytes_per_texel`, `mip_count`, `mapping[4]`,
  `texture_offset`/`texture_main` (unité adossée à une surface),
  registres sampler (`address`/`control0`/`filter`/`levels`/
  `shadow`) et la passe courante. Génération globale invalidée
  par `clear_bind_cache`, `bind_cache_evict`, `drop_views_of`
  (éviction de texture), `make_targets` et `shutdown` ;
  compteur de passe incrémenté à chaque `begin_pass` réel.
  Seuls les succès réels sont mémorisés (ni dummy, ni fallback,
  ni upload refusé) : un échec retente au draw suivant
  exactement comme en base. Kill-switch :
  `PS3BASE_TEX_MEMO=0` = comportement historique exact.
  Compteurs `texmemo: saved … emitted …` (cumul) dans le bloc
  périodique de `bind_for` — **conservés inchangés** (vérifié au
  diff : aucun hunk texmemo touché par le patch hist).

## Ajout histogramme portable (mesure seule, `bd2ee4d2`)

Patch `docs/perf/hist-portable.patch` (`git apply` sans conflit,
hunks `wgpu_backend.cpp` = include + `stageu_flush` + submit
seuls, ligne `texmemo: saved/emitted` et les 6 invalidations
intactes — vérifié au diff).

- `frametimeline.{h,cpp}` : gaps par image, 5 buckets
  demi-ouverts `[<16,7 / [16,7,33,4) / [33,4,50) / [50,66,7) /
  ≥66,7 ms)`, p50/p95/p99/max, `frames.bin` GFRM1 +
  `frametimeline.csv` + `frametimeline-summary.txt` sous
  `LocalState\session\`.
- Armement : constante partagée `GOWA_FRAMES_HIST` + sentinelle
  vide `LocalState\sessionframes` seule (`uwp_entry.cpp`, 0
  `env.txt`) → `GOWA_FRAMES_HIST=1` (+ alias
  `GOWA_FRAMETIMELINE=1`) + `GOWA_SESSION_DIR` ; désarmé : 1
  branche/hook, 0 `now_ns()`, aucun fichier (inerte).
- Aucun rendu/attente/bind modifié : hooks no-op désarmés ;
  armé, `steady_clock`+`fprintf`/`fflush` par image (coût de
  mesure connu, cf. `HIST-PORTABLE.md`).

## Critères de jugement (session `--probe frames-hist`, aucun run ici)

Critères = **les deux chiffres vblanks par image** (`frames.bin`
GFRM1 relu en flux, `hist_source=frames.bin` exigé — jamais
`log-averaged`, verdict refusé sans `frames.bin` exploitable) :

- **Primaire 1 — `% ≥3 vb` et `% ≥4 vb`** (fenêtre marche,
  `xbox-vb-dist.py` : fractions 2/3/≥4/≥3 vb, IC95 Wilson,
  Δ Newcombe B−A ; sources exactes GVBS1/`vb=` sinon
  `round(gap/16,67 ms)` estimé, Δ refusé si sources ≠) :
  **les deux en tête de verdict** (`VERDICT-VB.md`) —
  `% ≥3 vb` = objectif final ≈ 0 ; `% ≥4 vb` = jalon 0, jamais
  présenté comme objectif atteint. Buckets lus sur
  `frametimeline-summary.txt` (`hist_33_4_50` ≈ 3 vb,
  `hist_50_66_7`+`hist_ge66_7` au-delà) et recount GFRM1.
- **Primaire 2 — `Δ draw ms`** (`xbox-drawcost.py` : coût par
  draw µs/draw + décomposition exacte du Δ draw effectif en
  effet coût / effet nombre / résidu) : le levier vise le poste
  bind (3,19 µs/draw, 61 % du `before`) — `draw ms` et
  `us_per_draw` en baisse vs bras A, `draws/image` stable
  (scène comparable) ; si le coût/draw baisse mais que le
  nombre de draws baisse aussi, scène différente ⇒ non
  concluant, pas un gain du levier.
- **Preuve de levée** : `texmemo: saved N emitted M` au log B —
  `saved` croissant en scène (hits du mémo), `emitted` =
  évaluations qui ont seulement tenté le mémo ; sans cette
  ligne, levée non prouvée (kill-switch, build-id ≠
  `texmemo2-hist-0322`, ou `PS3BASE_TEX_MEMO=0`) ⇒ session
  invalide, pas un verdict mécanisme.
- **Secondaire** : gap moyen (p50 des gaps `frames.bin`) et
  `spikes/min` (images ≥50 ms/min) en baisse ou stables ;
  p99/p99.9 et max des gaps (`frametimeline-summary.txt`)
  en baisse ou stables. Somme des 5 buckets = `hist_total`
  ≈ flips de la fenêtre.
- Validité : `sessionframes armed` dans
  `LocalState\session\ps3base.log`, `frames.bin` GFRM1 relu,
  `hist_total` ≈ flips. Sans `frames.bin` exploitable :
  `hist_source=log-averaged(INTERDIT comme preuve)` — verdict
  refusé, pas moyenné.

| Issue | Lecture |
|---|---|
| **`% ≥3 vb` et `% ≥4 vb` en baisse + `Δ draw ms` < 0, captures identiques** | Le mémo bind est effectif et inoffensif : coût/draw ↓, distribution resserrée, rendu prouvé identique au pixel. Candidat adoption. |
| **`saved`↑ mais `% ≥3/≥4 vb` et `Δ draw` inchangés** | Le mémo sert des paires, mais le bind n'est pas le poste qui fait les images lentes : levier disculpé sur les spikes, gain borné au `before` CPU — ne pas conclure au-delà. |
| **Captures divergentes (noir/magenta ou PSNR < 25)** | Texture périmée servie silencieusement (clé incomplète ou invalidation manquante) : rejet immédiat, quel que soit le gain mesuré. Contre-épreuve `PS3BASE_TEX_MEMO=0` sans rebuild = rendu identique à `c36ba73b` attendu. |
| `texmemo:` absent du log B ou `saved=0` | Levée non prouvée (kill-switch, build-id ≠ `texmemo2-hist-0322`, ou `PS3BASE_TEX_MEMO=0`) ⇒ session invalide, pas un verdict mécanisme. |

**Preuve pixel (readback) obligatoire — une texture périmée se voit** :
les captures t0/t30/t60 des deux manches doivent être comparées
(`xbox-capture-diff.py` : `identique`/`acceptable`/`divergent` ;
divergent si magenta ≥0,5 %, noir ≥90 %, PSNR <25 dB, RMSE >20
ou >10 % de pixels différents). Le risque clé de ce levier est
une **mauvaise texture liée silencieusement** (vue/sampler
périmés) — invisible aux compteurs et à l'histogramme, visible
au pixel. Aucun verdict d'adoption sans captures
`identique`/`acceptable` sur les trois temps ; toute divergence
= rejet (cf. tableau). BMD : runtime seulement, jamais le rendu
(mêmes flips/draws ; `draws/flip` = contrôle/alerte, jamais
motif d'invalidité) — mais ici le rendu *est* le risque, d'où
le readback comme critère de premier rang aux côtés de `Δ draw`.

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=29eef997bff37169c464c244bf90b050 \
B_SIZE=63594496 \
EXPECT_B_ID=texmemo2-hist-0322 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/texmemo2-hist-0322.dll'
```

Même commande avec `--dry-run` d'abord, puis sans. Sentinelle à
poser avant lancement : `sessionframes` (hist). Contre-épreuve
sans rebuild : `PS3BASE_TEX_MEMO=0` = retour exact à `aa8d7179`
sans le mémo (donc historique `c36ba73b` sur le bind).

**Rendu identique attendu (même vue, même sampler)** : le mémo
sert la paire (vue, sampler) déjà liée par `bind_for` lui-même
à la passe courante, sous clé complète identique — aucun
nouveau lookup, aucun nouvel objet GPU, aucun changement
d'ordre d'émission. L'histogramme ne fait que mesurer (1
branche/hook désarmé, 0 effet GPU/rendu). La seule divergence
possible est un bug de clé/invalidation, et elle se voit au
readback pixel ci-dessus. Aucun run dans cette livraison.

## Provenance / état de branche

- Candidat livré = `bd2ee4d2` sur `76ae9448` (`perf/texmemo2-hist`,
  poussé sur `Noext/ps3base2` — `origin` public pour le clone bac).
  `docs/progress.md` non touché (build seul, critère non vert —
  pas de run).
- Distinction : `texmemo2-2134.dll` (`a0e5b18b…`, sans hist) ne
  porte ni `sessionframes` ni `GOWA_FRAMES_HIST` — cette fiche
  décrit l'empilement `bd2ee4d2`, seul jugeable en distribution
  par image (`--probe frames-hist` impossible sur `texmemo2-2134`).
- Fichiers build-locaux **non commités** (comme les précédents) :
  `cmake/toolchain-posix.cmake`, `runtime/include/runtime/poll_wait.h`,
  `third_party/wgpu-native/`, `out-gta/` — repris du témoin.

Aucun run, aucune console.
