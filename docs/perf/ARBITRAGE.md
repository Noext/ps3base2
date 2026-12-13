# Arbitrage performance

Objectif : 30 images par seconde stables, au plus 5 % d'images trop lentes. Manque à combler : 11,6 ms par image, à charge fixe.

**La leçon des chiffres.** Baisser le coût du dessin ne comble pas le manque. `mirror-lite` enlève 4,29 ms de dessin, mais 1,95 ms d'image seulement. Pour le jalon, il faudrait environ 25 ms de dessin enlevé — plus que le dessin moyen (23,5 ms). Cette voie est close à elle seule.

**Acquis prouvé.** `mirror-lite` seul (draw −4,29 ms, gap −1,95 ms ; ≥3 vb apparié 26,0→12,7 %) : gain réel, insuffisant seul. `pipecache` fonctionne mécaniquement (préchargement, ~0 création en jeu) mais son effet n'a pas été démontré à charge égale en poolé (`PIPECACHE-REVISED` : Δgap apparié −0,25 ms nul, ajusté @1000 dégradé à ≥20 s — à refaire) : livrable sans risque, 0 ms compté au budget. Le « 581→180 ms » publié compare A poolé à B1 seul (B poolé 198 ms, pic A1 isolé). Sans promesse de jalon.

**Où sont les images lentes ?** 61 % attendent l'affichage (attente médiane 39,1 ms), 39 % travaillent trop. 84 % sont des pics isolés, sans dérive. Le démarrage ne coûte presque rien.

## Options

1. **Attaquer l'affichage et les pics isolés.** Piste nouvelle : espoir réel, non prouvé. Image inchangée si ça marche.
2. **Retirer des éléments visibles.** Gain plausible, écart visuel à assumer et à valider.
3. **Réviser la cible** : part d'images lentes tolérée ou rythme visé.

Les micro-optimisations du seul coût de dessin ne mènent plus au jalon.

- [ ] Choisir la piste : affichage/pics, retrait visible, ou cible révisée
- [ ] Garder `mirror-lite` (prouvé) dans tous les cas ; `pipecache` livrable sans risque mais 0 ms compté au budget (à refaire)
