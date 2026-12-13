# AA-SESSION-PLAN — A/A ABBA frames-hist-2332 (préparation, aucun run)

```sh
cd /root/Dev/ps3/xbox-proof && FAIR_ALLOW_SAME_ID=1 A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=fbb1c43f067fded4ce823aa051a0584a B_SIZE=63591936 EXPECT_B_ID=frames-hist-2332 BUDGET=960 ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/frames-hist-2332.dll' aa-abba-2332
```

960 s, une prise de verrou.

**Lecture** (par manche : n, %≥3 vb, %≥4 vb, gap, draw) : dérive = A1 vs A2 ; biais pur = A poolé vs B poolé (dérive linéaire annulée) ; invalide si |A1−A2| > 5 pts.

**Seuil** : inter-sessions, |Δ| > MDE80 = 2,80·σ·√(2/m) (m/bras ; m=1 ⇒ ≈3,96σ > 2σ) — jamais de niveaux absolus entre sessions. ABBA : Δ poolé, IC95 Newcombe excluant 0 + |A1−A2| ≤ 5 pts, sinon invalide. σΔ fixe les ABBA répétés (σΔ/√m ≤ 2,07 pour 5,8 pts).

**Données** : un seul régime ⇒ s (18,1 pts, bimodal 24–27 % vs 57–59 %) calibré à régime fixe. Bimodalité **intra-session** ⇒ le régime bascule **pendant** la session : découverte majeure, ABBA ne borne plus rien, instant de bascule à localiser dans `frames.bin`.

**Tour** : GTA→LEGO→forge ; GTA seulement si autre équipe `free` ou libre ≥300 s (`TURN-RULES.md`), sinon exit 2, aucun override.
