# MIRROR-PIXEL-RUN — preuve pixel `mirror-lite` sur la même DLL (aucun run)

Cible Maxime : « aucun changement d'image ». Preuve sur **une** DLL,
`PS3BASE_MIRROR_LITE=1` puis `=0`, 200 paires — jamais deux DLL.

```sh
cd /root/Dev/ps3/xbox-proof && CAND_MD5=c65006824d3d798625c5666285bfbba4 CAND_SIZE=63613440 EXPECT_ID=mirror-vb2-0902 ./scripts/xbox-pixel-campaign.sh --levier mirrorlite --count 200 --interval 0.2 'smb:_candidates/gta/mirror-vb2-0902.dll' mirror-vb2-0902
```

Variante hist : `mirror-lite-hist-0452` (md5 `e9844786ee6b70f277859a64b62103d0`, 63610368 o), même commande.

Mécanisme (`--levier mirrorlite` = `--env-kv PS3BASE_MIRROR_LITE=1,0`) :
`LocalState\env.txt` déposé/relu avant boot ; `getenv` lu au premier
draw. **Preuve avant captures** : ON exige `mirrorlite: hash_hits>0` ;
OFF, aucune ligne `mirrorlite:` — `env.txt` non consommé ⇒ code 4,
0 capture (jamais de fausse preuve).

Attendu : `preuve OK` (0) = égalité stricte des 200 paires.

`divergent` (1) : ≥1 paire différente ⇒ levier fautif **ou** scène non
déterministe — **ne pas livrer**, investiguer avant tout empilement.
`preuve insuffisante` (2) / invalide (4) : rien n'est prouvé.
