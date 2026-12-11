# SPURS sur R&C 2 : où le moteur s'arrête maintenant

Date : 2026-12-09 (tour 5). Branche `spurs-rc2`. Port R&C 2 dans le bac
`ps3-port-rc2-data`. Le blocage SPURS de départ est corrigé (commit 9a9e9079 : un SPU est un
local store, deux groupes ne peuvent pas tenir le même numéro). Le processus vit maintenant
54 s au lieu de 1,3 s.

## Mesure 1 — ce n'est pas un blocage PPU

Échantillonnage de `/proc/<pid>/task/*/stat` sur 3 s, 9 s après le démarrage : 37 threads,
**208 % d'un cœur au total**, dont

| thread | cpu |
|---|---|
| SPU 0..4 MainSpurs | 33 à 50 % chacun |
| RSX FIFO | 2,0 % |
| Window | 3,3 % |

**Aucun thread PPU ne consomme de CPU** : le jeu attend, il ne tourne pas en rond.

## Mesure 2 — les noyaux SPU n'avancent pas

`GOWA_BLACKBOX=1` puis `touch work/blackbox.req` (le fichier doit être dans le répertoire de
travail du processus, c'est-à-dire `work/`, pas la racine du port) déclenche un vidage d'état à
chaud. À 9,4 s :

    status: spu 0x100 'MainSpursCellSpursKernel0' pc 0x011ac ie 0 srr0 0x00000 insns 5120
            mask 0x400 events 0x0 raddr 0x01a...
    status:    hot pcs (count@addr dec): 251@0 3@4416 1@5056 1@4544

Les cinq noyaux sont dans le même état : **5 000 à 8 000 instructions exécutées en 9 s** alors
qu'ils brûlent 200 % de CPU, `events 0x0`, `ie 0`, et 250 échantillons sur 251 à l'adresse 0.
Un noyau qui tourne vraiment en exécuterait des millions. Ils sont donc **bloqués dans une
instruction, côté hôte** — très probablement une lecture de canal bloquante (`rdch`/`rchcnt`)
dont l'attente ne se réveille jamais.

C'est cohérent avec le reste : l'instance SPURS dit `spuIdling 0x1f` (les cinq noyaux « inactifs »)
pendant 22 s, aucune charge de travail n'est distribuée, et le jeu attend son ordonnanceur.

## Prochain pas

`read_channel_impl()` (runtime/src/spu/thread.cpp:510) et son attente : trouver pourquoi un
noyau qui attend un événement ne se réveille pas quand l'événement arrive (mailbox, `ch 0`,
`ch 1`, ou le canal de signalement utilisé par SPURS), et le prouver par le compteur `insns`
qui doit enfin monter.

## Mesure 3 — le thread principal n'est pas bloqué, il cadence

Le même vidage donne l'état de chaque thread PPU (`status: ppu ... blocked in <syscall> ...`).

    status: ppu 0x1000000 'main_thread' blocked in 141 (r3 0x2710 r31 0x7c0dd0) syscalls +1234
    status:    top syscalls 141x827
    status:     <- ... clock_nanosleep+0x2a <- host::sleep_us(...)
    status: ppu 0x100000c 'brbDriver'  blocked in 141 syscalls +7622 (7616x)

Le thread principal fait donc **827 `sys_timer_sleep` en 9 s** : il est dans sa boucle de
cadence, il dort entre deux images, et il **ne présente aucune image** (`flip 0.0%`). Les
autres threads sont en attente normale : `MainSpursSpursHdlr0/1` (130/178), `_gcm_intr_thread`
(130), les `fios` (113), `brbDriver` (141 en boucle lui aussi).

Deux threads `GameContent` démarrent à 1,07 s et sortent immédiatement avec 0x0 — à vérifier,
c'est peut-être la tâche de chargement dont la boucle attend le résultat.

Le diagnostic change de nature : le moteur n'est pas bloqué dans un verrou, il tourne sa boucle
sans rien dessiner. Le prochain pas est ce que la boucle attend avant de présenter (charge,
`cellGcm*`, état de boot).
