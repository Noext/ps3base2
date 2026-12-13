# VARIANT-FRUSTUMCULL — cull exact frustum, OFF par défaut (build only, aucun run)

Branche `perf/frustumcull` depuis `76ae9448` (= `c36ba73b`), commit
`96284a9c` (cull + patch histogramme portable inclus, sentinelle
`sessionframes`). Kill-switch **OFF par défaut** :
`PS3BASE_FRUSTUMCULL=1` requis pour activer ; `0`/absent = chemin
historique octet pour octet (une branche prédite, aucun compteur,
aucune lecture). Raison de l'OFF par défaut : la preuve pixel
(200 images ON vs OFF, diff = 0) n'est pas encore faite — voir
protocole ci-dessous, condition d'activation.

Ce que fait le test (`rsx::draw()`, après décodage `vdata[]`, avant
pipeline/record — les binds textures précèdent déjà dans l'ordre du
code, le gain porte donc sur pipeline/record/draw/mirror) : bbox clip
`[-w,w]³` calculée sur les sommets **réellement indexés** via
`idx_out`/`indices` (rebiaisés par `vmin`, `RESTART`/hors-bornes
ignorés). Rejet seulement si **tous** les sommets indexés violent le
**même** plan (`x>w`, `x<-w`, `y>w`, `y<-w`, `z>w`, `z<-w`, avec
`w>0` partout) : alors tout le clip-space est hors frustum, aucun
faux négatif, image identique par construction. Zéro sommet indexé
ne rejette rien (pas de rejet vacuité).

Slot position = **provenance microcode VP** (`vp.pos_slot` /
`pos_matrix`, suivi par lane `DP4`/`MOV` dans `vp_decompiler.cpp`) :
jamais une hypothèse « slot 0 » (`v0` est constant ici,
`vstrides[0]==0`) ni « pos × c264 » supposée. VP non reconnu affine
simple (`pos × c264..c267` ou copie directe déjà clip) → compteur
`vp_nonaffine`, jamais cullé. Gardes d'état → compteur
`skipped_state`, jamais cullé : `zpass`/occlusion actif
(`R(0x17CC)` ou requête en file), report en attente (requêtes
compteur), `zcull` actif (`0x1804`/`0x1D84`), user clip planes
(`0x1478`), depth clamp/bounds (`DEPTH_BOUNDS_ENABLE`), cible autre
que le RT principal ou masque partiel (`colors.size()!=1`, `!main`,
`COLOR_MASK!=0xF`), slot sans données ou `stride!=16`.

Compteurs (fenêtre 60 presents, dump dans `present()` puis reset) :

```
frustumcull: tested=N skipped=N skipped_state=N vp_nonaffine=N us=N planes=x+:.. x-:.. y+:.. y-:.. z+:.. z-:..
```

`us` = coût du **test lui-même** (`ticks()` autour de la boucle bbox),
pas du draw évité. Pré-contrôle binaire ARMABLE :
`xbox-hist-verify.py smb:_candidates/gta/frustumcull-0515.dll
--counters frustumcull:,PS3BASE_FRUSTUMCULL` → `ARMABLE` (sentinelle +
`sessionframes armed` + compteurs présents).

## Artefact déposé

`_candidates/gta/frustumcull-0515.dll` (63 596 032 o, md5
`2f2982911176caf9d75465edd9cd7da7`, relu en flux NAS = bac) +
`frustumcull-0515.json` (5703 o, md5 `fdc3c59801b4413eebca9a1e0092a99b`,
relu en flux NAS = bac, conforme). Build-id `frustumcull-0515`,
`PS3BASE_BUILD_ID=frustumcull-0515`.

Bac neuf `gta-frustumcull-0515` (`sbx_7wvhs5awnm`, xlarge, source
clonée GitHub `origin` public `perf/frustumcull` @ `96284a9c`, code
amené par `git push` direct — aucun bundle/archive >50 Mo sur noext),
recette corrigée POSIX (toolchain explicite md5 `8374f61c…`,
`poll_wait.h` build-local md5 `d213cbd5…`, `out-gta` + wgpu repris du
bac témoin `gta-timeres-hist-0205`, wgpu `f4c6a94c…` vérifié), cible
unique `ps3base_uwp`, `RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`,
strip. Dépôt DLL bac→NAS en flux depuis le lien signé, md5 relu en
flux NAS = bac.

Preflight `--profile gta` : `VERDICT: OK` (12 DLL importées ==
référence, `KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`,
build-id exact à l'ancre, delta PE = 0). Chaînes binaires (ASCII) :
`frustumcull:` (1), `tested=` (1), `skipped=` (1), `skipped_state=`
(1), `vp_nonaffine=` (1), `PS3BASE_FRUSTUMCULL` (1), `sessionframes`
(3 ASCII + 1 UTF16LE), `GOWA_FRAMES_HIST` (3 ASCII + 1 UTF16LE),
`sessionframes armed` (2 ASCII), `frustumcull-0515` (1).

## Ce que la session prouve (critères ajustés)

Bras A = `frames-hist-2332` officiel (md5
`fbb1c43f067fded4ce823aa051a0584a`, 63 591 936 o), apparié via
`--probe frames-hist` avec sentinelle posée avant lancement. Bras B =
`frustumcull-0515` avec `PS3BASE_FRUSTUMCULL=1`.

- **Images à ≥3 vblanks** (`hist_33_4_50`, 33,4–50 ms) et **≥4 vb**
  (`hist_ge_66_7`) en baisse vs bras A — le vivier draw.
- **`skipped` %** (`skipped/tested` sur la fenêtre) élevé avec
  `us/tested` bas : le levier cull effectivement, et le test coûte
  peu. `skipped_state` / `vp_nonaffine` dominants ⇒ cull inopérant
  (invalideur, pas un échec du test).
- **Δ draw ms** par image (`frametimeline` somme `draw`) en baisse
  cohérente avec `skipped × coût moyen par draw` évité. `us` élevé
  sans Δ draw ⇒ disculpé sur l'effet image malgré `skipped` élevé.
- **gap** p50/p90/p95/p99/max, **spikes/min**, **p99.9** (et max) sur
  `frames.bin` GFRM1 + `frametimeline-summary.txt` en contexte.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent ou
`hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, fenêtre
effective divergente > 10 %, build-id mismatch, lignes
`frustumcull:` absentes ou `tested=0` avec `PS3BASE_FRUSTUMCULL=1`,
`DEVICE LOST`/crash (restaurer `c36ba73b` avant relance).
Kill-switch : `PS3BASE_FRUSTUMCULL=0` (historique octet pour octet).

## Preuve pixel (condition d'activation par défaut — obligatoire)

Image identique **par construction** ne suffit pas : captures
obligatoires avant tout passage par défaut à ON. Protocole exact :

1. **Même build, même seed, même trajet** : deux séries de captures
   du même trajet piloté (même départ, mêmes entrées, même durée),
   l'une culling ON (`PS3BASE_FRUSTUMCULL=1`), l'autre OFF
   (`PS3BASE_FRUSTUMCULL=0`/absent). Toute différence de build, seed
   ou trajet invalide la preuve — on ne prouve que le seul effet du
   cull.
2. **Capturer ≥200 images par série** (PNG ou JPEG), appariées par
   index (tri naturel) ou par nom avec `--pairs`. L'outil refuse de
   conclure sous le seuil : `preuve insuffisante` (exit 2) si
   <200 paires, image manquante ou indécodable.
3. **Comparer en égalité stricte bit à bit** — jamais PSNR, jamais de
   tolérance : chaque paire doit avoir des octets égaux, ou des
   pixels décodés égaux si l'encodage diffère (filtrage PNG). Un
   seul pixel différent suffit à rendre le verdict `divergent`
   (exit 1) : un objet culled à tort sur quelques pixels garde un
   PSNR excellent en changeant l'image, le culling exact doit être
   invisible, tout écart prouve un faux positif.
4. **Outil** : `scripts/xbox-pixel-proof.py DIR_ON DIR_OFF` (copie
   durable `ps3base2/scripts/`, md5 `cefefb60…` ; lecture seule,
   aucun run). Verdicts : `preuve OK` (exit 0, ≥200 paires, zéro
   écart) ; `divergent` (exit 1) ; `preuve insuffisante` (exit 2).
   Modes `--min N` (seuil explicite, défaut 200), `--pairs`
   (appariement par nom), `--check` (`$PIXEL_PROOF_ON`/
   `$PIXEL_PROOF_OFF`). Tests : `scripts/test_xbox_pixel_proof.py`.
5. **Activation** : seul un `preuve OK` autorise à passer le cull par
   défaut à ON dans un build ultérieur. Tant qu'il n'est pas fait,
   `PS3BASE_FRUSTUMCULL` reste OFF par défaut et la DLL livrée ne
   cull que sur demande explicite `=1`.

## Commande de session (dry-run d'abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=2f2982911176caf9d75465edd9cd7da7 \
B_SIZE=63596032 \
EXPECT_B_ID=frustumcull-0515 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/frustumcull-0515.dll'
```

Avec `PS3BASE_FRUSTUMCULL=1` dans l'environnement de la manche B
(seulement). Même commande avec `--dry-run` d'abord (pré-contrôles
seuls), puis sans `--dry-run`. Budget BA par défaut 480 s (2 manches,
une session, format mécanisme, sans ABBA ni `--require-aa`).
Restauration `c36ba73b` après chaque manche prouvée par md5 en flux
(exit 3 = restauration non prouvée ⇒ arrêt).

**Rendu identique par construction, preuve séparée** : le rejet
n'existe que si tous les sommets réellement indexés violent le même
plan clip à `w>0` — aucun faux négatif possible — mais la garantie
« image identique » ne devient activation par défaut qu'après le
`preuve OK` 200 images ci-dessus. Sans env, une branche prédite et
zéro lecture : chemin historique octet pour octet.
