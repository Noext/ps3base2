1. Référence `c36ba73b` : 26,37 fps, 37,9 ms/trame ; RSX-draw 23,7 ms (mirror 16,7–18,7 ms, 44–49 % ; before 6,2 ms).
2. Présent/fence/submit : 0,00 ms sur Xbox (les 10–19 µs du rejeu VM sont un artefact desktop).
3. PPU : aucune attente LV2 bloquante ; 82–86 % de la marche en sommeil/spin RenderQueue (logs) — 71,6 % mesuré par critpath avec la sonde.
4. Vblanks : 2,3/flip, 92 % des fenêtres 5 s <2,5 vb ; falaise 2→3 à draw ≈ 26,5 ms.
5. Cible 60 fps : draw ≤ 10,3 ms (−13,3 ms réf, −15,9 ms base76) ; 30 fps : draw < 26,5 ms.
6. `base76` : 22,5 fps, 44,4 ms/trame, 69 % des fenêtres ≥2,5 vb ; coût/draw identique (22,2 vs 22,7 µs), draws/flip +12 % (moyenne).
7. Sonde critpath : PPU 34,7 ms/trame (71,6 % du thread RenderQueue ; fichier sans EV_WAIT/EV_JOB), SPU 0 EV_JOB (non instrumenté), frame sonde 48,5 ms/20,6 fps (overhead).
8. Chemin critique : thread RSX, mirror ~17,4 µs/draw ; ventilation ledger : chunkpost 6,66 (38 %), uniformes+unités ~3,5, tail/bind 6,0, bind+vert 1,4, pipeline 1,3 (0,1 en régime), index 0 ; 21 % non couverts.
9. Prochaine cible : le mirror (bind_for + tail), pas le submit/present ; puis le `before` (+3 µs, attribution `vtxcache` probable mais non prouvée).
10. `c36ba73b` sur `gta-unif` : 69 076 418 o, md5 `c36ba73bee…` relu après session ; verrou rendu, 0 Grove.
