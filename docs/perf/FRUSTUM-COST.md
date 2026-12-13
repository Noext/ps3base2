# FRUSTUM-COST — coût statique du cull (`96284a9c`, aucun run)

Source : `rsx_renderer.cpp:3925`, après décodage `vdata[]`, une fois par
**draw testé**. Boucle sur les **entrées d'index** (avec répétitions : ~3×
`vcount` en liste), pas les sommets uniques. Par entrée (`vmin≤iv≤vmax`,
rebiais `iv−vmin`) : 4 loads, **4×DP4 = 28 FMA** si `pos_matrix`
(`c264..c267`, copie directe sinon), 7 comparaisons, 6 tests. ≈45 ops
scalaires branchues (~15–120 ns/entrée). Sorties tôt (`w≤0` ou 6 plans
morts) : un draw visible ne coûte que ~1–4 entrées ; un draw cullé paie
le balayage complet. Risque nul : rejet seulement si tous les sommets
indexés violent le même plan à `w>0` ; zéro sommet ⇒ aucun rejet.
`vmin≠0` et index non contigus gérés ; `vdata` déjà chaud.

| cas | balayées | coût |
|---|---|---|
| visible (sortie tôt) | 1–4 | **0,2–0,5 µs/draw** |
| cullé, `vcount`≈86 | 258 (complet) | **~8 µs** (4–15) |
| cullé, `vcount`=1024 | 3072 | **~90 µs** (46–184) |
| image, 400–1000 draws, 10 % cullés | — | **0,4–1,0 ms/image** |
| plafond (`vcount`≤2²⁰ `:3567`, `n_idx` non borné) | ~100 k | **~3 ms/draw** max |

**Équilibre** : gain nul si `p·A = p·C_complet+(1−p)·C_tôt`, `A` = coût
évité/draw sauté (pipeline+record+mirror ; binds déjà faits, ~15–50 µs
chaud, `progress.md:1480`). `p*` ≈ **3 %** (central) à **9–12 %**
(pessimiste). À 5 % cullés : net ≈ nul en régime chaud ; franc à ≥20 %.

**Abandon** : `skipped/tested` < **10 %** sur ≥3 fenêtres de 60 presents
(compteurs `:5972`), ou `us/tested` > 1 µs sans Δ draw ms ⇒ OFF définitif.
