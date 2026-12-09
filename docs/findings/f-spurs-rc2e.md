# SPURS/GhettoSpurs : le curseur de reprise des listes MFC sautait des éléments

Date : 2026-12-09 (tour 12). Branche `spurs-rc2`, par-dessus `acf1f715`.

## Le défaut

`SpuThread::run_list` (runtime/src/spu/thread.cpp) sauvegardait, à un stall-and-notify :

    resume.list = list + (elem_index + 1) * 8

alors que `list` avait **déjà** été avancé après l'élément notifié. RPCS3 reprend à
`item_ptr` après `item_ptr++` (SPUThread.cpp:3455-3475 : `args.eal = item_ptr - ls`),
donc `resume.list = list` tout court. Le terme ajouté sautait `(elem_index+1)` éléments
à **chaque** reprise.

## La preuve (R&C 2, noyau GhettoSpurs, tag 5)

- liste de 2 éléments lancée en `LS 0x1540` (`[0x1540]=80000000/0`, notify+size 0), stallée
  après le 1er élément : `list=0x1548`, `elem_index=1` → ancien curseur `0x1548+16=0x1558` ;
- à `0x1550` vit un bloc de 16 octets **maintenu par le noyau** (store en `pc 0x00a34`,
  `PS3BASE_SPU_LS_WATCH=1558`) dont la seconde moitié est `size=7, ea=0xffffff15` puis `7, 7` ;
- le walker reprenait donc *dans* ce bloc et émettait `ea 0xffffff15 taille 7` à chaque ack
  (`pc 0x02350`), jusqu'à l'exception SPU et `_sys_process_exit(0x8001000c)` à ~1,3 s.

Diagnostics ajoutés (lecture seule, gardés par env, aucun changement de comportement) :
`PS3BASE_SPU_LIST_ELEMS` (LAUNCH/RESUME : éléments relus dans le LS) et
`PS3BASE_SPU_LS_WATCH=<addr>` (stores LS touchant l'adresse, avec le vrai pc de l'op —
threadé dans `store_ls`, car `c.pc` n'est rafraîchi qu'aux branches en code généré).

## Mesuré avant / après (même titre, même bac)

| | avant | après |
|---|---|---|
| reprise tag 5 | `list 0x01558`, élément `7/ffffff15` | `list 0x01548`, élément `0/0` |
| DMA refusés / exceptions SPU | 2 + abandon à 1,23 s | **0 / 0** |
| durée du processus | ~1,3 s | **30 s** (fin sur le timeout du test) |
| images présentées | — | **flip 1021 en 28 s** |

Il ne reste que des `import: unimplemented` bénins déjà connus (cellSsl/cellHttp/sceNp*,
`cellGameGetParamInt`). L'écran reste noir (`draw 0.1%`, paquets `flip` à 95 %) : le moteur
présente, il ne dessine pas encore — c'est le prochain point, distinct de celui-ci.
