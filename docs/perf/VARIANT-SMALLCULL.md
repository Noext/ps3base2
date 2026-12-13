# VARIANT-SMALLCULL — filtre draws < seuil, levier VISUEL désactivé par défaut (BUILD only, aucun run)

Branche `perf/smallcull` depuis `76ae9448` (= `c36ba73b`), commits
`92c65db7` (filtre + compteurs + sentinelle + patch histogramme portable inclus)
+ `7c2fdee3` (correction cast sentinelle, `static_cast`). **Aucun run, aucune
console dans cette livraison.**

## Ce que le levier retirerait

Prémisse du brief (drawgroups, session `drawgroups-0152`, 2×5000 draws) :
les draws de moins de 64 sommets ≈ 55,2 % des appels (v1 <16 ≈ 19 %,
v2 16–64 ≈ 36 %) et ≈ 50 % du temps de draw (7,3 ms/image). Le filtre retire
donc, **uniquement quand il est armé**, tout draw vérifiant
`vcount < seuil` (définition `vcount = vmax - vmin + 1`, déjà calculée dans
`draw()`) **et toutes** les conditions de sûreté ci-dessous — décision prise
après `vcount`/scissor, **avant** binds textures, décodage sommets et upload
d’uniformes, donc le gain est le draw évité entier (pipeline + record +
mirror), pas seulement le submit.

| Seuil | Retire (si toutes les gardes passent) | Part des appels visée (drawgroups) |
|---|---|---|
| 8 | `vcount` 1..7 | sous-ensemble de v1 |
| 16 | `vcount` 1..15 | v1 ≈ 19 % |
| 32 | `vcount` 1..31 | v1 + moitié de v2 |
| 64 | `vcount` 1..63 | v1+v2 = 55,2 % |

Inégalité **stricte** : seuil 16 saute 1..15 sommets et garde 16. Seuil borné
à `[0,64]`. Défaut `0` = **aucun filtrage** (branche unique, aucun compteur,
chemin historique octet pour octet).

## Garde-fous (TOUTES requises, sinon draw gardé)

Implémentés dans `smallcull_safety_ok()` (`runtime/src/gpu/rsx_renderer.cpp`,
appelée juste après le scissor vide de `draw()`) :

- **Cible principale uniquement** : `colors.size() == 1 && colors[0]->main`
  (surface présentable marquée `main` quand DMA == `CELL_GCM_LOCATION_LOCAL+1`).
  Exclut surfaces locales/offscreen (shadow, réflexion, post-process), depth-only
  et MRT.
- **Pas de prepass** : masque couleur plein `color_write_mask(0) == 0xF`
  (une passe masquée/depth-only ne passe jamais) + cible principale unique.
- **Blend trivial opaque** : `BLEND_ENABLE == 0`, masque MRT blend nul
  (`BLEND_ENABLE_MRT & 0xE == 0`), pas de logic-op (`LOGIC_OP_ENABLE == 0`).
- **Pas d’alpha-test / stencil / query** : `ALPHA_TEST_ENABLE == 0`,
  `STENCIL_TEST_ENABLE == 0`, pas de query d’occlusion (`GOWA_ZPASS_REAL`
  inexistant ou `R(0x17CC) == 0`) — sauter changerait le compte rendu au titre.
- **Pas d’UI** (liste fermée, prudente) : primitives triangle seulement
  (5, 6/9, 7/10 ; prim 8 immediate-mode, points et lignes exclus),
  `imv_draw == false`, pas de plein écran (scissor couvrant tout le clip =
  composite/copie/passe de présentation), blacklist de programmes mesurés
  dans ce fichier (fp composite `d962a5a2…`, fp copie fullscreen `88f36af8…`,
  fp quad NDC `9db5d20f…`, vp copie `1123da4b…`), aucun atlas glyphe en texture
  (`0x3d3f200` / `0x3dbfc00`, unités 0..15 via `fp->textures`).

Limite assumée : un petit draw opaque trivial de scène **ou** de texte/UI hors
atlas (décals opaques, particules opaques) peut encore passer les gardes. C’est
pourquoi ce levier reste **visuel** (voir « Ce qui doit être prouvé ») : les
gardes réduisent le risque, elles ne prouvent pas l’invisibilité.

## Armement (désactivé par défaut, kill-switch)

- `PS3BASE_SMALLCULL_MAX_VERTS` = seuil (défaut `0`). `PS3BASE_SMALLCULL` est
  l’alias prioritaire (même valeur) : **`PS3BASE_SMALLCULL=0` = kill-switch**
  (désactive immédiatement, chemin historique). Toute valeur non numérique ou
  absente = `0`. Borné `[0,64]`.
- Sur Xbox : sentinelle `LocalState\smallcull` (premier entier, borné `[0,64]`,
  `runtime/src/platform/uwp_entry.cpp`) pose `PS3BASE_SMALLCULL_MAX_VERTS` au
  boot — balayage 0/16/32 **sans rebuild**, un boot par valeur. Absente ou
  illisible = reste `0` (loggé).
- Compteurs (fenêtre 60 `present()`, ligne unique remise à zéro après émission,
  même fenêtre que `renderer per frame`) :

  ```
  smallcull: skipped=N kept=N verts_max=N skipped_us=N kept_us=N thresh=N
  ```

  `skipped_us` = CPU entrée→décision des draws sautés ; `kept_us` = CPU
  entrée→retour des draws gardés **si actif** (compteurs actifs seulement quand
  `seuil > 0` ; désactivé = aucun temps attribué). `verts_max` = plus grand
  `vcount` parmi les sautés de la fenêtre (contrôle `verts_max < thresh`).

## Paquet déposé (flux NAS relu)

- `_candidates/gta/smallcull-0502.dll` : **63 594 496 o**, md5
  **`74bc60a6d4e26822c0b495fe09cd1691`**, `.text` VirtualSize `0x039e2000`.
  Déposé en flux (`smbclient` auth noext, aucun fichier local >50 Mo sur noext) ;
  md5 relu en flux NAS (`smbclient get … /dev/stdout | md5sum`) =
  bac = taille. JSON compagnon `smallcull-0502.json` md5
  `20f39a2a1d5b823022cc0d8d3dff945e` (relu en flux, identique).
- Build-id `smallcull-0502`, `PS3BASE_BUILD_ID=smallcull-0502`.
- Bac neuf `gta-smallcull-0500` (`sbx_p5u4ewg34e`, xlarge, source clonée GitHub
  `origin` public `perf/smallcull` @`7c2fdee3`, code amené par `git push` direct —
  aucun bundle/archive >50 Mo sur noext), recette POSIX témoin (toolchain explicite
  md5 `8374f61c…`, `poll_wait.h` build-local md5 `d213cbd5…`, `out-gta` + wgpu
  repris du bac témoin `gta-timeres-hist-0205` par liens signés Harbor,
  md5 `outgta.tgz 52a00fa9…` / `wgpu.tgz 49529c48…` vérifiés), cible unique
  `ps3base_uwp`, `RelWithDebInfo`, `PS3BASE_EXPORT_GATE=OFF`, `-j8`, strip.

Préflight `dll-preflight.py --profile gta` : **VERDICT: OK** (rc 0, 12 DLL
importées == référence, `KERNEL32=77`, `WINMM=1`, `libwinpthread-1=11`,
`wgpu_native=51`, exports 6/6 dont `ps3base_uwp_main`, delta PE = 0, build-id
`smallcull-0502` lu à l’ancre exacte). Chaînes binaires (bac et NAS relus en flux) :
`smallcull:` ×1 ASCII, `PS3BASE_SMALLCULL` ×4 ASCII + ×1 UTF-16LE,
`PS3BASE_SMALLCULL_MAX_VERTS` ×3 ASCII + ×1 UTF-16LE, `kept_us` ×1 ASCII,
`sessionframes` ×3 ASCII + ×1 UTF-16LE, `GOWA_FRAMES_HIST` ×3 ASCII + ×1 UTF-16LE,
`sessionframes armed` ×2 ASCII, `smallcull-0502` ×1 ASCII.
`xbox-hist-verify.py smb:_candidates/gta/smallcull-0502.dll` (relecture flux NAS) :
**ARMABLE** (sentinelle + `GOWA_FRAMES_HIST` + « sessionframes armed » présents ;
compteur `smallcull:` détecté) → le pré-contrôle binaire `--probe frames-hist`
accepte ce bras B.

## Ce qui doit être prouvé (session ultérieure, hors cette livraison)

Rien n’est prouvé par ce build : c’est un **BUILD only**. La session suivante
doit, dans l’ordre :

1. **Dry-run d’abord**, puis session A/B (`--probe frames-hist`, bras A =
   `frames-hist-2332` md5 `fbb1c43f067fded4ce823aa051a0584a`, 63 591 936 o,
   bras B = `smallcull-0502` ci-dessus) avec **captures t0/t30/t60 obligatoires**
   aux deux manches, sentinelles `sessionframes` + `smallcull` posées avant
   lancement (preuve `sessionframes armed` + ligne `smallcull -> …` dans le log).
2. **Balayage sans rebuild** (un boot par valeur, captures à chaque fois) :
   référence `PS3BASE_SMALLCULL=0` / sentinelle `smallcull=0`, puis **`16`**,
   puis **`32`**. Lecture par fenêtre stable : ligne `smallcull:`
   (`skipped`/`kept`/`verts_max`/`skipped_us`/`kept_us`/`thresh`, avec
   `verts_max < thresh` et `skipped+kept` cohérent avec `g_stats.draws` de la
   même fenêtre) + histogramme (`frames.bin` GFRM1, `gap` p50/p90/p95/p99/max,
   images à 3 vblanks, `p99.9`).
3. **Porte visuelle (rejet immédiat)** : comparer chaque couple de captures
   0 vs 16 et 0 vs 32 avec `xbox-capture-diff.py`
   (`/root/Dev/ps3/xbox-proof/scripts/xbox-capture-diff.py`, seuils documentés :
   `divergent` si magenta ≥ 0,5 %, noir ≥ 90 %, PSNR < 25 dB, RMSE > 20 ou
   > 10 % de pixels différents ; `identique` si RMSE == 0 ; `acceptable` sinon).
   **Toute différence visuelle (`divergent`) = rejet immédiat du levier** à ce
   seuil. `acceptable` (PSNR ≥ 35 dB, RMSE ≤ 8) ne prouve **pas** l’invisibilité :
   seul `identique` (RMSE == 0) la prouve. Tant que seul `acceptable` est obtenu,
   le levier reste une piste visuelle non livrable.
4. **Invisibilité non prouvée à ce jour** : on ignore si les petits draws sont
   hors frustum/dégénérés ou réellement visibles. La mesure de distance qui
   trancherait (`drawgroups-fix`) est toujours en attente : dans
   `DRAWGROUPS-RESULT`, `d_unk` = 100 % et `dus_*` = 0 (invalides) — aucune
   conclusion « petits = lointains/invisibles » n’est disponible. Cette fiche
   ne change pas cette incertitude, elle la borne par les gardes ci-dessus.
5. **Invalidateurs de manche** : `sessionframes armed` absent, `frames.bin`
   absent ou `hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, fenêtre
   effective divergente > 10 %, build-id mismatch, ligne `smallcull:` absente
   ou `thresh` ≠ valeur de sentinelle, `verts_max ≥ thresh` (seuil non respecté),
   `DEVICE LOST`/crash (restaurer `c36ba73b` avant relance). Kill-switch :
   `PS3BASE_SMALLCULL=0` (chemin historique octet pour octet).

### Commande de session (dry-run d’abord, aucun run ici)

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-fair-ab-session.sh (arbre de travail)
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a \
A_SIZE=63591936 \
EXPECT_A_ID=frames-hist-2332 \
B_MD5=74bc60a6d4e26822c0b495fe09cd1691 \
B_SIZE=63594496 \
EXPECT_B_ID=smallcull-0502 BUDGET=480 \
  scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/smallcull-0502.dll'
```

Même commande avec `--dry-run` d’abord (pré-contrôles seuls), puis sans.
Sentinelles à poser **avant lancement** : `sessionframes` (hist, manche bras B)
+ `smallcull` (`0` = référence, puis `16`, puis `32`, un boot par valeur — le
balayage du seuil se fait par boots successifs, `--probe frames-hist` ouvre
l’hist). Captures t0/t30/t60 à chaque manche, puis :

```sh
python3 /root/Dev/ps3/xbox-proof/scripts/xbox-capture-diff.py \
  --a <session-A> --b <session-B> --out capture-diff.md
```

(toute paire `divergent` ⇒ rejet immédiat ; voir porte visuelle ci-dessus).

## Périmètre

**Usage réel hors périmètre sans accord de Maxime.** Ce build ne livre aucun
culling actif par défaut : il fournit l’instrument (filtre borné + compteurs +
histogramme) pour juger, en session ultérieure, si des draws `< seuil` peuvent
être retirés sans écart visuel. Aucune activation par défaut, aucun run ici —
toute utilisation au-delà de la mesure 0/16/32 avec captures requiert l’accord
explicite de Maxime. Restauration `c36ba73b` après chaque manche prouvée par
md5 en flux (exit 3 = restauration non prouvée ⇒ arrêt).

**Rendu identique par construction quand désactivé** : seuil `0` = branche
unique après `vcount`, aucun compteur, hooks histogramme no-op désarmés
(1 branche/hook, 0 `now_ns()`, 0 ligne/fichier/allocation). Quand armé, le
levier est **visuel par nature** (des draws disparaissent) : il ne doit jamais
être présenté comme image-identique sans preuve `identique` ci-dessus.
