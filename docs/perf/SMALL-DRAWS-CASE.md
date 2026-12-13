# SMALL-DRAWS-CASE — 50,3 % du temps de draw vient des draws <64 vertices

Lecture seule, aucun run. (`DRAWGROUPS-VERDICT` `5d9b0afe`, `DRAWGROUPS-RESULT`
`ae4f65b9`, sonde `ffbb96b6`, log B `drawgroups-0152`.)

## 1. `vus1..vus5` : temps CPU par classe — oui

`drawgroups_charge()` ajoute le même `us` (`ticks()` enclos à `draw()`) à
`v_us`, `d_us` et `total` : `Σvus = Σdus = total_us` par construction. (La
console `draws=` vaut le total µs ; les draws se comptent par `v1+…+v5`.)
Vérifié sur les 53 fenêtres du log B : égalité partout, 56 056/59 441 draws
sur les 2 pleines. Agrégat : 1 628 071 draws, 3 180 images, **14,608 ms/image**
de draw CPU, dont **7,345 ms/image** pour `v1+v2` (55–60 % des draws,
**50,3 %** du temps).

## 2. Manque : l'invisibilité

<64 sommets peut couvrir l'écran. Manque : test géométrique hors-frustum ou
aire écran. Le proxy `w` est mort (`d_unk=100 %`) : aucune stratification
par distance.

## 3. Scénarios

| Scénario | Gain | ≥3 vb modèle (`VB-SAVING-SIM`) |
|---|---:|---|
| (a) moitié hors-champ | **3,6 ms/img** | ~35–50 % — insuffisant |
| (b) tous hors-champ | **7,3 ms/img** | ~2–5 % — ≤5 % sur A |

Seuil ≤5 % : ~9–16 ms requis ; 7,3 ms seul insuffisant sur A1. Leviers connus
(~5,5 ms) + 7,3 ≈ 12,8 ms — sans bundles, `record` 17,7 ms reste le mur.

## Conclusion

Piste image identique la plus prometteuse **si** la distance est corrigée
(`drawgroups-fix`) et le hors-frustum prouvé. Sinon : piste visuelle.
