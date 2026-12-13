# AA-SAME-ID — MODE A/A même build-id

`FAIR_ALLOW_SAME_ID=1` (désactivé par défaut) lève uniquement les trois refus build-id identiques de `xbox-fair-ab-session.sh` : pré-vol md5 A=B (exit 2), manche B (`EXPECT_B_ID` vide accepté si = bras A, explicite reste exigé), verdict exit 4. Tout le reste est inchangé (md5 relus, restauration `c36ba73b`, garde de tour, append-only). Journal : `MODE A/A (même build-id autorisé) — variance de boot`, en tête et dans le verdict.

```sh
FAIR_ALLOW_SAME_ID=1 A_SRC='smb:_candidates/gta/<id>.dll' A_MD5=<md5> A_SIZE=<o> EXPECT_A_ID=<id> B_MD5=<md5> B_SIZE=<o> EXPECT_B_ID=<id> ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/<id>.dll' aa-same-id
```

En plus du verdict normal, l'annexe `aa-same-id.json/.md` produit `A1 vs A2`, `B1 vs B2`, `A poolé vs B poolé` sur gap moyen, `% ≥3 vb`, `% ≥4 vb` (vb estimés `round(gap/16,6667 ms)` depuis `frames.bin`), et `INVALIDE` (sortie 4) si `|A1−A2| > 5 pts` sur `≥3 vb`. Tests : `bash -n`, dry-runs, cas divergent (`test_xbox_fair_ab_same_id.sh`, 20 cas verts).
