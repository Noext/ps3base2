# PIPELINE — une trame de retard pour le recouvrement ?

**Verdict : juste, mais pas par une file plus profonde. Gain ≈2,7 ms (max 11) ; ring réinitialisé à chaque acquittement et un seul tampon : risqué, sonde d'abord.**

## Chaîne

`0x7CD558` vaut 0 en jeu (seul le teardown l'écrit) : les `usleep(1100)` de `f_0001b000` ne tournent pas. L'attente est `cellSync2SemaphoreAcquire` (import 81), sémaphore **initialisé à 0** : un rendez-vous, pas un crédit. 84–87 % via `f_00057c34` (B), le reste via `f_00057a70` (A).

`f_00057c34` pose `+657` et attend B ; RenderQueue (`f_000570d4`) draine le ring (`f_00056eec`), rebase, relâche B (`f_0001afd4`). `f_00027300` (native 47 → flip) attend avant d'écrire 47 : trame courante, pas précédente.

## Blocage

1 Mio (~15 trames), mais rebase à chaque acquittement : profondeur utile = un lot. Pas une taille : le protocole ; FIFO (4 Mio) et presenter (2 images) ne bornent pas.

## Gain, risques

`T = max(33, 32) ≈ 33 ms`. **Latence nulle** si seul le rendez-vous est relâché ; **+38 ms** si la présentation décale d'une image. Risque : les 162 flips n'utilisent que **buffer 0** — N+1 écraserait la surface ; plus le ring réécrit en lecture.

## Première mesure

Sonde HLE sur `cellSync2SemaphoreAcquire` : durée, `lr` appelant, `commit-read`. `>0` et 1 attente/trame de 2–5 ms ⇒ barrage de fin de trame ; `==0` et attentes de 60–130 µs ⇒ quantum du poll RenderQueue, sans latence.

| variante | T (ms) | attente | latence | risque |
|---|---:|---:|---:|---|
| actuel | 38,3 | 2,7–5,0 | 0 | — |
| rendez-vous relâché | 33–34 | ~0 | 0 | ring + 1 tampon |
| présentation +1 trame | 33–34 | ~0 | +38 ms | tearing si 1 tampon |
| quantum poll | 33–35 | ↓ | 0 | CPU |
