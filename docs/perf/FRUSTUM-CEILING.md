# FRUSTUM-CEILING — part hors-champ plausible en GTA (analyse, aucun run)

~1000 draws/image, `v1+v2` 59,6 % <64 sommets (marge exacte) — mais petit ≠ hors-champ, et distance `d_unk` = 100 % : aucune jonction petit∩lointain mesurée. Un moteur open-world cull déjà avant l'émission RSX ; les draws reçus sont surtout dans le champ. Résidu vraiment hors-frustum : **5–15 % plausible** (défense ~10 %, plafond dur ~20 %). Les 30–50 % supposés contredisent ce cull amont.

**Base acquise** : `pipecache` −1,8 + `mirror-lite` −4,5 = **−6,3 ms**. Besoin pour le jalon (`≥3 vb ≤5 %`) : 9–16 ms → **manque 2,7–9,7 ms**. `frustumcull` est le levier décisif : loi linéaire `drawgroups` ~0,12 ms/pt (30 % ≈ 3,7 ms, 50 % ≈ 6,2 ms).

| `skipped/tested` | `frustumcull` net* | Cumul (−6,3) | ≤5 % ? |
|---:|---:|---:|:---|
| 10 % | ~1,0 ms | ~7,3 ms | Non |
| 20 % | ~2,3 ms | ~8,6 ms | Non (<9) |
| 30 % | ~3,5 ms | ~9,8 ms | Bas du besoin ✓ |
| 40 % | ~4,7 ms | ~11,0 ms | Bas ✓, haut (16) non |

\* brut 1,2 / 2,4 / 3,7 / 4,9 ms moins le coût du test (~0,2 ms ; `p*` ≈3–12 %).

**Seuil de bascule** : combler les 2,7 ms du bas du besoin ⇒ `skipped` ≈ **25 % net** (~22 % brut) ; combler les 9,7 ms du haut ⇒ ~78 %, **hors de portée**. Le jalon ne bascule donc que dans le scénario bas (charge ~1000, besoin 9 ms), avec `skipped ≥ ~25 %` mesuré + pixel 200 paires identiques. À 30 % : cumul ~9,8 ms, `≥3 vb` ≤5 % plausible @1000, incertain à charge haute (k=12 → 2,4–7,0 % dans `VB-SAVING-SIM`, modèle estimé) ; effet exact en session.

**Risque** : la fourchette plausible 5–15 % ne donne que 0,6–1,9 ms bruts (cumul ≤8,2 < 9) — le requis (~25 %) est **au-dessus du plafond dur supposé (~20 %)**. Aucune donnée existante ne borne le hors-champ (drawgroups sans distance, totaux `frames.bin`, zéro `frustumcull:` archivé). Seul le test géométrique tranche : une fenêtre de 60 presents (`tested/skipped/us`) avant session vblanks.

Abandon : `skipped/tested <10 %` (≥3 fenêtres) ou `us/tested >1 µs` sans Δ draw ⇒ OFF définitif.
