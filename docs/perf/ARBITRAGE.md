# Arbitrage performance

Objectif : 30 images par seconde stables, au plus 5 % d'images trop lentes. Manque à combler : 11,6 ms par image, à charge fixe.

**La leçon des chiffres.** Baisser le coût du dessin ne comble pas le manque. `mirror-lite` enlève 4,29 ms de dessin, mais 1,95 ms d'image seulement. Pour le jalon, il faudrait environ 25 ms de dessin enlevé — plus que le dessin moyen (23,5 ms). Cette voie est close à elle seule.

**Acquis à garder.** `mirror-lite` (gain réel, insuffisant seul) et `pipecache` (coupe les pires cas : 581 → 180 ms). Ils restent, sans promesse de jalon.

**Où sont les images lentes ?** 61 % attendent l'affichage (attente médiane 39,1 ms), 39 % travaillent trop. 84 % sont des pics isolés, sans dérive. Le démarrage ne coûte presque rien.

## Options

1. **Attaquer l'affichage et les pics isolés.** Piste nouvelle : espoir réel, non prouvé. Image inchangée si ça marche.
2. **Retirer des éléments visibles.** Gain plausible, écart visuel à assumer et à valider.
3. **Réviser la cible** : part d'images lentes tolérée ou rythme visé.

Les micro-optimisations du seul coût de dessin ne mènent plus au jalon.

- [ ] Choisir la piste : affichage/pics, retrait visible, ou cible révisée
- [ ] Garder `mirror-lite` et `pipecache` dans tous les cas
