# SMALL-DRAWS-CASE — les draws <64 vertices valent 50,3 % du temps de draw

Lecture seule, aucun run. Sources : `DRAWGROUPS-VERDICT.md` (`5d9b0afe`),
`DRAWGROUPS-RESULT.md` (`ae4f65b9`), sonde `ffbb96b6`, log B `drawgroups-0152`.

## 1. `vus1..vus5` = temps CPU par classe — oui, structurel

`drawgroups_charge()` ajoute le même `us` (`ticks()` enclos à `draw()`) à
`v_us[bin]`, `d_us[dbin]` et `total` : `Σvus = Σdus = total_us` par
construction. Piège : la console `draws=` vaut ce total en µs ; les draws se
recalculent depuis `v1+…+v5`. Vérifié : égalité sur les 53 fenêtres du log B
(56 056 / 59 441 draws sur les 2 pleines). Agrégat : 1 628 071 draws,
3 180 images, **14,608 ms/image** de draw CPU, dont **7,345 ms/image** pour
`v1+v2` (55–60 % des draws, **50,3 %** du temps).

## 2. Manque : l'invisibilité

Un draw <64 sommets peut couvrir l'écran. Il manque un test géométrique
hors-frustum ou une aire écran ; le proxy `w` est mort (`d_unk = 100 %` :
`w≤0`, VP nulles) — aucune stratification par éloignement possible.

## 3. Scénarios

| Scénario | Gain | ≥3 vb modèle (`VB-SAVING-SIM`) |
|---|---:|---|
| (a) moitié hors-champ | **3,6 ms/img** | ~35–50 % — insuffisant |
| (b) tous hors-champ | **7,3 ms/img** | ~2–5 % — ≤5 % atteint sur A |

Seuil ≤5 % : ~9–16 ms requis ; 7,3 ms seul insuffisant sur A1. Avec les
~5,5 ms de leviers connus : ~12,8 ms — sans bundles, le `record` 17,7 ms reste le mur.

## Conclusion

Piste image identique la plus prometteuse **si** la distance est corrigée
(`drawgroups-fix`) et le hors-frustum prouvé. Sinon : piste visuelle.
