# SMALL-DRAWS-CASE — les draws <64 vertices valent 50,3 % du temps de draw

Lecture seule, aucun run. Sources : `DRAWGROUPS-VERDICT.md` (`5d9b0afe`),
`DRAWGROUPS-RESULT.md` (`ae4f65b9`), sonde `ffbb96b6`, log B `drawgroups-0152`
(53 fenêtres × 60 `present()`).

## 1. `vus1..vus5` = temps CPU cumulé par classe — oui, structurel

`drawgroups_charge()` (`rsx_renderer.cpp`, `ffbb96b6`) ajoute le même `us`
(`ticks()` enclos à `draw()`) à `v_us[bin]`, `d_us[dbin]` et `total` :
`Σvus = Σdus = total_us` par construction, et `total_us` imprimé est la somme
des `vus`. Piège : la console `draws=` vaut ce total en µs ; le nombre de
draws se recalcule depuis `v1+…+v5`.

Vérifié sur le log B : égalité sur les 53 fenêtres (dont les 2 pleines,
56 056 / 59 441 draws), `d_unk` = draws partout, `dus_unk = total_us` partout.
Agrégat : 1 628 071 draws / 3 180 images, **14,608 ms/image** de draw CPU,
dont **7,345 ms/image** pour `v1+v2` (55–60 % des draws, **50,3 %** du temps).

## 2. Manque : l'invisibilité, pas le temps

Un draw <64 sommets peut couvrir l'écran : la taille seule ne prouve rien.
Il manque une mesure directe (test géométrique hors-frustum, aire écran).
Le proxy `w` clip-space du 1er sommet est mort (`d_unk = 100 %` : `w≤0`/
non fini/VP nulles), donc aucune stratification par éloignement — la marge
`v1+v2` franchit le seuil de proposition, mais frustumcull exige un test
géométrique explicite, jamais le proxy `w`.

## 3. Scénarios et ≥3 vb

| Scénario | Gain | ≥3 vb modèle (`VB-SAVING-SIM`, estimé) |
|---|---:|---|
| (a) moitié hors-champ | **3,6 ms/img** | ~35–50 % (manches A/A1) — insuffisant |
| (b) tous hors-champ | **7,3 ms/img** | ~2–5 % — seuil ≤5 % atteint sur A |

Seuil « ≥3 vb ≤5 % » : ~9–16 ms requis selon manche (`VB-SAVING-SIM`) ;
7,3 ms seul ne suffit pas sur A1. Cumul leviers connus (~5,5 ms) + 7,3 ms
≈ 12,8 ms — sans bundles, le `record` 17,7 ms reste le mur.

## Conclusion

Piste image identique la plus prometteuse **si** la mesure de distance est
corrigée (`drawgroups-fix`) et le hors-frustum prouvé géométriquement.
Sinon : piste visuelle (LOD/fréquence), arbitrée produit.
