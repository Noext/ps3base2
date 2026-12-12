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

**Crosscheck fps apparié (`--match-draws PCT`, défaut 10).** Après les
extractions par manche et le gate d'équité ci-dessus (qui reste bloquant :
>10 % = `invalide`, exit 4), `scripts/xbox-fair-ab-session.sh` appelle
`xbox_ab_crosscheck.py --paired A.log B.log --match-draws PCT` : les
sous-fenêtres de marche sont appariées par draws/flip à PCT % près et le
verdict fps (`verdict_crosscheck`, sorties `$OUT/crosscheck-ab.{md,json}`)
ne porte que sur les paires retenues. Zéro paire retenue = `invalide`
(bloquant, exit 4). `FAIR_MATCH_DRAWS=0` (ou `--match-draws 0`) désactive
le crosscheck : verdict fps brut, aucun appariement.

**Contrôle A/A (`--aa`).** Même binaire deux fois ; le bruit
(Δfps, Δdraw, Δslowframes) devient le seuil de significativité des
A/B suivants. Un écart ≤ bruit n'est pas un effet.

**Ordre.** ABBA par défaut (ABA encadre la dérive). Archivage complet
sous `$OUT` ; restauration de la référence prouvée après chaque manche.
