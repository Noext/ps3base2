# Le refus de SPU est ce qui sauve R&C 2, et pourquoi ce n'est pas la bonne réponse

Date : 2026-12-09 (tour 5, suite). Branche `spurs-rc2`, rebasée sur `b95611e1`.

## L'expérience

Le refus (`CELL_EBUSY`) rend le second groupe SPURS impossible et R&C 2 vit 54 s. Comme c'est
un écart avec la console *et* qu'un titre peut ne pas s'en remettre, j'ai essayé la variante
« donner un autre SPU au lieu de refuser » : le thread demandé obtient le premier SPU libre, le
guest reçoit `CELL_OK`, et les numéros restent uniques.

Résultat, mesuré :

| variante | R&C 2 |
|---|---|
| `CELL_EBUSY` (commit 9a9e9079) | vit 54 s, 0 DMA refusé, aucune exception SPU |
| premier SPU libre, `CELL_OK` | **abandon à 1,33 s**, 19 DMA refusés, `_sys_process_exit(0x8001000c)` |

    spu: thread 'GhettoSpursCellSpursKernel0' asks for SPU 0, taken by 0x100: running it on SPU 5

## Ce que cela dit

Le problème n'est **pas** la collision de numéro : c'est le **groupe `GhettoSpurs` lui-même**,
dont le noyau qui tourne produit des DMA impossibles. Lui refuser un SPU l'empêche de tourner et
masque le défaut ; lui en donner un autre le laisse tourner et le défaut réapparaît. La
correction d'honnêteté est donc en amont : comprendre ce que ce second groupe attend (son image
de noyau, sa politique, son jeu de travail), pas le numéroter autrement.

## Minecraft

Vérification demandée : le refus exclusif ne casse pas Minecraft.

- MC ne demande **jamais** un SPU déjà pris : aucune ligne `asks for SPU` n'apparaît dans un run
  de 40 s, avec ni sans la correction. La modification est donc **inerte** pour lui ;
- MC construit depuis ce worktree (lift 22 684 fonctions, `bin/mc/mc.elf`, disque BLES01976 monté)
  démarre, passe `cellGameBootCheck type 1 CATEGORY 'DG'`, puis **segfault à ~9 s**, avec et sans
  la correction (même point, même délai). C'est donc un autre sujet — cette construction ad hoc
  n'a pas les natifs SPU (`out2/gen/spu` vide) et n'est pas la construction de référence de
  l'équipe.
