# WAITFAST — le poll 1100 µs de `f_0001b000`

`gta-142bc3da091d-e3b0c4` · md5 `3bbac528…` · 74 670 080 o

**Boucle.** Les deux boucles de `f_0001b000` (gta_000.cpp) lisent l'octet
**0x7CD558** (8192000−10920 ; le brief écrit 0x7CCD58) ; tant qu'il est **non
nul** : yield 43 et `usleep(1100)` (141), reprises 0x1b02c/0x1b038 et
0x1b06c/0x1b078. Sortie à 0, puis `cellSync2SemaphoreAcquire` (import 81).

**Poseur.** Un seul écrivain : `f_0001a734` écrit 1, chemin de teardown (import
115 `sys_process_exit`). Rien ne le remet à 0 : le drapeau lit 0 en jeu, les
boucles ne tournent pas.

**Changement.** `hooks::usleep_shim` remplace la durée **seulement** si
`us == 1100` et reprise 0x1b038/0x1b078 : 50 µs. `GOWA_WAITFAST=0` rend 1100.

**Gain.** Nul si la boucle n'est pas atteinte ; plafond = la part 141 (4,5 % =
1,8 ms), pas 6,6 ms : les 16,6 % purs de 0x1b000 sont l'acquire.

**Risque.** CPU gaspillé si le poll se resserre ; image en retard sinon.

**Run.** p50 contre `stackop-2600` (38,3 ms) ; ≥60/min ≤ 10 ; `cpu_main_ms` ≤ 94 %.
