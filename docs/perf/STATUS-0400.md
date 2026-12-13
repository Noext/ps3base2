⚠ SNAPSHOT DATÉ — ne pas utiliser comme état courant ; voir STATE-0800.md / DELIVERABLE-V2.md
# STATUS-0400 — point de situation perf (13 déc., 04:00)

## 1. Objectif

30 fps sans spike : chaque image tient en 2 vb. Objectif : `≥3 vb ≈ 0` en marche
— aujourd'hui 56,0 %. Jalon intermédiaire : `0 ≥4 vb` — aujourd'hui 26,8 %.
Le jalon n'est pas l'objectif.

## 2. Acquis solides

- Trame invitée-bornée : le coût est dans le draw invité, pas le runtime.
- `draw` 24,6 ms/image, dont `record` 17,7 ms.
- Attente disculpée : grille exacte 0,24–0,42 ms ; `nopace` pire de +37 pts.
- Uploads, GC/I/O et compilation de pipelines : causes secondaires des spikes.
- `pipecache` : seul levier au mécanisme confirmé — max 581→180 ms,
  p99.9 172→139 ms, Δgap −1,83 ms — chiffre rétracté le 13/12 — voir PIPECACHE-REVISED.md.

## 3. Portes fermées

- Bundles : offsets ring frais par draw ; FFI ≤0,44 ms/image.
- Command buffers rejouables : stabilité ≈0.
- `statememo` : saved=0 par construction.
- `unifone` : a agi, gain nul — les bornes étaient surestimées.

## 4. Ce qui reste ouvert

- Le mirror : 15–20 µs/draw, ~17 ms/image — plus gros poste restant mesuré.
- Bornes des autres micro-leviers : à re-mesurer une par une.
- Retrait de draws : possible, sous accord visuel.
- Voie d'architecture : multithread, ou pipeline à 1 image de retard.

## 5. Méthode

Biais d'ordre mesuré : +9,5 % en BA à code égal. Variance entre boots :
24–57 % selon les sessions. Aucun verdict sans ABBA ou répétition ; chaque
verdict donne `% ≥3 vb` et `% ≥4 vb`.

## 6. Trois questions pour Maxime

1. Voie d'architecture à privilégier : multithread ou pipeline à 1 image de retard ?
2. Budget visuel acceptable pour un retrait de draws ?
3. Priorité : mirror, micro-leviers, ou architecture ?
