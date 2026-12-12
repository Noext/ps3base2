# RenderQueue — pourquoi `0x570d4` tourne à vide

## Chaîne d'appel

Thread `0x1000008` (log L520, entrée OPD `0x7510e0`) → `0x1ac18` →
`0x570d4`. Aucun `bl 0x570d4` : enregistré une fois (OPD `0x752c30` @`0x57d00`,
L73391, passé à `0x1a90c`). C'est la boucle principale du thread.

## Boucle et flag

`0x570d4` tourne tant que l'octet `0x7e458c` vaut 0 (`lbz` @`0x57104` L72624,
retest @`0x57270` L72715 ; `bf 2` sort vers `0x5727c` si ≠0). Corps :
`0x56eec` draine un ring (tête obj+652, queue obj+660 ; dispatch `bcctrl`
@`0x56fbc` L72542) et retourne 1 si ≥1 item dépêché, 0 sinon. Si `r30=0`
(test @`0x57258` L72709) : `0x1a6f4` = yield (syscall 43) + usleep(arg+100)
(L10564-74), soit 130µs, LR `0x57268`. Sinon reboucle sans dormir.

Une seule écriture du flag dans l'ELF : `stb 1` @`0x57d64` (L73416) dans
`0x57d34`, gardée par obj+636==0. Or `0x5733c` pose obj+636=1 à l'init
(token @`0x57358` L72773, seul store sur 636) et rien ne le repasse à 0 ;
aucune constante `0x7e458c` dans le binaire. Le flag reste à 0 (BSS) toute
la session : `0x57d34` ne libère plus que le ring (L73429-36). Thread vivant
jusqu'à la fin du log ⇒ sortie @`0x5727c` jamais prise.

## Kick, ~1×/flip

`0x629220` (OPD `0x77b558` @`0x629734`, L1598104, aucun `bl` direct —
callback via table). Après gate `0x6288c4` : `0x482a5c(22)`/`(25)` = stubs
d'init (`0x482b7c` ; `0x482ca4`→`0x629144` = `blr` vide), puis `0x57a70`
(submit : opcode 51 @obj+668 L73291, compteurs atomiques) et `0x57d34`
@`0x629428`, attente `0x1a108`, fanion vblank en usleep(1000µs).

## Verdict : (a)

Attente du prochain travail posté par le jeu, file vide — pas d'attente GPU :
aucun registre RSX ni compteur FIFO lu dans `0x570d4`/`0x56eec`. Seul
compteur-contre-compteur du thread : le site `0x19028` (différence ≤1,
usleep30 direct @`0x19050` L9115), médiane 0ms/trame. Latence de réveil
bornée par le tick hôte ~1ms (130µs demandés, médiane 960µs) : gain
≈0,5ms/trame médian (RENDERQUEUE-TIMELINE.md) ; les 34,7ms/trame à
`0x57268` chevauchent le travail des autres threads, elles ne le retardent pas.
