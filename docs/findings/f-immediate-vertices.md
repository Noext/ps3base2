# Soumission immédiate de sommets : les quads du film dessinent enfin

Date : 2026-12-09. Branche `spurs-rc2`.

## Le défaut

Le renderer ne connaissait que trois voies pour construire une liste de sommets :
tableau indexé (`DRAW_INDEX_ARRAY`), tableaux de sommets (`DRAW_ARRAYS`), et
`INLINE_ARRAY`. R&C 2 n'utilise **aucune** des trois pour ses quads de film : il
écrit les attributs de chaque sommet en registres immédiats entre `BEGIN` et `END`,
puis laisse le matériel émettre la primitive.

Mesuré avec `PS3BASE_DRAW_REGS` sur une séquence `BEGIN(prim 8)` :

    0x1510 x4  0x1514 x4  0x1518 x4    (SET_VERTEX_DATA3F_M, attribut 1)
    0x1880 x4  0x1884 x4               (SET_VERTEX_DATA2F_M, attribut 0)
    0x1808 x1                          (END)

21 méthodes, aucune commande de draw. `draw()` arrivait donc avec `g_ranges`,
`g_elements`, `g_inline` vides et sautait à la ligne 2920 — 1170 sauts par run,
et **zéro pixel** à l'écran pendant toute la durée du film.

## Le correctif

Les écritures immédiates d'attributs alimentent désormais une liste de sommets :
un sommet par écriture de la **composante 0** d'un attribut (le titre groupe ses
écritures par attribut — 4 écritures de `SET_VERTEX_DATA3F_M` = 4 sommets), et
`content_begin` → `imm_attr_begin`, composantes suivantes → `imm_attr_store`.
À `END`, les indices sont synthétisés à partir de cette liste et le tirage passe
par la voie existante, chaque attribut prenant sa valeur par sommet (`imv_draw`).

## Mesuré (même titre, même bac, 40-55 s)

| | avant | après |
|---|---|---|
| draws | 2304 (à 42 s) | **3501** (à 42 s) |
| sauts | 2501 | **1304** |
| quads immédiats dessinés | 0 | **4 sommets par quad** (`imv finish: verts 4`) |
| écran | noir | noir |

Les sauts restants (1304) sont une **seconde** séquence `BEGIN(prim 8)/END` par
image, celle qui ne porte aucun attribut (`verts 0`) : elle n'a rien à dessiner,
c'est un état, pas un bug.

## Ce qui reste

Les quads passent, mais `texture hash 0.0 per frame`, `uploads 2` pour tout le
run : l'image du film n'atteint jamais une texture. Le prochain point est donc
l'envoi des images Bink décodées vers le RSX, pas la géométrie.

## Sondes ajoutées (lecture seule, gardées par variables d'environnement)

- `PS3BASE_DRAW_SKIP_LOG` : nomme ce qui était vide à un tirage sauté
  (`prim`, `topo`, `ranges`, `elements`, `inline`, `indexed`, `raw`, `imv`) ;
- `PS3BASE_DRAW_REGS` : histogramme des méthodes écrites entre `BEGIN` et `END` ;
- `PS3BASE_IMV_LOG` : nombre de sommets immédiats accumulés par séquence.
