# BASE-REPL — répliques de la base vanilla

Répliques appariées de `76ae9448` (commits vides, arbre identique `a7b3d113`), bâties par `ps3-build-gta` :

| rôle | build-id | md5 | taille |
|---|---|---|---|
| A | `gta-d2bac1f32b5f-e3b0c4` | `ffc67969eb66d2ca45590277549ceded` | 71 956 480 |
| B | `gta-f882bc03603b-e3b0c4` | `ccdee11a6f348e259de4f3539b130cf8` | 71 956 480 |

`.text` : `90ae4461f8838ccd05839817f5b4b3d0` (A = B, 17 octets de différence : id + en-tête PE). La base `gta-76ae94483762-e3b0c4` a `.text` `e2cc63e75cdaefc916c4a7afda57a95d` : **différent**, car `/w/lift/out-gta/ppu` a été régénéré à 21:54, après son build de 21:03.

Plan ABAB : A, variante, B, variante, A, variante… (3 runs/bras min). A/B = ces répliques ; jamais le build de 21:03.
