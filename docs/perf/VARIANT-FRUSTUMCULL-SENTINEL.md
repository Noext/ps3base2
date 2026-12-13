# VARIANT-FRUSTUMCULL-SENTINEL — sentinelle `frustumcull_on` (build only, aucun run)

Branche `perf/frustumcull-sentinel` depuis `perf/frustumcull` (`96284a9c`,
cull exact OFF par défaut + histogramme portable). Motif : `frustumcull-0515`
ne lit que `PS3BASE_FRUSTUMCULL`, donc la campagne pixel ON/OFF (même build,
bascule sans redéploiement, `xbox-pixel-campaign.sh`) ne peut pas fonctionner —
et la preuve 200 images `diff=0` reste la condition d'activation par défaut.

## Mécanisme (présence = ON, relue au démarrage)

`uwp_entry.cpp`, juste après le bloc `sessionframes` (même patron
`CreateFileW(…, 0x80000000, 3, …, 3, 0x80, …)` + `SetEnvironmentVariableW`/
`_putenv_s`) : second test `LocalState\frustumcull_on` (littéral large,
`frustumcull_on` aussi en UTF-16LE). Présence ⇒ pose `PS3BASE_FRUSTUMCULL=1`
avant `ps3base_main` ; le renderer garde son `fcull_enabled()` env seul (cache
`static const` au premier draw) — aucun changement dans `rsx::draw()` hors un
commentaire. À chaque boot, journal :

```
frustumcull: sentinel=found|absent env=<valeur lue|absent> mode=ON|OFF
```

Launchers : `say()` part dans le shell logger (`gowa.log`) comme les autres
lignes `runtime:` de `uwp_entry` ; les compteurs renderer restent
`LOG_INFO("frustumcull", …)` dans `ps3base.log`. La campagne lit le log de
session pour l'armement `tested>0 skipped>0 us>0` ; la ligne sentinelle y est
recherchée en plus (voir commande ci-dessous).

## OFF par défaut (historique exact)

Sans sentinelle et sans env : `mode=OFF`, aucune pose d'env, `fcull_enabled()`
faux ⇒ branche prédite seule, aucun compteur, aucune lecture — chemin
historique octet pour octet, comme `96284a9c`. Env explicite gagne toujours :
avec `PS3BASE_FRUSTUMCULL=1` déjà posé, la sentinelle est seulement constatée
dans le journal ; avec `=0` et sentinelle présente, la pose `1` vaut ON
(c'est le levier de campagne : la sentinelle seule tranche la manche).
Kill-switch : retirer `LocalState\frustumcull_on` (et ne pas poser l'env).

## Artefact déposé

`_candidates/gta/frustumcull-sentinel-0555.dll` (63 596 032 o, md5
`2833144e6ba611cd5991b4d891470203`, relu en flux NAS = bac) +
`frustumcull-sentinel-0555.json` (5792 o, md5 `a0029d8f621adc8d51ddda52d3f563a1`,
relu en flux NAS = bac, conforme). Build-id `frustumcull-sentinel-0555`,
`PS3BASE_BUILD_ID=frustumcull-sentinel-0555` (commit `3e1c98c0`).

Bac neuf `gta-frustumcull-sentinel-0555` (`sbx_tvedj77jr2`, xlarge, source
clonée GitHub `origin` public `perf/frustumcull-sentinel` @ `3e1c98c0`, code
amené par `git push` direct — aucun bundle/archive > 50 Mo sur noext),
recette corrigée POSIX (`toolchain-posix.cmake` md5 `8374f61c…`,
`poll_wait.h` build-local md5 `d213cbd5…`, `out-gta` + wgpu repris du bac
témoin `gta-frustumcull-0515` — wgpu `f4c6a94c…`, `libwgpu_native.dll.a`
`a456e069…` vérifiés —, `out-gta/ppu` + `out-gta/spu` + `out-gta/gen/spu`),
cible unique `ps3base_uwp`, `RelWithDebInfo`, `EXPORT_GATE=OFF`, `-j8`, strip.
Dépôt DLL bac→NAS en flux depuis le lien signé, md5 relu en flux NAS = bac.
Pré-contrôle binaire NAS : `xbox-hist-verify.py smb:_candidates/gta/frustumcull-sentinel-0555.dll --counters frustumcull:,frustumcull_on,PS3BASE_FRUSTUMCULL`
→ `ARMABLE`.

Preflight `--profile gta` : `VERDICT: OK` (12 DLL importées == référence,
`KERNEL32=77`, `WINMM=1`, exports 6/6, `wgpu_native=51`, build-id exact à
l'ancre, delta PE = 0). Chaînes binaires : `frustumcull:` (2 ASCII),
`frustumcull_on` (1 UTF-16LE, 0 ASCII — littéral large), `sentinel=` (1 ASCII),
`PS3BASE_FRUSTUMCULL` (2 ASCII + 1 UTF-16LE), `sessionframes` (3 ASCII + 1
UTF-16LE), `GOWA_FRAMES_HIST` (3 ASCII + 1 UTF-16LE), `sessionframes armed`
(2 ASCII), `frustumcull-sentinel-0555` (1 ASCII).

## Commande de campagne pixel (dry-run d'abord, aucun run ici)

`scripts/xbox-pixel-campaign.sh` pose déjà la sentinelle par manche
(`SENTINELLE=frustumcull`, valeur 0/1 relue `put`+`get`) — mais son nom de
sentinelle (`frustumcull`) ne correspond pas à la présence `frustumcull_on`
de cette DLL : avec l'outil tel quel, la manche ON déposerait `frustumcull`
que le build ne lit pas. La campagne doit donc utiliser la sentinelle
présence `frustumcull_on` : déposer le fichier (contenu indifférent, p. ex.
`1`) pour ON, le supprimer pour OFF — jamais l'env `PS3BASE_FRUSTUMCULL`
(la console packagée ne le reçoit pas), jamais `env.txt` (ignorée).

```sh
cd /root/Dev/ps3/moteur/ps3base2   # scripts/xbox-pixel-campaign.sh (arbre de travail)
CAND_MD5=2833144e6ba611cd5991b4d891470203 CAND_SIZE=63596032 \
FAIR_VPAD_FILE=<vpad marche> \
  scripts/xbox-pixel-campaign.sh --levier frustumcull \
  'smb:_candidates/gta/frustumcull-sentinel-0555.dll'
# puis, ou inclus : xbox-pixel-proof.py --pairs <ON> <OFF> --min 200
```

Adaptation requise avant lancement (à faire sur l'arbre de travail, pas ici) :
dans `xbox-pixel-campaign.sh`, `SENTINELLE=frustumcull_on`, valeur ON = présence
(fichier déposé, relu), OFF = absence (fichier supprimé, pas un `0` lu), et
armement exigé complété par la ligne sentinelle
`frustumcull: sentinel=found env=1 mode=ON` (manche ON) /
`sentinel=absent … mode=OFF` (manche OFF) en plus de `tested>0 skipped>0 us>0`.
Sans cette adaptation, la manche ON resterait OFF en silence et la preuve
serait fausse — le journal ci-dessus est le garde-fou : `mode=ON` absent ⇒
manche invalide, pas une preuve.

**Rendu identique (OFF = historique)** : sans sentinelle ni env, le chemin est
celui de `96284a9c` octet pour octet ; ON = cull exact par construction
(tous les sommets indexés du même côté d'un plan clip à `w>0`), dont la preuve
200 images ON vs OFF `diff=0` reste la condition d'activation par défaut — rien
ne passe à ON par défaut dans ce build.
