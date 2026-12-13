# MICRO-STACK — somme des petits leviers

Neuf leviers, un seul prouvé. Les autres sont des bornes de poste ou des espérances de build, jamais mesurés en session Xbox ; `vslots2` est gelé après un BA défavorable, son 1,47 ne compte donc pas en réaliste (`FROZEN-LEVERS.md`).

| Levier | ms/image | Statut |
|---|---:|---|
| `pipecache` | 1,83 | **Prouvé** |
| `stageu-lite` | 1–2 | Estimé, en build |
| `winlite` | 0,3–0,9 | Estimé, en build |
| `residprobes` | 0,15–0,3 | Estimé, en build |
| `frustumcull` | 1–2 | Estimé, sous preuve pixel |
| `texmemo2` | 1,24 | Estimé, non mesuré |
| `vslots2` | 1,47 | Gelé — BA défavorable |
| `bindmemo` | 0,38 | Estimé, non mesuré |
| `ringbatch` | ~1,5 | Estimé, non mesuré |

## Cumul

Brut : **8,9 ms** en bas de fourchette, **11,6 ms** en haut. Réaliste (`vslots2` exclu) : **7,4–10,2 ms**, avant chevauchement `stageu-lite`/`winlite`/`residprobes` dans le même chemin `record`. Contre 9–16 ms requis : le réaliste ne ferme même pas le bas ; l'optimiste brut n'atteint que la zone basse. Le jalon reste hors d'atteinte en image identique.

## Coût en sessions

Tout levier <2 ms exige un fair-ABBA de 960 s (16 min), BA interdit sous 2 ms. Sept à mesurer = **7 sessions**, plus la preuve pixel de `frustumcull` : 8 au mieux. Les invalidations sont fréquentes (`pipecache` ABBA invalidé, `aa-abba` non concluant) : compter 10–14 sessions. À 1–2 créneaux/heure : **5–14 heures de créneaux**.

## Choix

Ne pas tout mesurer. Retenir les 3 plus rentables — `stageu-lite` (lot isolé), `ringbatch` et `texmemo2` (prêts, sans preuve pixel) : 3 créneaux, **5,8–6,8 ms** avec `pipecache`. Assumer 0 pour le reste : `winlite`/`residprobes` chevauchent `stageu-lite`, `bindmemo` est sous le seuil, `frustumcull` attend sa preuve, `vslots2` est gelé. Si ces trois mesurent nul, comme `unifone` et `mirror-lite`, les six autres ne combleront pas l'écart : arrêter et arbitrer.
