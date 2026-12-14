# STACKSAVE — usleepfast + bindless40 sur stackop

**Composition.** `stackop` (`a90dda6c` : `-O3` + ppureg, lift régénéré,
`check-ppureg-tree` RC=0) + `usleepfast` (`550e0a4e` : sous 2 ms, attente
active calibrée jusqu'à l'échéance QPC, queue de 500 µs au-delà ; agrégat
`usleep: req_us= got_us=`) + `bindless40` (`35324b71` : textures en fenêtres
de 32, `SetBindGroup` 900 → 10 par image, ligne `bindless: groups= setbg=`).
Cuit, aucun env ; aucun placement, cull, audio ni quantum FIFO. Rendez-vous de
fin de trame **exclu** (avis RENDEZVOUS en attente).

**Prédiction.** 38,3 − 2,2 − 2,5 ≈ **33,6 ms**. `USLEEP-COUNT` ramène le gain
usleep à ~0,3 ms/image : borne haute.

**Critère.** p50 en bande **≤ 34** et **≥ 60 ms/min ≤ 3**. Si la pile ne rend
pas la somme, mesurer chaque moitié (stackop+usleep, stackop+bindless40).

**Preuves.** Rejeu : empreintes par draw identiques sur 4×900 draws, `setbg`
900 → 155 puis 10, `errors=0`, 900/900 draws. usleep : `|got−req|` médian 1 µs
sur 10 000 appels de 130 µs.
