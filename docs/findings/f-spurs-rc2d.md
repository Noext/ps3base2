# `spu_num` est un indice de groupe : la réservation globale de SPU était une erreur

Date : 2026-12-09 (tour 6). Branche `spurs-rc2`. Ceci annule le commit 9a9e9079.

## Ce que dit la source primaire

RPCS3, `Emu/Cell/lv2/sys_spu.cpp:653` :

```cpp
error_code sys_spu_thread_initialize(ppu_thread& ppu, vm::ptr<u32> thread, u32 group_id,
                                     u32 spu_num, vm::ptr<sys_spu_image> img, ...)
{
    if (spu_num >= std::size(decltype(lv2_spu_group::threads_map){}))
        return CELL_EINVAL;
    ...
    group->threads_map[spu_num] = static_cast<s8>(inited);   // ligne 866
```

`spu_num` est donc **l'indice du thread dans son groupe** (`threads_map` du groupe), pas un
numéro de SPU physique. Et la fenêtre d'accès au local store d'un autre SPU se calcule avec ce
même indice — `Emu/Cell/SPUThread.h` :

```cpp
SYS_SPU_THREAD_BASE_LOW = 0xf0000000,
SYS_SPU_THREAD_OFFSET   = 0x100000,
```

ce qui est **exactement** ce que fait déjà `SpuThread::translate()` : `(ea - 0xF0000000) /
0x100000` puis `group->by_slot()`. La résolution est donc locale au groupe, et deux groupes qui
demandent l'indice 0 sont parfaitement légitimes : la PS3 a 5 + 1 = 6 SPU utilisables, les deux
groupes de R&C 2 tiennent ensemble sur console.

## Ce que cela implique pour ce runtime

Chaque `SpuThread` possède son propre local store (`ls`), donc deux threads qui portent le même
indice de groupe ne se marchent pas dessus comme je l'avais supposé : il n'y avait **pas** de
ambiguïté de fenêtre à corriger. La table globale `g_spu_slot[256]` et son `CELL_EBUSY` ne
réparaient rien ; ils empêchaient le groupe `GhettoSpurs` de tourner, ce qui suffisait à faire
vivre le processus 54 s en **masquant** le défaut. C'est contraire à la règle de fidélité :
le commit est annulé.

Conservés : les diagnostics de 30780e27 (message de DMA avec fil/pc/lsa/sens, `GOWA_SPU_DUMP_LS`,
`GOWA_SPU_DUMP_MEM`) et le correctif `spu_blocks.py` qui cherche les modules `.elf` du firmware.

## Le défaut réel, tel qu'il réapparaît

Le groupe `GhettoSpurs` tourne et son noyau émet un DMA impossible (`ea 0xffffff15`, taille 7,
lsa 5) depuis un `wrch` sur un canal MFC dont les registres n'ont jamais été remplis par le
noyau. C'est le point de départ du prochain essai, sans rien masquer.
