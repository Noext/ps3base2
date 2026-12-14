# DOUBLEBUFFER — deux surfaces de flip : le blocage tombe

**Verdict : le jeu déclare deux buffers et alterne les flips 0/1. Le pipeline deux trames est faisable ; le « buffer 0 » est un artefact de décodage.**

## Déclaré

Deux appels `cellGcmSetDisplayBuffer`, ids 0 et 1 (gowa-runA.log:177-178), à `0x0` et `0x384000` : une surface 1280×720×4 d'écart. Un site, gta_000.cpp:10102, en boucle sur l'id.

## Alterné

gta_000.cpp:10801-10810 et 12091-12095 : `id = mem[0x7CBE9C] & 0xff` → `_cellGcmSetFlipCommand(ctxt, id)` → `mem[0x7CBE9C] = (id+1)&1`. f_00055a80 (gta_002.cpp:24529) indexe des records de 60 octets par id.

## Pourquoi les logs mentent

Le runtime présente sur GCM_FLIP_HEAD (0xE920/0xE924, rsx.cpp:421), qui ne porte pas d'id ; `buffer = (v & 0x80000000) ? (v & 0xF) : 0` force 0. Le vrai flip est GCM_FLIP_COMMAND (0xFEAC), argument = id (gcm_enums.h:829 ; cellGcmSys.cpp:629) : absent de `runtime/src`.

## Gain

| étape | T (ms) |
|---|---:|
| stackop actuel | 38,3 |
| rendez-vous retiré | 35,4 |
| + bindless40 + usleep (−2,8) | 32,6 |

Prérequis : décoder 0xFEAC, présenter N pendant que N+1 rend dans l'autre surface.
