# SLOT-QUEUE-WIRING — verrou commun des deux veilleurs (≤150 mots)

**Risque trouvé** : verrous distincts (`.slot-once.lock` libéré *avant*
spawn vs `slot-watcher.lock`) — les deux veilleurs pouvaient lancer la
même manche la même seconde. **Correctif** : verrou COMMUN
`xbox-proof/logs/.slot-launch.lock` (`flock -n`, fd8 watcher / fd200
once, `SLOT_LAUNCH_LOCK` surchargeable), pris avant tout contrôle —
*dry-run compris* — gardé jusqu'à marqueur/consommation+spawn.
L'autre processus SKIP/REFUS rc=2 sans lancer. Aval : campagne et
fair-ab prennent `console.lock` (fd9) et refusent proprement ;
`session-detached` refuse le doublon tag+HHMM.

**Marqueurs** : once `.slot-once-YYYYMMDD.done` (atomique noclobber) ;
watcher `slot-watcher.state` (free tenté) + entrée consommée avant
spawn. File : (1) manche ON `frustumcull-guards-0723`, (2) mirror-lite
propre commentée (md5 B à livrer), (3) `spikestack3` ABBA si (2) sans
conclusion. Tests factices : watcher 10/10, once 12/12.
