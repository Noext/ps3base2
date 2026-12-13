# Si le jalon ≤5 % est impossible — plan de repli

**État.** Cumul réaliste sans écart visuel : 3–6 ms, contre 9–16 ms requises pour ≤5 % d'images ≥3 vb. `frustumcull` plafonne à 5–15 % de draws, soit 1–2 ms nets. `ringmap` est corrompu ; `record` est incompressible sans refonte.

**Livrable sans risque.** `pipecache` (prouvé) + `mirror-lite`/`stageu-lite` si mesurés pixel-identiques : ~2–4 ms. La médiane s'améliore, le jalon non. Livrable immédiat, sans arbitrage visuel.

**Trois voies.**

a) **`smallcull`/LOD** : retirer 10–30 % de draws visibles. Joueur : fluidité retrouvée, détails lointains dégradés. Coût : accord visuel, preuve pixel différentielle, risque perceptible.

b) **Refonte architecture** (multi-thread) : gain réaliste 1–3 ms, lag 0–7 ms. Joueur : image inchangée, fluidité partielle. Coût : semaines, risque de régression — probablement insuffisant seul.

c) **Cible révisée** : « 0 image ≥50 ms » ou « ≥3 vb ≤20 % ». Joueur : gros à-coups supprimés, ralentissements modérés tolérés. Coût : renégociation du jalon, zéro risque technique.

**Recommandation.** Livrer `pipecache` + `mirror-lite`/`stageu-lite` dès preuve pixel, viser (c), n'autoriser (a) que si l'écart est validé, financer (b) seulement en complément.

**Question pour Maxime :** acceptez-vous (a) l'écart visuel, (b) l'architecture, ou (c) la cible révisée ?
