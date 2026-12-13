# PIXEL-PROOF-RUNBOOK — `frustumcull`, 200 images (aucun run)

## 1. Prérequis

DLL `frustumcull-sentinel-0555` (md5 `2833144e6ba611cd5991b4d891470203`,
63 596 032 o, relu en flux `smb:_candidates/gta/` ; aucun `http.server`) ;
`xbox-pixel-campaign.sh` à jour (`d9f49e1a…`), mode presence
(`LocalState\frustumcull_on` vide = ON) ; console libre ≥300 s ;
mêmes réglages de jeu, même vpad/timing aux deux manches.

## 2. Séquence

Purge prouvée → déploiement unique (md5 relu en flux) → nav (draws
>1M, flips >2000) → **OFF** : sentinelle absente, `mode=OFF` vérifié
dans `grove-start.log` avant captures (sinon code 4, 0 capture), 200 ×
0,2 s → **ON** : sentinelle déposée, `mode=ON` vérifié, 200 captures.
Aucune purge ni redéploiement entre manches. Preuve :
`xbox-pixel-proof.py --pairs <ON> <OFF> --min 200` (égalité stricte).

## 3. Décision

`preuve OK` : invisible et utilisable, si `skipped/tested ≥10 %`.
`divergent` : levier fautif ou scène non déterministe — on n'insiste pas.
`insuffisante` (<200 paires) : refaire, ne pas conclure.

## 4. Piège

Scène qui bouge ⇒ `divergent` même sans bug : l'égalité vérifie le
déterminisme — d'où même vpad, timing, build.

## 5. Commande (≈16 min)

```sh
cd /root/Dev/ps3/xbox-proof && CAND_MD5=2833144e6ba611cd5991b4d891470203 CAND_SIZE=63596032 EXPECT_ID=frustumcull-sentinel-0555 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag frustumcull-sentinel /root/Dev/ps3/moteur/ps3base2/scripts/xbox-pixel-campaign.sh --levier frustumcull --mode presence --count 200 --interval 0.2 'smb:_candidates/gta/frustumcull-sentinel-0555.dll' frustumcull-sentinel-0555
```

Sortie : `pixel-campaign-frustumcull-sentinel-0555/{on,off}/`,
`pixel-proof.json` ; restauration `c36ba73b` prouvée en fin.
