# Protocole de session équitable (fair A/B)

**Pourquoi.** Des verdicts antérieurs comparaient des trajectoires
différentes (draws/flip 1291 vs 1088) et un A anormalement lent :
incomparables. On ne compare que des manches parties du même état.

**Même départ.** Restaurer la même sauvegarde (sinon séquence de
navigation + `vpad.txt` figé identiques, md5 journalisé), même
purge de cache, même DLL de référence en porte d'entrée.

**Même fenêtre.** 60 s après le même marqueur : dernière injection
`ly-`, fenêtre `t_inj+5,20 → t_inj+62,20`. Captures `t0/t30/t60`.

**Rejet (`invalide`, code 4)** si : `draws/flip` entre bras diffère
>10 % (depuis `counters:`/`drawprof2`, fenêtre) ; fenêtre effective
diffère >10 % ; `DEVICE LOST`/crash ; ou A1 vs A2 (contrôle A/A)
diffère >2 % (après `--require-aa`).

**Contrôle A/A (`--aa`).** Même binaire deux fois ; le bruit
(Δfps, Δdraw, Δslowframes) devient le seuil de significativité des
A/B suivants. Un écart ≤ bruit n'est pas un effet.

**Ordre.** ABBA par défaut (ABA encadre la dérive). Archivage complet
sous `$OUT` ; restauration de la référence prouvée après chaque manche.
