# RSXRING — l'anneau de commandes côté invité

**Rôle.** `f_000504e8` et `f_0065f674` écrivent dans l'**anneau privé de RAGE**
(1 Mio, `+644`), pas dans le FIFO RSX : `65f674` émet l'opcode **25** (12 o :
en-tête + 2 mots) ; `504e8` vide 29 enregistrements (17 en tête, opcodes 1–4, 8
en queue) et délègue les charges à `0x643824` (memmove, 6,7 %). Curseur
`+664`, commit `+660`, fin `+648` ; `+668` ne reçoit qu'une copie de l'opcode que
**personne ne lit** (aucun lecteur de R ne lit `+668`). Rien n'attend dans les
corps : seule `+57a70` → `+1b000` (sleep 1 100 µs) si `commit+1024 > fin`, rare
sur 1 Mio.

**Ancre** (`pp-273.log`, 24,9 fps, 834 draws/image) : 800 k mots/s au FIFO =
**38 mots/draw (154 o)**. Modèle 5 stores/mot à 97 cy : les 2,2 ms = **~18
mots/draw (~72 o)** côté RAGE.

**Double passage : oui, deux fois.** Invité 4 `st8` + RMW du curseur = 5
stores/mot (~485 cy) ; traduction invitée → FIFO (1 `st32`) ; relecture hôte
(`rsx.cpp`, ~20 cy/mot).

**Levier image identique** : 4 `st8` → un `st32` BE, un seul store de curseur par
commande, miroir `+668` supprimé : 18 stores → 6.

| poste | mesure | lecture |
|---|---|---|
| famille anneau | 5,5 % = 2,2 ms/img | `504e8` 3,3 % + `65f674` 2,2 % |
| part **mémoire** | ≈ 100 % | 18 stores/appel (`65f674`), 104 (`504e8`), 97 cy/store |
| part **attente** | ~0 % | hors fonction : `1b000` 7–29 %, mutex `1aee4`/`1af10` 2,2 % |
| mots/draw FIFO | 38 (154 o) | 800 k mots/s ÷ 834 draws |
| mots/draw RAGE | ~18 (~72 o) | 14,5 k mots/img × 485 cy = 2,2 ms |
| double passage | 5 stores + 1 store + 1 lecture | par mot de 4 o |
| **gain du levier** | **5,5 % → ~2,0 %** | **−1,4 ms/image** |
