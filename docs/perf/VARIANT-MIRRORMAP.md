# VARIANT-MIRRORMAP — pipecache-disk + mirror-lite + ringmap-fix empilés (build only, aucun run)

Branche `perf/mirrormap` depuis `76ae9448` (= `c36ba73b`) : empile
`pipecache-disk` (`13279135`) + `mirror-lite` hist (`bdc566d7`,
livré `9221d290`) + `ringmap-fix` (`f9c388ce` + `28a08209`;
les cherry-picks locaux sont `f922dafc…11a3d601`, poussés sur
`origin`/`dev` `perf/mirrormap` @ `11a3d601`). Ringmap-fix corrigé
(segment frais `mappedAtCreation`, repli historique `CopyDst`
prouvé, rejeu d'identité buffer↔octets) — gain attendu ~1,5 ms/image
(évite les copies CPU→GPU). Histogramme portable inchangé
(sentinelle `sessionframes` seule, inerte désarmé ;
`docs/perf/hist-portable.patch` versionné, identique aux deux
parents). **Aucun run, aucune console pour cette variante.**

> **AVERTISSEMENT — ne jamais lancer avant d'avoir vu `ringmap-fix`
> seul fonctionner (`fallback=0` en régime sur
> `ringmap-fix-0638`).** Le combiné additionne trois leviers dont
> l'interaction ringmap↔`_STAGEU` est lue dans le code mais jamais
> tournée : si `ringmap-fix` seul n'est pas prouvé (`mode=mapped`,
> `fallback=0`, pixel identique), ce build n'apporte aucune preuve
> de plus propre — il ne fait qu'empiler l'inconnu sur l'inconnu.
> Ordre imposé : (1) session `ringmap-fix-0638` seule, verdict
> `fallback=0` + pixel ; (2) seulement ensuite, session combinée
> ci-dessous.

## Interaction `ringmap` ↔ `_STAGEU` de mirror-lite (lecture du code)

Les deux écrivent les vertex/index **et** les uniforms, mais pas au
même endroit :

- `ring_reserve` (uniforms, `bind_for`) ne fait **que** réserver un
  slot (`buf`/`offset` dans le ring courant) — ni mirror-lite ni
  ringmap ne l'ont remplacé. L'écriture des octets se fait ensuite
  dans `bind_for`.
- `ring_upload` (vertex/index) réserve **et** écrit dans la même
  fonction.

Chemin historique (`76ae9448`) : les octets vont dans le tampon CPU
`g_stageu` (`vector` + `resize`, zero-fill des fenêtres) puis sont
versés par `stageu_flush()`/`QueueWriteBuffer` avant submit.

- **Mirror-lite `_STAGEU`** remplace ce tampon par un tampon manuel
  `mbuf` sans zero-fill (`stageu_write`/`stageu_flush` double voie,
  binding à taille exacte `e732ac37`, `undef_window_bytes==0`
  exigé) — mais il **reste** un tampon CPU vers `QueueWriteBuffer`.
  Il ne court-circuite ni `ring_reserve` ni `ringmap_try_write`.
- **Ringmap-fix** écrit directement dans la range mappée du frais
  (`ringmap_try_write`, promotion du frais en `g.ring`, rejeu propre
  dans `ring_stage_write`/`bind_for`) et le repli historique
  `g_stageu`+`QueueWriteBuffer` reste le filet.

**Résolution d'empilement (ne pas empiler deux fois)** : une écriture
stage ne peut pas être à la fois directe (range mappée) et tamponnée
(`StageU`) — les deux copies seraient perdues ou redondantes. Le
combiné tranche donc en **un seul chemin d'écriture par site** :

| Site | Écriture directe ringmap réussie | Sinon (repli unique) |
|---|---|---|
| vertex/index (`ring_upload` → `ring_stage_write`) | `ringmap_try_write` dans la range du frais | `stageu_write` unifié (`_STAGEU=1` : `mbuf` ; `=0` : `vector` historique) versé au flush |
| uniforms (`bind_for` → `ring_reserve` + écriture) | `ringmap_try_write(b,boff)` (+ rejeu après promotion `28a08209`) | `stageu_write(boff)` unifié, binding taille exacte si `_STAGEU=1` |

Conséquences vérifiables dans le code :

- En régime mappé réussi, `_STAGEU` est **contourné** (aucune copie
  tampon, aucun `QueueWriteBuffer`) — le gain `_STAGEU` (zero-fill
  supprimé) devient sans objet sur ces écritures, mais son binding
  à taille exacte reste actif (`e.size = size` quand `_STAGEU=1`,
  jamais la fenêtre `kWindow`).
- En repli (refus backend latché, `PS3BASE_RING_MAP=0`), `_STAGEU`
  **sert seul** : `PS3BASE_RING_MAP=0` reproduit mirror-lite seul
  (tampon `mbuf`, pas de mapping, rings `CopyDst` dès le 1ᵉʳ buffer),
  et `PS3BASE_MIRROR_LITE=0` reproduit ringmap-fix seul (tampon
  `vector` historique en repli). Aucune écriture ne part jamais vers
  un buffer sans le `CopyDst` requis (`ringmap_use_historic_creation`).
- Pipecache-disk est orthogonal (création/préchauffage de pipelines
  à l'`init`, aucun toucher au ring) : son empilement ne touche ni
  l'écriture ni le repli, seulement `pipeline_for`/`PipeKey`.

## Kill-switches / repli

| Variable | Défaut | Effet `=0` |
|---|---|---|
| `PS3BASE_PIPE_CACHE_DISK` | on | aucune persistance ni préchauffage (comportement `76ae9448` ; aussi OFF si sondes `TRIVIAL_FS`/`WGSL_VS`) |
| `PS3BASE_MIRROR_LITE` | on (lu au 1ᵉʳ draw) | historique exact `76ae9448` sur les lots mirror (dont `_STAGEU` → tampon `vector`, binding `kWindow`) ; par lot : `_BGKEY/_BE/_STAGEU/_PROBES/_DUMMY/_CLOCKS/_MISC/_COUNTERS` |
| `PS3BASE_RING_MAP` | tenté | historique exact (rings `CopyDst`, `mappedAtCreation=false` dès le 1ᵉʳ buffer) ; le repli `_STAGEU` (défaut on) prend le relais |

Ligne combinée (fenêtre 5000 draws, même fenêtre que les lignes
parents) :

```
mirrormap: writes=N mapped=N fallback=N segments=S remaps=R pipecache=on|off mirrorlite=on|off ringmap=mapped|fallback
```

avec `writes = mapped + fallback` (chaque écriture stage compte 1
`mapped` si directe, 1 `fallback` si tamponnée), `segments` =
segments ouverts (un par dé-map), `remaps` = buffers frais créés,
et les facteurs `pipecache`/`mirrorlite`/`ringmap` lus en direct
(`pipecache_disk_enabled()`, `ML_LITE`, `ringmap_enabled`) pour
trancher le bras sans rebuild. Les lignes `ringmap:`, `mirrorlite:`
et `pipecache:` parents restent émises inchangées.

## Artefact déposé

`_candidates/gta/mirrormap-0714.dll` (63 639 040 o, md5
`04bca3f5a68be87d83f3bd3378d3bb77`, sha256
`760bed5cd0ebc350aec64399991e49f4710463deb642d03d529e183200776270`,
relu en flux NAS = bac = local) + `mirrormap-0714.json` compagnon.
Build-id `mirrormap-0714`, `PS3BASE_BUILD_ID=mirrormap-0714`.

Bac neuf `gta-mirrormap-0714` (`sbx_3yz2ocvbln`, xlarge, template
`ps3-native`, toolchain gcc14-posix installée dans le bac, source
clonée GitHub public `origin` `perf/mirrormap` @ `11a3d601` — code
amené par `git push` direct, aucun bundle/archive > 50 Mo sur
noext), recette POSIX reprise du bac témoin `gta-ringmap-fix-0623`
(toolchain explicite md5 `8374f61c…`, `poll_wait.h` build-local
md5 `d213cbd5…` copié dans `runtime/include/runtime/`,
`out-gta` + wgpu repris en flux signés du bac témoin, md5 wgpu
`f4c6a94c…` vérifié), cible unique `ps3base_uwp`, `RelWithDebInfo`,
`EXPORT_GATE=OFF`, `-j8`, strip `--strip-all`, build sous verrou
machine (`machine_lock.sh run mirrormap-0714-build`, `[318/318]` +
strip).

Préflight `--profile gta` : `VERDICT: OK` (**12 DLL** importées ==
référence, **`KERNEL32=77`**, `WINMM=1`, exports 6/6, `wgpu_native=52`,
build-id exact à l'ancre, delta PE = 0, ABI posix) — relu sur le bac
et sur la copie locale. Chaînes binaires (`strings -a`, strip) :
`mirrormap:` (1 ASCII), `ringmap:` (3 ASCII), `mirrorlite:` (1 ASCII),
`pipecache:` (11 ASCII), `PS3BASE_RING_MAP` (1 ASCII),
`PS3BASE_MIRROR_LITE` (9 ASCII), `PS3BASE_PIPE_CACHE_DISK`
(3 ASCII), `fresh mapped ring` (1 ASCII), `fresh mapped segment refused`
(1 ASCII), `sessionframes` (3 ASCII + 1 UTF-16LE),
`GOWA_FRAMES_HIST` (3 ASCII + 1 UTF-16LE), build-id `mirrormap-0714`
(1 ASCII). `xbox-hist-verify.py --counters 'mirrormap:,ringmap:,PS3BASE_RING_MAP,PS3BASE_MIRROR_LITE,PS3BASE_PIPE_CACHE_DISK'`
sur la DLL déposée = **ARMABLE** (exit 0).

## Critère de session (à ne lancer qu'après ringmap-fix seul OK)

Compteur qui juge : ligne
`mirrormap: writes=.. mapped=.. fallback=.. segments=.. remaps=.. pipecache=.. mirrorlite=.. ringmap=..`
(fenêtre 5000 draws) — invariants exacts du code, **en régime** :

- **`writes = mapped + fallback`** (chaque écriture stage est soit
  directe, soit tamponnée — jamais les deux, jamais perdue) ;
- **`ringmap=mapped`**, **`fallback == 0`** en régime dans le bras
  combiné (tout `fallback` persistant = refus backend ou dé-map
  manquant → session invalide) ; `pipecache=on`, `mirrorlite=on`
  dans le bras B nominal ;
- **`segments ≥ 1`, `remaps == segments`** (un frais par segment) ;
- **critère Δ draw ms** (bras B − bras A) négatif avec **IC95 < 0**
  sur `draw_ms` (`frametimeline.csv`) / `record` (`frames.bin`) —
  le combiné additionne pipecache (spikes supprimés) + mirror-lite
  (~1–4 ms mesurés seuls) + ringmap (~1,5 ms attendus) ; un Δ dont
  l'IC95 inclut 0 ne prouve rien, quel que soit le mécanisme ;
- **`DEVICE_LOST = 0`** sur les 4 manches (aucun `DEVICE LOST` dans
  les logs, restauration `c36ba73b` prouvée) ;
- **pixel identique obligatoire** : captures t0/t20 (et t30/t60 si
  dispo) des deux bras **identiques** (`xbox-capture-diff.py`),
  **avec contre-épreuve** `PS3BASE_RING_MAP=0` (même DLL, sans
  rebuild : le bras doit rendre à l'identique, seul le tampon
  `_STAGEU` change). Un écart pixel = rejet, quel que soit le gain
  — le chemin ringmap écrit sans `QueueWriteBuffer` : des octets
  non versés lus par le GPU donnent une image corrompue sans crash,
  et `undef_window_bytes > 0` signalerait un binding à taille
  exacte trompeur (`_STAGEU`).

Histogramme (bras A `frames-hist-2332` officiel, md5
`fbb1c43f067fded4ce823aa051a0584a`, apparié via
`--probe frames-hist`) — les deux seuils conjoints, lus ajustés
(charge appariée, jamais bruts) : **% ≥ 3 vb** en baisse
(`hist_33_4_50/hist_total`) et **% ≥ 4 vb** en baisse
(`(hist_50_66_7+hist_ge66_7)/hist_total`), plus gap
p50/p90/p95/p99/max, spikes/min, p99.9 sur `frames.bin` +
`frametimeline-summary.txt`. `mirrormap:`/`ringmap:` sont la preuve
mécanisme ; `Δ draw ms` est la preuve effet ; le pixel est la garde.

## Risque

Empilement lu, jamais tourné : l'interaction principale est
tranchée en code (écriture directe prioritaire, repli `_STAGEU`
unique, jamais de double copie), mais le frais promu + rejeu
`28a08209` combiné au binding taille exacte `_STAGEU` n'a aucune
preuve d'exécution. D'où l'ordre imposé en tête de fiche. Aucun
run, aucune console pour cette variante.
