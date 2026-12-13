# VARIANT-FRUSTUMCULL-GUARDS — gardes viewport/flot/MV/topologie + `skipped_state` granulaire (build only, aucun run)

Branche `perf/frustumcull-guards` depuis `perf/frustumcull-sentinel` (`46f174f2`,
audit `FRUSTUM-GUARDS-AUDIT.md`). Correctifs des deux gardes critiques de
l’audit + gardes motion-vectors et primitives non-triangles + granularité
des compteurs. Build bac neuf POSIX + strip, `PS3BASE_BUILD_ID=frustumcull-guards-0723`.

## Interdiction

**Ne jamais lancer l’ancienne `-0555`** (`frustumcull-sentinel-0555.dll`,
md5 `2833144e6ba611cd5991b4d891470203`) : elle ne lit jamais le viewport et
accepte les VP à flot comme inconditionnels — un draw visible peut
disparaître (échelle négative/partielle/décentrée, écriture o[0] en branche).
La preuve pixel 200 paires ne se fait que sur ce build `-guards`.

## Ce qui a été corrigé

1. **Viewport** (`fcull_state_ok()`, `rsx_renderer.cpp`) : garde exacte de
   l’audit avant le retour OK — `sx,sy,sz > 0`, couverture complète
   `[ox-sx, sx+ox] ⊇ [0,clip_w]`, `[oy-sy, sy+oy] ⊇ [0,clip_h]`,
   `oz-sz <= 0 && sz+oz >= 1` (Z dans `[0,1]`). Lecture via
   `RF(0x0A30/34/38)` et `RF(0x0A20/24/28)` — seuls les registres que le
   shader consomme (`vp_scale`/`vp_offset` dans `vp_decompiler.cpp`).
2. **VP à flot** (`finish_pos()`, `vp_decompiler.cpp:240`) :
   `if (has_flow_) pos_bad_ = true;` en première ligne — une écriture o[0]
   en branche/boucle dont la lane resterait à `(0,0,0,1)` invalidationne la
   provenance (`pos_slot=-1`), jamais de cull. `finish_pos()` est appelé
   après l’émission complète : le GLSL émis est inchangé (OFF strict).
3. **Motion vectors** : `mv::enabled()` (env `GOWA_MV_DEBUG` ou DLSS-G/NR
   actif) rejette le cull — la passe vélocité n’est pas court-circuitée.
4. **Primitives non-triangles** : `topology_class(topo) != 2` (points/lignes)
   rejette le cull avant le test VP.

## `skipped_state` granulaire

`fcull_state_ok()` retourne un code `0..10` (`FCULL_OK`, puis par garde :
zpass, queries, zcull, clip, bounds, target, mask, viewport, mv, topo).
`FrustumCull` gagne `why[11]` (une case par code rejetant) et `vpwhy[3]`
(sous-cas de `vp_nonaffine` : 0 slot hors plage, 1 slot sans données,
2 stride ≠ 16). `fcull_dump_and_reset()` journalise :

```
frustumcull: tested=.. skipped=.. skipped_state=.. vp_nonaffine=.. us=.. planes=x+:.. x-:.. y+:.. y-:.. z+:.. z-:.. why=zpass:.. queries:.. zcull:.. clip:.. bounds:.. target:.. mask:.. viewport:.. mv:.. topo:.. vpwhy=range:.. nodata:.. stride:..
```

On sait désormais *pourquoi* un draw n’est pas culé (garde bloquante
dominante lisible dans `why`, sous-cas VP dans `vpwhy`).

## OFF strictement historique inchangé

Sans `PS3BASE_FRUSTUMCULL=1` et sans sentinelle `frustumcull_on` :
`fcull_enabled()` faux ⇒ branche prédite seule dans `draw()`, aucun compteur,
aucune lecture d’état ; `vp_decompiler` n’émet aucun GLSL différent
(`finish_pos()` ne touche que `pos_slot_`/`pos_matrix_`, lus uniquement dans
le bloc ON). Kill-switch : retirer `LocalState\frustumcull_on` et ne pas
poser l’env `PS3BASE_FRUSTUMCULL` (ou `=0`).

## Ce qui reste non gardé

- **Stipple / stream-out** : inertes dans ce runtime (ignorés dans les deux
  chemins ; aucun feedback émulé) — pas de garde nécessaire.
- **Instancié / sans index** : présents de fait (valeur par instance dans
  `vdata[]` ; indices synthétisés par `expand()`).
- La garde viewport suppose la sémantique pyramidale du shader actuel
  (`vp_scale.xy*p.xy + (vp_offset.xy - surface.xy*0.5)*p.w`) : si un jour le
  shader change de transform, la garde doit être ré-auditée contre la
  nouvelle formule.

## Critère de session (à appliquer sur le run ON)

- `skipped/tested ≥ 10 %` sinon levier mort (le hors-frustum réel est
  négligeable, abandonner la piste).
- `us/tested < 1 µs` : coût moyen du test par draw testé ; au-delà, le test
  coûte plus que le gain espéré.

## Preuve pixel obligatoire

200 paires ON vs OFF sur **ce** build (`xbox-pixel-campaign.sh` manche ON =
sentinelle `frustumcull_on` présente, OFF = absente), `diff=0` exigé sur les
200 images (`xbox-pixel-proof.py --pairs <ON> <OFF> --min 200`). Sans cette
preuve, rien ne passe à ON par défaut — le build reste livré OFF par défaut.

## Artefact

`_candidates/gta/frustumcull-guards-0723.dll` (63 597 056 o, md5
`74341685dc4152106e337a3716bcb62d`, relu en flux NAS = bac = local) +
`frustumcull-guards-0723.json` (4542 o, md5 `0fcbb4bbca64d949b8b350e1f4b8e4f4`,
relu en flux conforme). Build-id `frustumcull-guards-0723`,
`PS3BASE_BUILD_ID=frustumcull-guards-0723` (commit `1f0ebfc3`).

Bac neuf `gta-frustumcull-guards-0723` (`sbx_mapctu7xse`, xlarge, source
clonée GitHub `origin` public `perf/frustumcull-guards` @ `1f0ebfc3`, code
amené par `git push` direct — aucun bundle/archive > 50 Mo sur noext),
recette POSIX (`toolchain-posix.cmake` md5 `8374f61c…`, `poll_wait.h`
build-local md5 `d213cbd5…`, `out-gta` + wgpu repris du bac témoin
`gta-frustumcull-0515` — archives `e040e649…`/`37a34661…`, wgpu
`libwgpu_native.dll.a` `a456e069…` vérifiés —, `out-gta/ppu` +
`out-gta/spu` + `out-gta/gen/spu`), cible unique `ps3base_uwp`,
`RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip. Build `[317/318]`
rc=0 en ~13,6 min. Dépôt DLL bac→NAS en flux (`smbclient put`), md5 relu
en flux NAS = bac. Pré-contrôle binaire NAS :
`xbox-hist-verify.py smb:_candidates/gta/frustumcull-guards-0723.dll
--counters frustumcull:,frustumcull_on,PS3BASE_FRUSTUMCULL` → `ARMABLE`.

Préflight `--profile gta` : `VERDICT: OK` (12 DLL importées == référence,
`KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`, build-id exact à
l'ancre, delta PE = 0). Chaînes binaires : `frustumcull:` (2 ASCII),
`frustumcull_on` (1 UTF-16LE, 0 ASCII — littéral large ; `frustumcullOn`
= 0 occurrence, le littéral réel est `frustumcull_on`), `sentinel=`
(1 ASCII), `PS3BASE_FRUSTUMCULL` (2 ASCII + 1 UTF-16LE), `sessionframes`
(3 ASCII + 1 UTF-16LE), `GOWA_FRAMES_HIST` (3 ASCII + 1 UTF-16LE),
`sessionframes armed` (2 ASCII), `frustumcull-guards-0723` (1 ASCII),
`why=zpass` (1 ASCII).
