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
