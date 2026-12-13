# ARCH-GAP — ms de gap, pas de draw (analyse, aucun run)

**Verdict : non. Aucune piste, somme réaliste comprise, ne donne 11,6 ms de gap (jalon ≤5 %). Ne pas financer l'architecture ; seule une sonde de profondeur de file flip peut rouvrir le lag.**

Conversion : ratio gap/draw 0,46 [0,17 ; 0,79] (`GAP-VS-DRAW`, `mirror-lite` apparié) ; ≈25 ms de draw pour 11,6 ms de gap. Chemin chaud : `record` synchrone FIFO, flip sur `pending_flip` jusqu'au tick (`rsx.cpp:225,731`), `submit_and_present` sous verrou (`presenter.cpp:951`), `submit_partial` tous les 150 draws (`rsx_renderer.cpp:2882`).

Cohérence : courbe aplatie (`SENSITIVITY`, 1,1 pt/ms à k=8–12 ms) : 3 ms de gap ≈3–5 pts en queue, contre 28 pts restants (33,3→5 %). Les ≥4 vb (26,8 %, attentes 43–118 ms) sont inchangés par tout levier `record`.

Somme : acquis −3,1 ms de gap ; lag/MT/rejeu attaquent le même `record` (17,7 ms), non additifs → 4–8 ms < 11,6 requis. Le plafond lag 7 ms à 1:1 contredit la file de profondeur 1.

| Piste | Attaque | Draw/record ms | Gap ms estimé |
|---|---|---|---|
| MT N=2/N=3 | draw (copies CPU, FFI ≈3 %) | 1–3 / 2–4 | 0,5–1,4 / 0,9–1,8 |
| Lag-1 | attente (masquage) | 0–7 masqués | ≈0 attendu ; 7 max théorique |
| Découplage submit/présent | attente ≥4 vb | submit 0,1–0,8 | ≤0,8 direct ; `presentq3` non prouvé |
| Bundles / `drawbatch` | draw | <0,05 / 0,5–2 | <0,03 / 0,2–0,9 |
| **Somme + acquis** | — | — | **4–8 < 11,6 : ≤5 % hors portée archi** |
