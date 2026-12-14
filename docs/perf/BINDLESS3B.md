# BINDLESS3B — bindless sur l'arène corrigée

Base `perf/ssbo` @ `fee71883` (arène remplie avant l'enregistrement, une
`QueueWriteBuffer` par image) + chemin de `bed3032a` (`firstInstance`, tableaux
de textures, un groupe par passe).

**Vs `bed3032a`.** Le record du draw (256 o : `uoff[4]` absolus, `usize[4]`,
20 slots) est alloué dans le flux du ring, après ses quatre blocs, et versé par
ce staging unique. Plus de seconde écriture ni d'arène de records, plus
d'« arène pleine » : `firstInstance = offset/256`, bindings 0 et 1 = le
ring. Groupe partagé refusé ⇒ un groupe par draw, même layout : aucun draw
sauté.

**Preuves** (4×900 draws, mock) : empreintes par draw `9d41…` `f13e…` `2603…`
`7178…` identiques ; 900/900 draws ; `setbg` 150 puis 1/image ; appels/draw
3,00 ; `errors=0`, `lost=0` ; `write_bytes` 22,8 ≤ 29,95 Mo (historique).

**Gain** : −2,6 ms de FIFO (897 `SetBindGroup`), utile seulement si le FIFO est
le terme limitant.

**Rejet** : tout retour de coût > 40 µs/image, ou une image fausse.
