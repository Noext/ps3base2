# PIXEL-PROOF-RUNBOOK — `frustumcull`, 200 images (aucun run)

## 1. Prérequis

DLL `frustumcull-sentinel-0555` (md5 `2833144e6ba611cd5991b4d891470203`,
63 596 032 o, relu en flux `smb:_candidates/gta/` ; aucun `http.server`) ;
`xbox-pixel-campaign.sh` à jour (`d9f49e1a…`), mode presence
(`LocalState\frustumcull_on` vide = ON) ; console libre ≥300 s ;
mêmes réglages de jeu, même vpad/timing aux deux manches.

## 2. Étape « manche unique » (`--only`, ≈10 min) — à faire d'abord

```sh
cd /root/Dev/ps3/xbox-proof && CAND_MD5=2833144e6ba611cd5991b4d891470203 CAND_SIZE=63596032 EXPECT_ID=frustumcull-sentinel-0555 BUDGET=600 ./scripts/xbox-session-detached.sh --owner gta --tag frustumcull-sentinel-only /root/Dev/ps3/moteur/ps3base2/scripts/xbox-pixel-campaign.sh --levier frustumcull --mode presence --only on --count 200 --interval 0.2 'smb:_candidates/gta/frustumcull-sentinel-0555.dll' frustumcull-sentinel-0555
```

Une seule manche ON (purge, déploiement md5 relu en flux, nav,
sentinelle `mode=ON` vérifiée **avant** captures — sinon manche
invalide code 4, sans `--mode presence` explicite le script refuse
`--only` en pré-contrôle), marche 200 captures. **Aucune comparaison
pixel, aucun proof** : le script écrit `manifest.md` + le rapport
préliminaire (`frustumcull: tested/skipped/skipped_state/
vp_nonaffine/us` sommus sur la fenêtre de marche, `draws/image`) et le
verdict préliminaire : `levier vivant` si `skipped/tested ≥10 %`
(code 0), sinon `preliminaire mort` (code 1, ne pas dépenser les
16 min) ; `mode=ON|OFF` absent/mismatch ou `tested=0` ⇒ manche
invalide (code 4). Restauration `c36ba73b` prouvée en fin, comme toujours.

Si `levier vivant` : passer à la campagne deux manches ci-dessous pour
la preuve pixel. Sortie `--only` :
`pixel-campaign-frustumcull-sentinel-0555/on/only-report.txt` +
`manifest.md` à la racine de sortie.

## 3. Séquence (deux manches, ≈16 min)

Purge prouvée → déploiement unique (md5 relu en flux) → nav (draws
>1M, flips >2000) → **OFF** : sentinelle absente, `mode=OFF` vérifié
dans `grove-start.log` avant captures (sinon code 4, 0 capture), 200 ×
0,2 s → **ON** : sentinelle déposée, `mode=ON` vérifié, 200 captures.
Aucune purge ni redéploiement entre manches. Preuve :
`xbox-pixel-proof.py --pairs <ON> <OFF> --min 200` (égalité stricte).

## 4. Décision

`preuve OK` : invisible et utilisable, si `skipped/tested ≥10 %`.
`divergent` : levier fautif ou scène non déterministe — on n'insiste pas.
`insuffisante` (<200 paires) : refaire, ne pas conclure.

## 5. Piège

Scène qui bouge ⇒ `divergent` même sans bug : l'égalité vérifie le
déterminisme — d'où même vpad, timing, build.

## 6. Commande deux manches (≈16 min, après « manche unique » vivante)

```sh
cd /root/Dev/ps3/xbox-proof && CAND_MD5=2833144e6ba611cd5991b4d891470203 CAND_SIZE=63596032 EXPECT_ID=frustumcull-sentinel-0555 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag frustumcull-sentinel /root/Dev/ps3/moteur/ps3base2/scripts/xbox-pixel-campaign.sh --levier frustumcull --mode presence --count 200 --interval 0.2 'smb:_candidates/gta/frustumcull-sentinel-0555.dll' frustumcull-sentinel-0555
```

Sortie : `pixel-campaign-frustumcull-sentinel-0555/{on,off}/`,
`pixel-proof.json` ; restauration `c36ba73b` prouvée en fin.
