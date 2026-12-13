# MIRROR-CASE — dossier chiffré pour prioriser `mirror-lite`

**Coût mesuré.** `mirror` = 14,3 µs/draw (13,1–21,5), soit 15,3 ms/image = 82 % du `record` ; `before` 8,0 µs/draw (`MIRROR-COST`). Poste = rendu wgpu entier, non retirable à image identique sur Xbox.

**Levier.** `mirror-lite` (`5a750c03`) : sondes gatées, index fixes, clé bind-group hachée + memo, `StageU` sans zero-fill. Banc Harbor/RADV : 16,55 → 8,4 µs/draw, soit **7,7–8,5 ms/image**. **Jamais mesuré sur Xbox** (D3D12) : gain réel à prouver.

| Charge | ≥3 vb aujourd'hui (`LOAD-CURVE`) | Attendu k=8 ms (`VB-SAVING-SIM`) | Gain |
|---|---:|---:|---:|
| 1000 draws | 33 % | ~3–6 % | −27…−30 pts |
| 1150 draws | 53 % | ~8–14 % | −39…−45 pts |

Méthode : `VB-SAVING-SIM`, k uniforme au `gap` (`round(gap'/16,667)`) ; réf. 56 % → k=9–16 ms pour ≤5 %, k=12 → 2,4–7,0 %. À k=8, extrapolation ancrée ci-dessus. La moitié du gain (−14…−22 pts) resterait au-dessus du bruit à charge fixée (σ 6,8 pts) et des seuils : Newcombe ≈ ±4 pts (`VB-DIST`), garde-fou ABBA |A1−A2| ≤ 5 pts, cible MDE −5,8 pts (`ABBA-SESSIONS`).

**Conclusion attendue.** Seul levier connu déplaçant `≥3 vb` de plusieurs dizaines de points : il passe devant tout le reste (micro-leviers cumulés 5,5–7 ms non prouvés, `STRATEGIC-FORK`).

**Preuves exigées.** Captures t0/t30/t60 (image identique), zéro `DEVICE_LOST`, charge appariée ±10 % (`MATCHED-VB`/`LOAD-ADJUSTED`), ABBA même session, Δ≥3 vb Newcombe + Δrecord.

**Risque et repli.** Régression visuelle ou D3D12 : kill-switch `PS3BASE_MIRROR_LITE=0` (sondes `PS3BASE_WGPU_DRAW_PROBES=1`), retour au chemin actuel sans rebuild.
