1. Référence: 26,37 fps, 37,9 ms/trame; RSX-draw 23,5 ms (mirror 16,7-17,7 ms, 44%; before 6,2 ms).
2. Présent/fence/submit: 0,00 ms.
3. PPU: RenderQueue 82-86%.
4. Vblanks: 2,3/flip, 92% à 2; falaise 26,5 ms.
5. Cible 60 fps: draw ≤10,3 ms.
6. base76: 22,5 fps, 44,4 ms/trame, 68% à 3 vblanks; coût/draw identique (22,2 vs 22,7 µs).
7. Sonde critpath: <<PPU>> <<SPU>> <<FRAME>>.
8. Critique: RSX/mirror.
9. Sonde: à compléter.
10. `c36ba73b` sur gta-unif, md5 c36ba73bee… (à revérifier après session).
