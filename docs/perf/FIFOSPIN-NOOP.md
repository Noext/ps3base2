# FIFOSPIN-NOOP — session fifospin-hist-0214 (13 déc. 02:36–02:43)

**Verdict : inopérant par construction sur Xbox, retiré de la file.**

Manche B (`fifospin-hist-0214`, 2,58 M draws / 4 201 flips) :
71 fenêtres `fifospin: spins=0 sleeps=0`, aucune non nulle.
Cause dans `3533c6b7` (`rsx.cpp`, cas `0x102`) : la branche
`hooks::fps_unlock_active()` — vraie par défaut, `GOWA_FPS_UNLOCK=1`
confirmé au log — fait `sleep_until_ns(next_flip)` puis `return`,
**avant** le bloc spin sur `pending_flip`. Boucle jamais exécutée ;
compteurs (`flip_done`) à 0. Le repli compterait des `sleeps` :
zéro partout = code mort, pas échéance manquée.

`EXIT=1` : manche A témoin bloquée au menu (30 000 draws / 1 561 flips
figés, nav 5→10) → abort script « monde non atteint manche A »,
restauration prouvée. Manche B seule valide, aucun A/B.

Correctif éventuel (seulement si `nopace` échoue) : spin recâblé dans
la branche fps-unlock (`sleep_until_ns(next_flip−1 ms)` puis pause).
En l'état : ne pas relancer.
