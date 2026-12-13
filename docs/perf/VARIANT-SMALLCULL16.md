# VARIANT-SMALLCULL16 — seuil fixe 16 vertices, levier VISUEL OFF par défaut (BUILD only, aucun run)

Branche `perf/smallcull16` depuis `76ae9448` (= `c36ba73b`) : reprise de
`perf/smallcull` (`92c65db7` + `7c2fdee3`) puis commits `d49454ef`
(seuil figé 16, sentinelle présence, compteurs `tested/skipped/skipped_us/
threshold/draws`), `bf8f955e` (armement strict : seule la valeur
numérique exactement 16 arme) et `670ca7e6` (jeton ASCII `smallcull_on`
pour la preuve binaire), dans le bac neuf `gta-smallcull16-0712`.
**Aucun run, aucune console dans cette livraison.**

> **Jamais présentable comme image identique.** Ce levier retire des draws
> réellement émis : à 16 vertices il supprime des pixels (voir « Ce qui
> disparaît »). Toute utilisation réelle (activation par défaut, jeu
> livrable) est **hors périmètre sans l'accord explicite de Maxime**. Le
> seul usage autorisé ici est la mesure bornée décrite ci-dessous, dont le
> verdict attendu est `divergent` — et c'est le but : quantifier l'écart,
> pas le nier.

## Pourquoi ce build

`smallcull-0502` existe (seuil de vertices paramétrable 0..64, désactivé
par défaut) mais n'est pas bâtie pour un test visuel propre : son seuil se
règle par sentinelle **valeur** `LocalState\smallcull` (entier relu au
boot), ce qui laisse ouvertes les confusions « sentinelle oubliée à 32 »,
« seuil 0 lu comme OFF » et « env `PS3BASE_SMALLCULL=32` posé par ailleurs ».
Ce build (`smallcull16-0745`) supprime cette surface : le seuil est **figé à 16** dans
le code (seule la valeur env numériquement égale à 16 arme ; toute autre —
0, 32, absent, non-numérique — est OFF strict), l'armement est une
**présence** (même patron que `frustumcull_on`), et le défaut est **OFF
strict** (aucune ligne de compteur, chemin historique octet pour octet).

Si `frustumcull` ne donne pas assez, c'est **le seul levier qui peut encore
combler l'écart** — au prix d'un écart visuel à assumer par Maxime. Il faut
donc l'avoir prête, à seuil 16 (le plus prudent), avec un kill-switch et une
preuve visuelle bornée. Ce build est cette préparation ; il ne livre aucun
culling actif par défaut.

## Mécanisme (seuil fixe 16, OFF strict par défaut)

Fichier concerné : `runtime/src/gpu/rsx_renderer.cpp`, `draw()`, juste après
`vcount`/`scissor`, **avant** binds textures, décodage sommets et upload
d'uniformes — le gain est le draw évité entier (pipeline + record + mirror),
pas seulement le submit.

- **Seuil** : `vcount < 16` strict (`vcount = vmax - vmin + 1`, déjà calculé).
  Seuil 16 saute 1..15 sommets et garde 16. Aucune autre valeur n'est
  possible : `smallcull_max_verts()` retourne 16 **uniquement** si
  `PS3BASE_SMALLCULL` vaut numériquement 16 (`strtoul` + reste de chaîne
  vide) ; 0, 32, absent ou non-numérique retournent 0 (OFF strict, jamais
  32/64).
- **Armement, deux voies seulement** :
  1. **Sentinelle présence** `LocalState\smallcull_on` (fichier vide ou tout
     contenu) : `runtime/src/platform/uwp_entry.cpp` la lit au boot (même
     patron `CreateFileW` que `sessionframes`/`frustumcull_on`), pose
     `PS3BASE_SMALLCULL=16` (`SetEnvironmentVariableW` + `_putenv_s`) avant
     `ps3base_main`, et journalise à chaque boot :
     ```
     smallcull: sentinel=found|absent env=<valeur lue|absent> mode=ON|OFF legacy=<ancienne valeur smallcull|absent>
     ```
  2. **Env** `PS3BASE_SMALLCULL=16` (valeur numériquement 16 lue une fois,
     cache `static` au premier draw, comme `frustumcull` ; la même règle
     exacte-16 s'applique à la ligne de boot `mode=ON`).
- **Kill-switch** : retirer `LocalState\smallcull_on` **et** ne pas poser
  `PS3BASE_SMALLCULL=16`. Toute autre valeur (0, 32, absent, non-numérique)
  = **OFF strict** : `threshold=0`, aucun compteur, branche unique après
  `vcount`, chemin historique octet pour octet.
- **Legacy désarmé** : l'ancienne sentinelle valeur `LocalState\smallcull`
  (premier entier, `perf/smallcull`) **n'arme plus rien** dans ce build. Elle
  est lue à titre diagnostique seulement (champ `legacy=` de la ligne de
  boot) pour qu'un opérateur qui l'a laissée ne croie pas le levier armé.
  `PS3BASE_SMALLCULL_MAX_VERTS` n'existe plus comme source de seuil.

### Garde-fous (TOUTES requises, sinon draw gardé — inchangés depuis `perf/smallcull`)

Implémentés dans `smallcull_safety_ok()` (`runtime/src/gpu/rsx_renderer.cpp`) :

- **Cible principale uniquement** : `colors.size() == 1 && colors[0]->main`
  (exclut surfaces locales/offscreen shadow, réflexion, post-process,
  depth-only et MRT).
- **Pas de prepass** : masque couleur plein `color_write_mask(0) == 0xF`.
- **Blend trivial opaque** : `BLEND_ENABLE == 0`, masque MRT blend nul
  (`BLEND_ENABLE_MRT & 0xE == 0`), pas de logic-op.
- **Pas d'alpha-test / stencil / query** : `ALPHA_TEST_ENABLE == 0`,
  `STENCIL_TEST_ENABLE == 0`, pas de query d'occlusion (`GOWA_ZPASS_REAL`
  inexistant ou `R(0x17CC) == 0`).
- **Triangles seuls** : primitives 5 (list), 6/9 (strip), 7/10 (fan) ;
  points, lignes et quads prim 8 immediate-mode exclus, `imv_draw == false`.
- **Pas d'UI** : pas de plein écran (scissor couvrant tout le clip =
  composite/copie), blacklist de programmes mesurés (fp composite
  `d962a5a2…`, fp copie fullscreen `88f36af8…`, fp quad NDC `9db5d20f…`,
  vp copie `1123da4b…`), aucun atlas glyphe en texture (`0x3d3f200` /
  `0x3dbfc00`, unités 0..15).

Limite assumée (inchangée) : un petit draw opaque trivial de scène **ou** de
texte/UI hors atlas (décals opaques, particules opaques) peut encore passer
les gardes. C'est pourquoi ce levier reste **visuel** : les gardes réduisent
le risque, elles ne prouvent pas l'invisibilité — et à seuil 16, l'écart est
**attendu**, pas un accident (voir ci-dessous).

### Compteurs (fenêtre 60 `present()`, ligne unique, seulement quand armé)

Quand le levier est armé, une ligne par fenêtre de 60 presents, remise à
zéro après émission (même fenêtre que `renderer per frame`) :

```
smallcull: tested=… skipped=… skipped_us=… threshold=… draws=…
```

- `tested` = draws sous le seuil ayant passé toutes les gardes, évaluables
  au point de décision (après `vcount`/scissor) — à ce point `tested ==
  skipped` quand armé (une garde qui échoue retombe en `kept`, pas `tested`).
- `skipped` = draws effectivement sautés (`vcount < threshold` strict).
- `skipped_us` = CPU entrée→décision des sautés (tfoot `ticks()` convertis).
- `threshold` = seuil fixe lu à l'armement (16 quand armé, 0 sinon ; à
  l'arrêt, aucune ligne n'est émise).
- `draws` = total `g_stats.draws` écoulé dans la fenêtre (snapshot au dump
  moins snapshot précédent) : **vérifie que le nombre de draws baisse** quand
  `skipped > 0` (`draws + skipped` cohérent avec le total historique de la
  fenêtre). `verts_max` (plus grand `vcount` parmi les sautés) reste gardé en
  interne avec `kept`/`kept_us` ; un `verts_max >= threshold` déclenche un
  `LOG_WARN` (seuil non respecté = manche invalide).

OFF strict (sentinelle absente et env ≠ 16) : **zéro ligne**
`smallcull:`, aucun compteur incrémenté — c'est la signature du kill-switch.

## Ce qui disparaît à l'écran (à seuil 16, quand armé)

Le filtre retire tout draw opaque trivial de scène vérifiant `vcount ≤ 15`
et toutes les gardes. À l'écran, **ce qui disparaît** :

- **débris** et petits props opaques (1..15 sommets : un grand triangle de
  3 sommets peut disparaître — `vcount` est une heuristique, pas une taille
  écran) ;
- **petits props** et mobilier fin lointain ;
- **particules opaques** (les particules blendées sont protégées par la
  garde blend opaque) ;
- **géométrie fine lointaine** (détails de scène sous 16 sommets).

Herbe/particules **blendées** : protégées. Risque résiduel : décals opaques,
texte hors atlas. **Jamais présentable comme image identique** : l'écart est
structurel, pas un bug de mesure.

## Gain attendu (modèle, drawgroups — pas une mesure de ce build)

Base `drawgroups-0152` : 512 draws/img, 14,608 ms/img de draw CPU ; `<64`
sommets = 59,6 % des draws, 50,3 % du temps, **7,345 ms/img** (≈24 µs/petit
draw). Fiche : v1 (<16) ≈19 %, v2 (16–63) ≈36 %.

| Seuil | Retirés (plafond) | @1000 draws/img | `skipped_us`/60 | Gain @512 draws/img | `% ≥3 vb` @1000 (33 % →) |
|---|---|---:|---:|---:|---|
| **16 (1–15)** | v1 ≈19–21 % | ≈205 | ≈152 000 µs | **≈2,5 ms/img** | **≈2 %** (modèle) |

- **≈19–21 % des draws** retirés (v1), soit ≈205 draws/img à 1000 draws/img.
- **≈2,5 ms/img** à 512 draws/img (`skipped_us` jusqu'à décision ; net =
  Δ draw `frames.bin` ≤ plafond, selon les gardes).
- **`% ≥3 vb` −25 à −31 pts @1000 par le modèle** : linéaire `LOAD-ADJUSTED`
  (0,153 pt/draw), borné à 0 ; 33 % → ≈2 % à seuil 16 (modèle, pas mesure).

C'est le levier le plus rentable en points/ms mais **le seul qui change
l'image**. Le plafond <64 sommets (7,345 ms/img) reste hors de portée à
seuil 16 : on ne prend que v1.

## Patch histogramme portable

Inclus dans cet arbre depuis `92c65db7` : `docs/perf/hist-portable.patch`
(7 patchs depuis `76ae9448`, `git apply --check` OK sur la base nue,
vérifié dans cette livraison). Il fournit la sonde `sessionframes`
(`LocalState\sessionframes` → `session/frames.bin` GFRM1 +
`session/frametimeline.csv` + summary, gangs `gap` p50/p90/p95/p99/max,
images à 3 vblanks, `p99.9`). Mesure seule : sans sentinelle, hooks no-op
(1 branche). Le pré-contrôle binaire `--probe frames-hist` l'exige
(`GOWA_FRAMES_HIST` + « sessionframes armed » présents dans la DLL).

## Artefact déposé (flux NAS relu)

- `_candidates/gta/smallcull16-0745.dll` : **63 595 008 o**, md5
  **`8c24f8ad3769e60a031ab01fddb2d865`**, `.text` VirtualSize `0x039e2200`.
  Déposé en flux (`smbclient` auth noext, aucun fichier local >50 Mo sur
  noext) ; md5 relu en flux NAS (`smbclient get … /dev/stdout | md5sum`) =
  bac = taille. JSON compagnon `smallcull16-0745.json` md5
  `36e17573e8a4b55ddffe96387a52f4fb` (relu en flux, identique).
- Build-id `smallcull16-0745`, `PS3BASE_BUILD_ID=smallcull16-0745`.
- Bac neuf `gta-smallcull16-0712` (`sbx_7lkwuo5tg7`, xlarge, source clonée
  GitHub `origin` public `perf/smallcull16` @`670ca7e6`, code amené par
  `git push` direct — aucun bundle/archive >50 Mo sur noext), recette
  POSIX témoin (toolchain explicite md5 `8374f61c…`, `poll_wait.h`
  build-local md5 `ba29e8f3…` dans ce bac — fichier absent de l'arbre,
  recréé pour le link —, `out-gta` + wgpu repris du bac témoin
  `gta-smallcull-0500` par liens signés Harbor, md5 `outgta.tgz 52a00fa9…`
  / `wgpu.tgz 49529c48…` vérifiés), cible unique `ps3base_uwp`,
  `RelWithDebInfo`, `PS3BASE_EXPORT_GATE=OFF`, `-j8`, strip.

Préflight `dll-preflight.py --profile gta` : **VERDICT: OK** (rc 0, 12 DLL
importées == référence, `KERNEL32=77`, `WINMM=1`, `libwinpthread-1=11`,
`wgpu_native=51`, exports 6/6 dont `ps3base_uwp_main`, delta PE = 0,
build-id `smallcull16-0745` lu à l'ancre exacte). Chaînes binaires (bac et
NAS relus en flux) : `smallcull_on` ×1 ASCII + ×1 UTF-16LE,
`PS3BASE_SMALLCULL` ×3 ASCII + ×1 UTF-16LE, `smallcull:` ×3 ASCII,
`tested=` ×1, `skipped_us=` ×1, `threshold=` ×2, `draws=` ×1, `sentinel=` ×1,
`sessionframes` ×3 ASCII + ×1 UTF-16LE, `GOWA_FRAMES_HIST` ×3 ASCII +
×1 UTF-16LE, `sessionframes armed` ×2 ASCII, `BLES02219` ×1 ASCII,
`smallcull16-0745` ×1 ASCII, `verts_max=%u >= threshold=%u` ×1 ASCII.

Pré-contrôle binaire NAS : `xbox-hist-verify.py
smb:_candidates/gta/smallcull16-0745.dll --counters
smallcull:,smallcull_on,PS3BASE_SMALLCULL` → **ARMABLE** (rc 0 ; sentinelle
+ `GOWA_FRAMES_HIST` + « sessionframes armed » présents, compteurs
`smallcull:` / `smallcull_on` / `PS3BASE_SMALLCULL` détectés).

## Protocole de test visuel borné (session ultérieure, hors cette livraison)

**Aucun run ici.** Ce build ne prouve rien sur l'image : il prépare
l'instrument. La session suivante doit être **bornée** ainsi — une session,
mêmes DLL/seed/trajet, 0 puis 16, ≥200 captures/boot :

1. **Dry-run d'abord** (`--dry-run`, aucun contact), puis la campagne pixel
   deux manches sur **la même DLL** (`smallcull16-0745`), bras OFF =
   sentinelle `smallcull_on` **absente** (et aucun env =16), bras ON =
   sentinelle `smallcull_on` **présente** (fichier déposé, relu). Seule la
   sentinelle change entre boots ; aucun redéploiement, même seed, même
   vpad/trajet, mêmes intervalles.
2. **Captures** : ≥200 captures/boot (défaut campagne : 200 × 0,2 s = 40 s
   de marche), nommées `img-0001.png … img-0200.png` par manche, appariées
   par nom. Nav jusqu'au monde avant la marche (draws/flips seuils de la
   campagne).
3. **Preuves d'armement (avant toute capture)** : ligne de boot
   `smallcull: sentinel=found env=16 mode=ON` (ON) / `sentinel=absent …
   mode=OFF` (OFF) relue dans le log du boot ; en ON, ligne compteurs
   `smallcull: tested=… skipped=… skipped_us=… threshold=16 draws=…` avec
   `skipped>0`, `skipped_us>0`, `threshold=16`, `draws` en baisse vs OFF, et
   `verts_max < 16` (pas de `LOG_WARN` seuil). Ligne absente ou mismatch =
   manche **invalide** (code 4), jamais une preuve — une manche ON
   silencieusement OFF serait une fausse identité.
4. **Preuve visuelle** : `xbox-pixel-proof.py --pairs <ON> <OFF> --min 200`
   (égalité stricte, zéro tolérance). **Elle doit dire `divergent`** — c'est
   le but : à seuil 16, des pixels disparaissent par construction, et le
   verdict divergent quantifie l'écart. `preuve OK` (0 pixel différent sur
   200 paires) serait suspect (manche ON non armée ou scène non
   deterministe) et doit déclencher un contrôle d'armement, pas une
   célébration. `preuve insuffisante` (<200 paires) = ne rien conclure.
   Quelle que soit la taille de l'écart, l'usage réel reste **hors
   périmètre sans l'accord explicite de Maxime** : `divergent` = rejet
   immédiat comme image identique, et présentation à Maxime avec les
   planches ci-dessous pour décider en connaissance de cause.
5. **Planches côte à côte pour Maxime** : produire, à partir des paires
   appariées (`img-XXXX.png` ON vs OFF), des planches side-by-side
   (ON à gauche, OFF à droite, même cadrage) + cartes de différence
   (`xbox-capture-diff.py` : seuils documentés, `divergent` si magenta
   ≥ 0,5 %, noir ≥ 90 %, PSNR < 25 dB, RMSE > 20 ou > 10 % de pixels
   différents ; `identique` si RMSE == 0). Ces planches sont le livrable
   de décision : Maxime voit exactement ce qui disparaît (débris, petits
   props, particules opaques, géométrie fine lointaine) avant tout accord.
6. **Histogramme** : avec `sessionframes` armé aux deux manches,
   `frames.bin` GFRM1 (`gap` p50/p90/p95/p99/max, images à 3 vblanks,
   `p99.9`) + `skipped_us/60` comme preuve d'action et de gain. Invalidateurs
   de manche : `sessionframes armed` absent, `frames.bin` absent ou
   `hist_source=log-averaged`, `hist_total` ≠ flips fenêtre, build-id
   mismatch, ligne `smallcull:` absente en ON ou `threshold ≠ 16`,
   `DEVICE LOST`/crash (restaurer `c36ba73b` avant relance). Restauration
   `c36ba73b` après chaque manche, prouvée par md5 en flux (exit 3 =
   restauration non prouvée ⇒ arrêt).

### Commande de campagne (dry-run d'abord, aucun run ici)

Adaptation requise **avant lancement** (sur l'arbre de travail
`ps3base2`, pas ici) : `xbox-pixel-campaign.sh` connaît déjà le levier
`smallcull` en mode **valeur** (`LocalState\smallcull` = 0/16/32, ligne
`LocalState smallcull -> PS3BASE_SMALLCULL_MAX_VERTS=…`). Cette DLL lit la
sentinelle **présence** `smallcull_on` et journalise
`smallcull: sentinel=… mode=ON|OFF` : la manche doit donc utiliser
`--sentinel smallcull_on --mode presence` (fichier déposé pour ON, supprimé
pour OFF), jamais l'env `PS3BASE_SMALLCULL` seul (la console packagée ne le
reçoit pas) et jamais l'ancienne sentinelle valeur. Sans cette adaptation,
la manche ON resterait OFF en silence — le journal `mode=ON` est le
garde-fou : absent ⇒ manche invalide, pas une preuve.

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-pixel-campaign.sh (arbre de travail)
CAND_MD5=8c24f8ad3769e60a031ab01fddb2d865 CAND_SIZE=63595008 \
FAIR_VPAD_FILE=<vpad marche> \
  scripts/xbox-pixel-campaign.sh --levier smallcull \
  --sentinel smallcull_on --mode presence --val-on 16 \
  'smb:_candidates/gta/smallcull16-0745.dll'
# puis, ou inclus : xbox-pixel-proof.py --pairs <ON> <OFF> --min 200
# attendu : divergent (c'est le but) ; planches côte à côte ON vs OFF pour Maxime.
```

Même commande avec `--dry-run` d'abord (pré-contrôles seuls), puis sans.
Kill-switch à tout moment : retirer `LocalState\smallcull_on` (et ne pas
poser `PS3BASE_SMALLCULL=16`) — OFF strict, chemin historique.

## Périmètre

**Usage réel hors périmètre sans accord explicite de Maxime.** Ce build ne
livre aucun culling actif par défaut : il fournit l'instrument (seuil fixe
16 + présence + compteurs + histogramme) pour juger, en session ultérieure
bornée, ce que le seuil 16 retire réellement à l'écran. **Jamais
présentable comme image identique** : l'écart visuel est l'objet même de la
mesure, et toute activation au-delà du test 0 vs 16 avec planches requiert
l'accord explicite de Maxime. Restauration `c36ba73b` après chaque manche
prouvée par md5 en flux.

**Rendu identique par construction quand désactivé** : sans sentinelle
présence et sans env =16, `threshold=0`, branche unique après `vcount`,
aucun compteur, aucune ligne — chemin historique octet pour octet. Quand
armé, le levier est **visuel par nature** (des draws disparaissent) : il ne
doit jamais être présenté comme image-identique.
