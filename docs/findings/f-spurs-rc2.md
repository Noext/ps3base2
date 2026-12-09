# SPURS sur R&C 2 : ce que le runtime dit maintenant, et le premier vrai défaut trouvé

Date : 2026-12-09. Branche `spurs-rc2`, à partir de `discovery-split-interior` (ecc3ae99).
Mesures faites sur le port R&C 2 (`ps3-port-template`), bac 16 cœurs de Harbor.

## Trois corrections, mesurées

### 1. Le message de DMA refusé dit enfin de quoi il parle

`SpuThread::translate()` imprimait `thread 0x200 DMA to unsupported SPU window 0xffffff15
size 0x7` : ni le fil, ni le pc, ni l'adresse locale. Il imprime désormais

    spu: thread 0x200 'GhettoSpursCellSpursKernel0' DMA to unsupported SPU window 0xffffff15
         size 0x7 (pc 0x02350 lsa 0x00005 write 0)

### 2. `GOWA_SPU_DUMP_LS=<dir>` vide l'état du fil fautif

Au **premier** DMA refusé de chaque fil (un noyau fautif répète le même transfert des
milliers de fois), le runtime écrit `<dir>/ls_<id>.bin` (le local store entier, 256 Kio) et
`<dir>/ls_<id>.txt` : fil, pc, lsa, ea, taille, sens, les 128 registres et les 16 mots autour
du pc. `GOWA_SPU_DUMP_MEM=<ea>[,<ea>...]` ajoute `<dir>/mem_<ea>.bin`, 1 Kio de mémoire invitée
à chaque adresse : c'est là qu'on voit le descripteur que le noyau a lu, pas seulement ce qu'il
en a fait.

Mesuré : `ls_512.txt` donne `pc 0x02350`, `r6 = 5` (le lsa), et l'instance SPURS à 0x1abb280
reste saine (`nSpus = 5`, `spuIdling = 0x1f`) — le noyau n'est pas perdu, il calcule une adresse
fausse.

### 3. `spu_blocks.py make` ne cherchait aucun module de firmware

`load_sources()` ne regardait que `<fw>/<nom>.prx`, alors qu'un port généré par ce template
installe ses modules **relocalisés en `.elf`** (`Game/fw/libsre.elf`, ...). Aucun bloc venu du
firmware n'était donc localisé : **160 blocs sur 1 942**, dont l'entrée du noyau SPURS à
`0x818`, qui ne pouvait donc jamais être compilé. Le chargeur accepte maintenant `.prx` **et**
`.elf`, plus tout ce que le dossier contient sous son propre nom.

Mesuré sur R&C 2 : **1 942 blocs, 0 non localisé** (contre 1 782 / 160). Après relift + build
(24 morceaux, 33 s) : **2 051 blocs compilés**, et `GOWA_SPU_STRICT=1` passe enfin `0x818` et
s'arrête sur `0x185c`, c'est-à-dire sur du code jamais capturé — la boucle de couverture
repart.

## Ce que la faute n'est pas

L'instance SPURS de la faute est **`0x1abb280`**, celle du groupe `GhettoSpurs` (1 noyau,
priorité 128), et non `0x1aba280` (le groupe `MainSpurs`, 5 noyaux). Son état est sain au moment
de la faute : `nSpus = 5`, `spuIdling = 0x1f`, `wklEnabled = 0x8000ffff`.

La séquence du noyau fautif est courte : un seul DMA réussi (`get 0x200 octets de 0x01abad80
vers lsa 0x3fb00`, pc 0x01678), puis, 200 ms plus tard, le DMA impossible. Le noyau n'est donc
pas en train de boucler : quelque chose entre ces deux points lui fait calculer une adresse
négative (`0xffffff15` = -0xEB).

## Deux pistes, dans l'ordre

1. **L'instruction `0x14004486` (pc 0x02350) n'est pas dans la table d'opcodes de
   l'interpréteur** (`runtime/src/spu/interpreter.cpp` : entre 0x083 et 0x0C0, seuls 0x081,
   0x082, 0x083, 0x0C0, 0x0C1, 0x0C2 et 0x0C8 sont posés ; 0xA0 tombe sur `op_illegal`). Le
   bloc `0x2350` est compilé (il est au manifeste), donc c'est le compilateur de blocs qui
   exécute ce mot — à vérifier : que fait `aot.cpp` d'un opcode qu'il ne connaît pas ?
2. **`sys_spu_thread_initialize` prend `spu_num` (l'indice DANS le groupe) pour un numéro de
   SPU physique.** L'exclusivité n'est vérifiée que dans le groupe (`g->by_slot`), si bien que
   le noyau du groupe `Ghetto` (1 SPU) tourne sur le « slot 0 », comme le noyau 0 du groupe
   `Main`. Tout ce qui est indexé par slot — les fenêtres SPU de `translate()`
   (`0xF0000000 + slot * 0x100000`), l'affinité, les sondes — devient ambigu.
