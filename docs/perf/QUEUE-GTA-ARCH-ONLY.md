# File GTA — prototypes d'architecture uniquement

Décision (Maxime, 13/12) : après quatre variantes de micro-leviers jouées à la
manette sans aucun gain visible (`mirror-vb2`, `mirrorwin`, `mirrorpipepre`,
`texmemo2`), **tous les micro-leviers sont retirés de la file**.

Annulés le 13/12 : `frustumcull-guards-0723`, `pipememo-2128`, `vtxoffload-1916`,
`asyncpipe-1931`, `gpustamp-2212`, `fifospin-2304`, `procprio-2117`,
`texprewarm-2305`, `pollless-1927` (et `texmemo2-hist-0322` joué sans effet).

## Règle

La file `game=gta` ne reçoit plus que des **prototypes d'architecture** :
thread d'encodage découplé, débit de méthodes, latence de pipeline.
Aucune soumission de micro-levier, même « sans risque » ou « image identique » :
Maxime joue chaque run et chaque essai sans effet lui coûte du temps.

## Où en sont les prototypes

- `perf/encode-thread` : file de commandes sur le thread FIFO, encodage sur un
  worker, barrière en fin d'image, kill-switch `PS3BASE_ENCODE_THREAD=0` (OFF).
- `perf/method-throughput` : DLL de **profilage** du débit de méthodes
  (`methodprof:`) puis une seule optimisation ciblée (`PS3BASE_METHODFAST=0`).

Aucun des deux n'a encore été déposé sur le NAS à l'heure de cette note.
