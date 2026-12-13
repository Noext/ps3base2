# FRUSTUM-CEILING — part hors-champ plausible en GTA (analyse, aucun run)

~1000 draws/image, `v1+v2` 59,6 % <64 sommets (marge exacte) — mais petit ≠ hors-champ, et distance `d_unk` = 100 % : aucune jonction petit∩lointain mesurée. Un moteur open-world cull déjà avant l’émission RSX ; les draws reçus sont surtout dans le champ. Résidu vraiment hors-frustum : **5–15 %** (défense ~10 %, plafond dur ~20 %). Les 30–50 % supposés contredisent ce cull amont.

30 % → 3,7 ms, 50 % → 6,2 ms (~0,12 ms/point). À 10 % : ~1,2 ms brut, **net ≈0–1 ms** (coût du test, `p*` ≈3–12 %). Avec `mirror-lite` (1–2 ms recalculé) : **2–3 ms ≪ besoin 9–16 ms**. Même à 50 % : 5,9–8,2 ms <9.

| `skipped/tested` | `frustumcull` | + `mirror-lite` | ≤5 % ? |
|---:|---:|---:|---|
| 5–10 % | 0,6–1,2 ms | 1,6–3,2 ms | Non ≪ |
| 20 % | ~2,4 ms | 3,4–4,4 ms | Non |
| 30 % | 3,7 ms | 4,7–5,7 ms | Non |
| 40–50 % | 4,9–6,2 ms | 5,9–8,2 ms | Non (<9) |

Seul ou avec `mirror-lite`, `frustumcull` **n’atteint pas ≤5 %** aux valeurs plausibles ; à 30–50 % il réduit sans conclure. Il ne conclut que si `skipped ≥40–50 %` mesuré + pixel 200 paires identiques. Au mieux ~1 ms net à 10 % : levier partiel, pas un chemin vers le jalon.

Aucune donnée existante ne borne le hors-champ (drawgroups sans distance, totaux `frames.bin`, zéro `frustumcull:` archivé). Seul le test géométrique tranche : une fenêtre de 60 presents (`tested/skipped/us`) avant session vblanks. Abandon : `skipped/tested <10 %` (≥3 fenêtres) ou `us/tested >1 µs` sans Δ draw ⇒ OFF définitif.
