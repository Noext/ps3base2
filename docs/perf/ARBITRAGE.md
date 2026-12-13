# Arbitrage performance

Objectif : 30 fps stables, ≤5 % d'images ≥3 vb. Manque : 9–16 ms/image.

**Prouvé.** `pipecache` : −1,83 ms/image ; max 581→180 ms, p99,9 172→139 ms, pixel inchangé.

**Nul mesuré.** `mirror-lite` : 15,0 vs 14,3 µs/draw, clé 99 % — RADV ne transfère pas sur D3D12. `unifone` : Δ nul. `counterbatch` : ~15 M d'updates sauvées, Δ inclut 0. `nopace` : +37 pts brut, neutre à charge égale. `finishgate` : perte +4,06 ms [3,05 ; 5,02].

**Reste, image identique.** `stageu-lite` : 1–2 ms espérés. `frustumcull` : 1–2 ms nets si 5–15 % hors champ, preuve pixel à faire. `winlite` : 0,3–0,9 ms. `residprobes` : 0,15–0,3 ms.

**Total : 4–6 ms contre 9–16 requis.** Charge : même DLL, ≥3 vb 24→58 % selon draws/image.

## Options

1. **Retirer 10–30 % de draws visibles.** Joueur : écran plus pauvre, pop-in. Coût : code faible, qualité sacrifiée ; seul levier direct.
2. **Architecture.** Joueur : rien si ça marche. Coût : gros chantier, gain incertain (2–5 ms multithread, bundles fermés).
3. **Réviser la cible.** Joueur : 30 fps souples, micro-saccades rares. Coût : visuel nul, renoncement au strict.

## Recommandation

**Option 3 maintenant** + livrer `pipecache`, finir `stageu-lite`/`frustumcull`. Seul combo crédible sans image sacrifiée ni refonte au gain non prouvé. Dès votre oui : livraison `pipecache`, mesures ABBA à charge fixée, cible verrouillée.

- [ ] Retrait de draws visibles 10–30 % (seuil : ____)
- [ ] Chantier architecture financé
- [ ] Cible révisée : 30 fps souples / ≤5 % d'images lentes
