# FLIPID — l'id de flip est enfin lu

**Bug.** Le jeu déclare deux buffers (0x0, 0x384000) et alterne 0/1 via
`_cellGcmSetFlipCommand(ctxt, id)`. Le runtime présentait sur `GCM_FLIP_HEAD`
(0xE920/0xE924) et lisait l'id dans le mot de drapeau `0x8000010F` : la quartet
basse vaut 0xF, 15 > 7, donc repli sur `head+0x14`, qui vaut 0 à l'instant du
flip. 67 lignes « flip N (buffer 0) », aucun id1, aucune id1 : on
affichait toujours la même surface.

**Correction.** `gpu/flip_id.h` retient l'id **en mémoire hôte** quand
`GCM_QUEUE` (0xE944) le nomme, présente sur `GCM_FLIP_COMMAND` (0xFEAC, argument
= id) désormais décodé, et n'y présente plus `FLIP_HEAD` quand 0xFEAC existe
(une trame par commande). Ligne 5 s cuitée : `flip: id0= id1= mismatch=`.

**Preuve.** `tests/flip_id.cpp` rejoue les mots FIFO exacts du firmware
(0x0004E944+id, 0x0004E924+0x8000010F) : ids 0,1,0,1,0,1, offsets
`id × 0x384000`, et l'ancien décodage rend six fois 0.

**Débloque** le pipeline à deux trames (+2,91 ms).

**Risque.** Id mal décodé = image de l'autre buffer ; à trancher sur capture.
