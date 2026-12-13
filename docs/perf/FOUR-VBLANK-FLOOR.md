# FOUR-VBLANK-FLOOR — plancher ≈2 % des ≥4 vb (analyse, aucun run)

Archives locales `xbox-proof/sessions/**`, 23 manches fenêtre marche (`framebudget-B` exclue : 28,4 %). ≥4 vb estimé `round(gap/16,667)` : **2,23 %** (615/27 537), A 2,11 % / B 2,38 % — plat en charge comme en bras (`LOAD-CURVE`).

**Quand.** Réparties : 1,8 % après 5 s, espacement médian 15 images, 83 % isolées. Seul excès : 5 premières secondes (6,9 %, 166/615) — démarrage, aucun événement capture/pause/chargement en fenêtre (0 ligne log). Hors fenêtre : même plancher.

**Queue de `gap`.** Oui : ≥4 vb ⇔ `gap ≥58,33 ms`, rang ≥p97,8. Médiane 69 ms, p90 105 ms, max 581 ms — queue lourde, pas 33 ms d'attente unique.

**Cause.** `frametimeline.csv` : gros `draw_ms` (médiane 59 ms, 98,5 % >33 ms ; `flip_wait` 4,9 ms). Le `draw` GFRM1 par draw sous-compte la production — ne pas conclure « attente ».

**Gain requis.** k uniforme : 12 ms→1,05 %, 30 ms→0,48 % ; **0 strict : k≥52 ms/manche (médiane 67)**, piloté par le max. `draw` −50 % ⇒ 0,63 % restant.

**Verdict.** Inaccessible aux leviers connus (~6 ms). Il faut éliminer les **grosses images de production** (>50 ms : 484/595), pas un tick — ou requalifier le jalon en seuil.
