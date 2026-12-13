# FRUSTUM-GUARDS-RUN — manche ON `-0723` (aucun run)

Candidate `frustumcull-guards-0723.dll` (md5 `74341685dc4152106e337a3716bcb62d`,
63 597 056 o). **`-0555` interdite** : deux gardes critiques manquantes.

## Séquence (~10 min)

```sh
cd /root/Dev/ps3/moteur/ps3base2 && bash scripts/pre-session-smoke.sh --dll smb:_candidates/gta/frustumcull-guards-0723.dll
python3 /root/Dev/ps3/moteur/scripts/xbox-nas-verify.py frustumcull-guards-0723
cd /root/Dev/ps3/xbox-proof && CAND_MD5=74341685dc4152106e337a3716bcb62d CAND_SIZE=63597056 EXPECT_ID=frustumcull-guards-0723 BUDGET=600 NAV_SECONDS=60 ./scripts/xbox-session-detached.sh --owner gta --tag frustumcull-guards-0723 /root/Dev/ps3/moteur/ps3base2/scripts/xbox-pixel-campaign.sh --levier frustumcull --mode presence --only on --count 200 --interval 0.2 'smb:_candidates/gta/frustumcull-guards-0723.dll' frustumcull-guards-0723
```

Smoke GO : md5 prod `ff4e9d51c90b794c724d4def5c556d0e`, exit 0. NAS : `ARMABLE`.
Script auto-copié immuable, garde `SCRIPT-CHANGED-DURING-RUN` : ne rien éditer
pendant le run.

## Contrôles après

`pixel-campaign-frustumcull-guards-0723/` : `on/grove-start.log` → `mode=ON` ;
`on/ps3base.log` → `frustumcull: tested>0 skipped>0 us>0`. Lire les nouveaux
`why=zpass:… topo:… vpwhy=…`, `vp_nonaffine`, et `skipped/tested` (sommé).

## Décision

- `skipped/tested ≥10 %` → levier vivant : campagne pixel 200 paires ON/OFF
  obligatoire avant tout usage.
- `<10 %` → levier mort (le moteur cule déjà en amont).
- `us/tested >1 µs` → coût prohibitif, abandon.

## Piège

`tested` énorme, `skipped` nul : le cull ne rejette rien — ce n'est pas un bug,
c'est le résultat. Ne jamais relâcher les gardes pour forcer un `skipped`.
