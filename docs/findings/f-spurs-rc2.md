# SPURS sur R&C 2 : deux groupes ne peuvent pas tenir le même SPU

Date : 2026-12-09. Branche `spurs-rc2`. Mesures dans le bac `ps3-port-rc2-data`
(port R&C 2, données montées dans le VFS).

## Le défaut

`sys_spu_thread_initialize` prend en troisième argument le numéro de **SPU physique** et
vérifiait seulement que ce numéro était libre *dans le groupe* (`g->by_slot`). Deux groupes
pouvaient donc se voir attribuer le SPU 0, ce qu'aucune console n'aurait permis : le second
appel doit rendre `CELL_EBUSY` et libsre redemande un autre SPU.

Mesuré sur R&C 2 :

    group_create 'MainSpursCellSpursKernelGroup'  num 5 -> slots 0..4
    group_create 'GhettoSpursCellSpursKernelGroup' num 1 -> slot 0  (conflit)

Tout ce qui est indexé par slot devenait ambigu, d'abord la fenêtre SPU de
`SpuThread::translate()` (`0xF0000000 + slot * 0x100000`, résolue par `group->by_slot`) : un
DMA visant le local store d'un noyau pouvait atterrir dans celui d'un autre, ce qui explique
que le contenu du local store à `0x2350` ne soit plus celui du bloc compilé qui s'y exécutait
(le noyau fautif émettait bien un `wrch` sur un canal MFC avec des registres jamais remplis).

## La correction

Une table globale `g_spu_slot[256]` : le numéro est réservé à l'initialisation (et rendu à la
destruction du groupe), et un conflit rend `CELL_EBUSY` en le disant dans le journal. C'est le
comportement de la console ; c'est à libsre de redemander un SPU.

## Mesuré avant / après

| | avant | après |
|---|---|---|
| conflit de SPU signalé | aucun | `thread 'GhettoSpursCellSpursKernel0' asks for SPU 0, taken by 0x100: CELL_EBUSY` |
| DMA vers une fenêtre impossible | 58 à 64 | **0** |
| `raised SPU exception 0x53505553` | oui, à ~1,3 s | **non** |
| `_sys_process_exit(0x8001000c)` | oui | **non** |
| durée du processus | ~1,3 s | **54 s** (fin sur le délai du test) |

Le port ne meurt plus. Il ne dessine pas encore : `rsx: fifo 5s: busy 100.0%, draw 0.0%, flip
0.0%`, 0 image présentée, écran noir. Le processus continue donc à tourner avec SPURS vivant et
attend quelque chose d'autre — c'est le prochain point à établir.
