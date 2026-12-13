# SLOT-NEXT-FRUSTUM — manche ON unique

Échec 13/12 07:12 : SMB refusé 3×, `c36ba73b` restaurée prouvée, aucune mesure. Séquence littérale, aucun écart.

## Avant lancement (bloquant)

1. Sortie absente : `test ! -e /root/Dev/ps3/xbox-proof/pixel-campaign-frustumcull-sentinel-0555` (manche 07:12 présente → STOP, archiver).
2. Aucun agent n'édite `xbox-pixel-campaign.sh` : `md5sum /root/Dev/ps3/moteur/ps3base2/scripts/xbox-pixel-campaign.sh` identique après `sleep 60`. Sinon STOP.
3. Console libre ≥300 s : smoke (f) vert, `tail -n 3 /root/Dev/ps3/console.lock` sans holder actif.
4. Partage joignable : une lecture md5 en flux — `smbclient -A /root/.config/xbox-smb-rw.auth //192.168.100.100/xbox-dev -D gta-unif -Tc - ps3base_uwp.dll | md5sum` (32 hex).

## Séquence

```sh
cd /root/Dev/ps3/moteur/ps3base2 && bash scripts/pre-session-smoke.sh --dll smb:_candidates/gta/frustumcull-sentinel-0555.dll
# smoke (e) md5=ff4e9d51c90b794c724d4def5c556d0e, GO exit 0 exigé.
cd /root/Dev/ps3/xbox-proof && CAND_MD5=2833144e6ba611cd5991b4d891470203 CAND_SIZE=63596032 EXPECT_ID=frustumcull-sentinel-0555 BUDGET=600 NAV_SECONDS=60 ./scripts/xbox-session-detached.sh --owner gta --tag frustumcull-sentinel-only /root/Dev/ps3/moteur/ps3base2/scripts/xbox-pixel-campaign.sh --levier frustumcull --mode presence --only on --count 200 --interval 0.2 'smb:_candidates/gta/frustumcull-sentinel-0555.dll' frustumcull-sentinel-0555
```

## Après

Dans `pixel-campaign-frustumcull-sentinel-0555/` : `on/grove-start.log` → `mode=ON` ; `on/ps3base.log` → `frustumcull: tested>0`, `skipped>0`, `us>0` (+ `vp_nonaffine` lu) ; puis `python3 /root/Dev/ps3/moteur/ps3base2/scripts/xbox-frustum-verdict.py --log on/ps3base.log --leg B --expected on`. Si `skipped/tested <10 %` → levier mort, pas de preuve pixel.

## Put SMB refusé

Lire md5 du partage (flux ci-dessus), vérifier aucun autre SMB ouvert (`ps aux|grep smbclient`), **un seul** nouvel essai dans le créneau si cause identifiée, sinon libérer la console. Jamais d'override ni retry aveugle ; restauration `c36ba73b` prouvée (md5 relu) + ligne `free`.
