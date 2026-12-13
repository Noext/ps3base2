# Variante sonde — framebudget-wtex (`perf/framebudget-wtex`)

Base `ce2ed447` (`perf/framebudget`, sonde livrée `framebudget-0014`).
**Sonde mesure seule : aucun levier, aucun changement de comportement ni
de rendu. Aucun run.**

Motivation (priorité n°2 superviseur, uploads de textures en marche) :
`wtex` n'était visible qu'en agrégé (`appels/trame` sur fenêtre 5000 draws,
granularité inconnue dans le temps). Il faut le **par image**, avec les
octets, corrélable **immédiatement** avec `total_ms` de la même frame.

## Ligne par frame (étendue)

Émise inchangée en sortie de `wgpu::present_frame()`, champs existants
conservés dans le même ordre, nouveaux champs **en fin de ligne** :

```
framebudget: f=… draws=… draw_ms=… top1_ms=… top5_ms=… submit_ms=… wait_ms=… vb=… total_ms=… wtex=… wbytes=… texcrea=… evict=…
```

| champ | unité | sens |
|---|---|---|
| `wtex` | appels | delta par frame du compteur existant `c_wtex` (appels `wgpuQueueWriteTexture`, émis en tête de `present_frame` pour l'intervalle present→present courant) |
| `wbytes` | octets | somme des octets passés à `wgpuQueueWriteTexture` dans l'intervalle (nouveau compteur `c_wtex_bytes`, incrémenté aux 4 sites d'émission avec le nombre d'octets exact du site) |
| `texcrea` | créations | delta par frame du compteur existant `c_texcrea` (`wgpuDeviceCreateTexture` du chemin cache `upload_texture`, 1 par texture nouvellement créée) |
| `evict` | évictions | textures évincées du cache borné de `upload_texture` dans l'intervalle (nouveau compteur `c_tex_evicted`, incrémenté dans les 2 boucles d'éviction avant `cache.erase`) |

`wtex`/`wbytes`/`texcrea`/`evict` partagent exactement le même intervalle
present→present que `total_ms`/`draw_ms` : la corrélation est lisible sur
la ligne même, sans jointure temporelle.

Précisions de périmètre (vérifiées au code, pas supposées) :

- Les 4 sites `wgpuQueueWriteTexture` du backend sont instrumentés :
  dummy magenta (4 o, une fois), fallback blanc (4 o, une fois),
  texture de jeu par niveau mip (`bytes = lw*lh*4` RGBA8), overlay FPS
  (`sizeof img`, une fois). Aucun autre site dans le fichier.
- `c_texcrea` n'est incrémenté qu'au site cache (`upload_texture`) ; les
  créations hors cache (color target, dummy, FPS) ne sont pas comptées —
  c'est le comportement historique du compteur, conservé.
- `evict` ne compte que les évictions du cache texture borné
  (`upload_texture`). Les évictions de bind groups (`bind_cache_evict`,
  `g_bg_evicted_total`) ne sont **pas** incluses : ce sont deux caches
  distincts et le champ vise le coût de ré-upload texture.

## Résumé par fenêtre de 60 frames (étendu)

```
framebudget-win: frames=60 over265=… over334=… over50=… over265_part draw=…% wait=…% submit=…% (moyennes sur les frames >26,5 ms) wtex=… wbytes=… texcrea=… evict=… over_wtex=… over_wbytes=… over_texcrea=… over_evict=…
```

- `wtex/wbytes/texcrea/evict` : totaux de la fenêtre (sommes des deltas
  par frame).
- `over_wtex/over_wbytes/over_texcrea/over_evict` : mêmes sommes
  restreintes aux seules frames `>26,5 ms` de la fenêtre — lecture
  immédiate : « sur les frames en dépassement, combien d'uploads, et
  combien d'octets ».

## Implémentation (1 fichier source)

`runtime/src/gpu/wgpu_backend.cpp` seul :

- 2 atomiques neufs `c_wtex_bytes`, `c_tex_evicted` (relaxed, même orgue
  que `c_wtex`).
- `c_wtex_bytes.fetch_add(<octets du site>)` aux 4 sites d'émission,
  juste avant l'appel (même discipline que le compteur existant :
  compter avant de regrouper).
- `c_tex_evicted.fetch_add(1)` dans les 2 boucles d'éviction du cache,
  avant `cache.erase(e)`.
- `FrameBudgetPresentGuard` : 4 lectures atomiques par frame
  (`c_wtex`, `c_wtex_bytes`, `c_texcrea`, `c_tex_evicted`), deltas bornés
  ≥ 0 contre les valeurs du present précédent (init au premier present,
  comme `vb`), cumuls fenêtre + cumuls over265, remise à zéro à chaque
  fenêtre de 60.
- Aucune autre modification : `draw_ms/top1/top5/submit_ms/wait_ms/vb/
  total_ms`, le résumé de fenêtre existant et le kill-switch
  `PS3BASE_FRAMEBUDGET=0` sont inchangés.

## Commande d'analyse (session)

Depuis `session/ps3base.log`, image par image :

```bash
python3 tools/framebudget_report.py <session/ps3base.log>
python3 tools/framebudget_report.py <session/ps3base.log> --json
```

Ce que l'extracteur calcule :

1. **Corrélation globale** (imprimée et dans `--json` sous `correlation`) :
   coefficients de Pearson `r(total_ms, wtex)` et `r(total_ms, wbytes)`
   sur toutes les frames lues, moyennes correspondantes, et `f` de la
   frame au `wbytes` maximal.
2. **Contrôles de cohérence** : `draw+submit+wait == total` (arrondis),
   `top1 <= top5 <= draw`, et somme des deltas par ligne == totaux du
   résumé de fenêtre (totaux et sous-totaux `over_*`), fenêtre par fenêtre.
3. **Lecture directe par frame** : pour chaque frame `>26,5 ms`, la ligne
   imprimée porte `wtex/wbytes/texcrea/evict` sur la même ligne que
   `total_ms`/`draw_ms`/`wait_ms` — trancher entre « spike upload »
   (`wtex`/`wbytes` élevés, `texcrea>0`, `evict` éventuel) et les autres
   régimes déjà distingués par `framebudget` (draw / top1 / wait / submit).

Lecture fenêtre sans parser les lignes : `over_wbytes / over265` = octets
moyens uploadés par frame en dépassement ; à comparer à `wbytes / 60`.

## Coût de la sonde

- **Nouveau coût propre à wtex** : 1 `fetch_add` atomique relaxed par
  appel `wgpuQueueWriteTexture` (site déjà instrumenté par `c_wtex` dans
  la base — on ajoute un incrément au même endroit) + 1 `fetch_add` par
  éviction de texture (rare, borné par le budget cache) + 4 lectures
  atomiques et ~8 additions par frame dans le garde présent. Ordre de
  grandeur : négligeable devant le coût d'un upload (copie/staging D3D12
  paravirtualisé) ; aucun `steady_clock` ajouté.
- Le coût framebudget existant est inchangé : 2 lectures `steady_clock`
  par draw (réutilisées de slowdraw), 1 `LOG_INFO` par frame.
- **Kill-switch identique** : `PS3BASE_FRAMEBUDGET=0` désactive les
  lectures d'horloge ; les `fetch_add` wtex restent présents mais ne sont
  lus nulle part (même régime que `c_wtex` historique sans
  `PS3BASE_CALL_COUNTERS`). Aucun effet GPU : ni l'ordre ni le contenu
  des appels wgpu ne changent.

## Champs à extraire (session)

Depuis `session/ps3base.log`, lignes `framebudget:` / `framebudget-win:` :

| champ | extraction |
|---|---|
| `f`, `draws`, `draw_ms`, `top1_ms`, `top5_ms`, `submit_ms`, `wait_ms`, `vb`, `total_ms` | `framebudget: f=…` (inchangés) |
| `wtex`, `wbytes`, `texcrea`, `evict` | `framebudget: … total_ms=… wtex=…` (nouveaux, fin de ligne) |
| `over265`, `over334`, `over50`, parts draw/wait/submit | `framebudget-win:` (inchangés) |
| `wtex`, `wbytes`, `texcrea`, `evict` (totaux fenêtre) | `framebudget-win: … wtex=…` |
| `over_wtex`, `over_wbytes`, `over_texcrea`, `over_evict` | `framebudget-win: … over_wtex=…` |

Extracteur : `tools/framebudget_report.py <session/ps3base.log>`
(ou `--json`). Ancien format (sans les 4 champs) : refusé par la regex —
les logs `framebudget-0014` doivent être relus avec l'ancien extracteur
(branche `perf/framebudget`, commit `ce2ed447`).

## Attendu / risque

Attendu en session : pour chaque frame `>26,5 ms`, dire si les uploads
texture l'expliquent (`wtex`/`wbytes` élevés sur la ligne, `texcrea>0`
témoignant de misses cache, `evict>0` de churn du budget), ou si le spike
est ailleurs (draw/wait/submit déjà isolés par `framebudget`). Le résumé
de fenêtre donne la part des uploads dans les frames en dépassement sans
parser les lignes.

Risque : uniquement le coût d'incrément ci-dessus ; aucun risque de
rendu. Contrôle : `PS3BASE_FRAMEBUDGET=0` = comportement de la sonde
`framebudget-0014` (compteurs non lus).

## Build / dépôt

Artefact livré : `_candidates/gta/framebudget-wtex-0054.dll`
(64 441 856 o, md5 `619da73a6dc326c4e2afa074d8fabd3d` relu en flux
NAS = bac) + `.json` compagnon (2 556 o, md5 relu conforme).
Branche `perf/framebudget-wtex`, commit `bd0270ba` sur `ce2ed447`
(3 fichiers : 1 source, cette fiche, extracteur).

Écart documenté : la création d'un bac **neuf** a été refusée par
Harbor (limite 40/40 bacs). Le build a donc tourné dans le bac témoin
`gta-framebudget-0014` (`sbx_lfteufyi2m`, xlarge) avec **clone GitHub
neuf** (`perf/framebudget-wtex` = `bd0270ba`) et **répertoire build
neuf** (`build-wtex`, aucun cache incrémental repris), recette
identique à `framebudget-0014` : `toolchain-posix.cmake` explicite
(md5 `8374f61c…`, copie du témoin — le clone GitHub ne le contient
pas), `poll_wait.h` build-local (md5 `d213cbd5…`), `out-gta` + wgpu
repris des inputs du témoin (md5 des deux fichiers de recette
vérifiés après copie), `PS3BASE_BUILD_UWP_DLL=ON`,
`PS3BASE_EXPORT_GATE=OFF`, cible `ps3base_uwp` `-j8`,
`PS3BASE_BUILD_ID=framebudget-wtex-0054`, `strip --strip-all`.

Taille / `.text` vs `framebudget-0014` (64 438 272 o) :
64 441 856 o (**+3 584 o**) ; `.text` raw 61 536 256 vs 61 533 184
(**+3 072 o**). Conforme à « ≈ 0014 ».

Préflight `--profile gta` (`dll-preflight.py` du bac) :
**VERDICT OK** (delta PE=0, `ps3base_uwp_main` exporté, 6/6 exports,
12 DLL importées == référence, `libwinpthread-1.dll` présente,
**KERNEL32=77**, wgpu 51, modèle posix, build-id `framebudget-wtex-0054`
lu à l'ancre exacte). Dépôt NAS par `smbclient` **dans le bac** vers
`_candidates/gta/`, md5 relu en flux (`get … /dev/stdout | md5sum`).

Aucun run, aucune console.
