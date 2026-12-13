# Runs forge non pilotés — ne pas exploiter comme mesures de conduite

Décision (Maxime, 13/12 ~10:30) : il ne jouera pas les variantes de micro-leviers.
Sans joueur, un run `gta_drive` reste sur l'écran de réglages ; ses chiffres ne
mesurent **pas** la conduite et ne doivent pas être comparés à un trajet joué.

## Runs concernés (annulés, priorité 2/1 retirée)

`mirrormap-0714`, `spikestack5-0750`, `mirrorpipepre-0822`, `ringmap-fix-0638`,
`pipepre-0820`, `pipecache-prod-0658`, `stack-pdb-0721` — annulés en file le
13/12 après ~10:30 (motif « non pilote, priorite abaissee »).

## Runs laissés en file en priorité 0 (bouche-trou, console libre seulement)

`winlite-0651`, `stageu-lite-0617`, `texmemo2-hist-0322`,
`frustumcull-guards-0723`, `spikestack4-0714`, `spikestack3-0554`,
`pipememo-2128`, `asyncpipe-1931`, `vtxoffload-1916`, `gpustamp-2212`,
`procprio-2117`, `fifospin-2304`, `pollless-1927`, `texprewarm-2305`.

Ils ne passeront **jamais** devant LEGO ni devant un prototype d'architecture.

## Règle de lecture

Un run non piloté :
- ne vaut pas pour `% ≥3 vb`, `% ≥4 vb`, `draw`, fps ;
- ne vaut que pour les compteurs de mécanisme (`mirrorlite:`, `encthread:`, etc.)
  et pour vérifier qu'une DLL démarre sans `DEVICE_LOST`.
- Toute comparaison de cadence exige une manche **jouée** par Maxime, même
  scène, même durée.
