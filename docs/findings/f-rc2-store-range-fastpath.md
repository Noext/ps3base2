# R&C 2 : un chemin rapide pour `rsv::store_range` ne mènerait pas à 30 img/s (analyse, 2026-12-11)

État mesuré : AOT SPU à 4 819 blocs, **19,24 / 19,63 img/s** en mouvement (fenêtres
700–730 / 730–760 s du scénario `ly-@700:320`, sans dumps). Le thread principal PPU
est à 97–100 % d'un cœur ; le profil (chargement) y voit `rsv::store_range` ~10 % et
`libc` ~25 %. Deux leviers compilateur/mode ont été mesurés et rejetés :
`-O3` sur les sources SPU (9,4 img/s contre 17,1 au même endroit) et
`GOWA_SPU_PARK=1` (15,72/18,38 contre 19,24/19,63).

## L'idée examinée

Éviter dans `store_range` (runtime/src/reservation.cpp:275) le verrou de groupe, le
`mark_line` par ligne, le `memcmp` et les stores de version quand aucune réservation
SPU/PPU ne peut observer les lignes écrites, au moyen d'un compteur global de
réservations armées (incrémenté avant le snapshot GETLLAR/lwarx, décrémenté après
consommation/perte). Le protocole proposé est sain : un store rapide qui voit la
séquence changer pendant son `memcpy` versionne rétroactivement ; `commit_if` compare
de toute façon le contenu, donc jamais de faux succès, au pire des PUTLLC en échec
parasites en course d'armement.

## Pourquoi ce n'est pas le bon levier

1. **Le cas rapide serait rare en jeu.** Les noyaux SPURS gardent leur réservation
   armée sur la ligne de taskset pendant l'attente `EV_LR`
   (runtime/src/spu/thread.cpp:557-604), donc `cnt>0` serait quasi permanent dès que
   les SPU travaillent — pas sur le thread principal saturé.
2. **Le gain est borné.** Même en supprimant 100 % de `store_range` du thread
   principal (~10 % de son temps), on gagne au mieux ~5–10 % de fps, pas les ~1,5×
   qui manquent pour 30 img/s.

## Décision

Ne pas implémenter le compteur global pour l'instant. Si la piste est reprise :
instrumenter d'abord, derrière un env, le taux d'appels `cnt==0` en jeu (10 s de
fenêtre) ; n'implémenter que si ce taux dépasse ~50 %, et valider par
`reservation_line`, `host_write_invalidation`, `GOWA_RSV_STRICT=1` et l'égalité des
compteurs `getllar`/`putllc fail` sous `GOWA_SPU_JOBS=1`.

Le mur restant est le code généré lui-même (PPU ~49 ms/frame et 4 SPU ~51 ms/frame,
soit ~1,5× la console sur les deux étages), pas la comptabilité de réservation.
