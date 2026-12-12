# chunk800 rejeté — A/B 20:38 (A=400 réf., B=800)

Verdict : rejet. CPU moins cher, cadence dégradée.

**Mesures (stable, warmup exclu).** `record` : 16,7→16,2 ms ;
`renderer draw` 23,6→23,2 ms ; mirror 18→16 µs. Mais intervalles
`submit(frame)` : médiane 37,8→42,5 ms, part à 3 vblanks 13 %→57 % ;
`slowframe` ≥50 ms : 11→36 en ~42 s. Aucun `ledger`/`tail` dans ces logs
(sondes coupées) : inférés via lignes `chunk`.

**Mécanisme.** Flushs par flip ~2,6→1,4, mais chunk médian
8,0 ms/400 draws (20 µs/draw) → 28,6 ms/800 (36 µs/draw) : le coût
d'enregistrement croît avec la longueur de liste (effet `tail` 0.8.20.0),
plus vite que n'économise le `Finish+Submit` évité. Travail GPU livré par
paquets plus gros et plus tardifs : moins de recouvrement, fin de frame
après l'échéance 2 vb (33,4 ms), quantifiée à 3 vb. Histogramme décalé
(+4 ms), non bimodal ; `slowframe` gap>50 à draw normal (30/36), sans
pic de fin de chunk ni attente de fence (`fence=0,0`).

**Courbe.** 0 désastreux (liste unique), 400 proche de l'optimum,
800 pire en fps malgré `record` ↓ — 1600 prédit pire encore. 600
improbable gagnant vu +80 %/draw dès 800. Mieux : flush adaptatif à budget
temps/octets (`CHUNK_US`/`CHUNK_BYTES`, piste `perf-chunks`), un seul test.
Garder 400.
