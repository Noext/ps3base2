# FRUSTUM-LAUNCH — manche ON d'abord : elle décide du jalon

`frustumcull-sentinel-0555` (md5 `2833144e…203`) : sentinelle présence `LocalState\frustumcull_on`, cull exact. **Lancer la manche ON unique dès que possible** : c'est elle qui tranche le jalon. Acquis `pipecache` + `mirror-lite` = −6,3 ms ; besoin 9–16 ms → manque 2,7–9,7 ms à combler par `frustumcull` (`skipped` ≥ ~25 % net pour le bas du besoin ; voir `FRUSTUM-CEILING`). **Chiffre d'abord, 16 min ensuite si mérité.**

## 1. Manche ON unique (~10 min)

```sh
cd /root/Dev/ps3/xbox-proof && CAND_MD5=2833144e6ba611cd5991b4d891470203 CAND_SIZE=63596032 EXPECT_ID=frustumcull-sentinel-0555 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag frustumcull-on /root/Dev/ps3/moteur/ps3base2/scripts/xbox-pixel-campaign.sh --levier frustumcull --mode presence --reverse --count 200 --interval 0.2 'smb:_candidates/gta/frustumcull-sentinel-0555.dll' frustumcull-sentinel-0555
```

`--reverse` = ON d'abord. Fin de jambe ON : `…/on/ps3base.log` (`xbox-frustum-verdict.py --log … --expected on`), fenêtres `frustumcull:` (60 presents). Sinon `kill -TERM -<pid>` (trap ⇒ `c36ba73b` restaurée prouvée).

## 2. Seuils (poolés)

La question n'est plus « ≥10 % pour que le levier existe » mais « quel `skipped` faut-il pour combler les 2,7–9,7 ms manquants ? » (loi ~0,12 ms/pt) :

| `skipped/tested` | `frustumcull` net | Cumul (−6,3) | Décision |
|---:|---:|---:|:---|
| <10 % | <1 ms | <7,3 ms | Abandon, OFF définitif |
| 10–20 % | 1–2,3 ms | 7,3–8,6 ms | Levier partiel, jalon hors portée |
| ~25 % | ~2,7 ms | ~9 ms | **Bascule** (bas du besoin) → campagne |
| ≥30 % | ~3,5 ms+ | ~9,8 ms+ | Campagne pixel complète |

- `us/tested >1 µs` → coût prohibitif, abandon.
- `vp_nonaffine` élevé → microcode VP non reconnu, cull inopérant.
- `tested=0` → invalide, refaire.

## 3. Campagne (si `skipped` ≥ ~25 %)

Ne pas tuer : jambe OFF + preuve 200 paires (`xbox-pixel-proof.py --min 200`, égalité stricte) = campagne faite (~16 min) ; relance fraîche = même commande sans `--reverse`. `preuve OK` → activable ; `divergent` → fautif ou scène non déterministe.
