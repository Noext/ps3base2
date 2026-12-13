# VB-SAVING-SIM — gain ms/image pour ≥3 vb ≈ 0 (aucun run)

`xbox-vb-saving-sim.py MANCHE…` retranche `k` (0…12/0,5 ; uniforme, proportionnel) au `gap`, recalcule `round(gap'/16,667)`. Fenêtre marche. Modèle estimé (~26 % ≠ tick ; réf. ≥3 56 %/≥4 26,8 %). k=12 : A ≥3 2,4 % ; A1 7,0 % (max 581 ms).

| Manche (n) | Modèle | k ≥3≤5 % | k ≥3≤0,5 % | k ≥3=0 | k ≥4=0 |
|---|---|---|---|---|---|
| A `frames-hist-2332` (1 332) | uniforme | 9,0 | 34,8 | 78,3 | 61,7 |
| A | proportionnel | 8,5 | 37,6 | 84,5 | 66,5 |
| A1 pipecache (1 324) | uniforme | 15,6 | 49,8 | 539,1 | 522,5 |
| A1 | proportionnel | 15,3 | 46,6 | 463,1 | 448,8 |

**Confrontation.** Leviers non testés (`DRAW-COST`, `RECORD-CLAIMS-AUDIT`) : unifone ≈2,4 + ringmap 1,5–2,5 + texmemo2 ≈1,2 + bindmemo ≈0,4 ≈ **5,5 ms** (7,0 avec vslots2) ; `bind_for` entier ≈6,4 ms/img ; `stageu` médian 4,3–4,5 ms/img non retranchable 1:1. **Écart** : ≤5 % (9–16 ms) manque 2–10 ms ; ≈0 (35–50 ms) manque ~30–44 ms. Le `record` 17,7 ms (encodage 13–17 ms, irréductible sauf bundles) doit céder : **bundles requis**, les leviers connus ne suffisent pas.
