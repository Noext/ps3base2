# HOSTPRIO-RESULT — `hostprio-3000` (#270)

Run `run-1797193292282942352-384897`, journal `hp-270.log`. Méthode commune : intervalles `wgpu: submit(frame): enter`, 180 dernières secondes.

**Verdict.** Le levier baisse la queue de ~40 % sans changer la nature des pics.

| mesure (180 s) | `hostprio-3000` | base `lwmux-wake1` | `ppureg2-2400` |
|---|---|---|---|
| frames | 4 769 | 4 217 | 4 597 |
| p50 / p95 / p99 (ms) | 37,5 / 42,7 / 48,4 | 42,4 / 49,2 / 55,0 | 38,7 / 45,0 / 54,7 |
| ≤33,4 ms | 8,0 % | 0,9 % | 3,7 % |
| ≥50 / min | 13,7 | 47,0 | 22,7 |
| ≥60 / min | 5,3 | 11,0 | 9,3 |
| ≥80 / min | 0,7 | 5,7 | 2,7 |
| 50–60 / 60–80 / >80 | 25 / 14 / 2 | 108 / 16 / 17 | 40 / 20 / 8 |
| max (ms) | 174,9 | 112,4 | 107,5 |

**Pics restants.** 41 images ≥50 ms en 30 groupes : 21 isolées, 20 en 9 rafales de 2 à 3. 39 sur 41 n'ont aucun marqueur de charge : draw 20–27 ms, present et fence à 0, ~30 ms hors draw. Crêtes d'une vblank (3 ≈ 50 ms, 4 ≈ 66 ms), pas un coût. La 40e ouvre un `.obb` de routine ; la 41e est l'outlier 174,9 ms (267,4 s) : dernier shader neuf du run + `.obb`, draw 167,9 ms. `ppureg2` a les mêmes images, 1,7 fois plus souvent. Run entier : 209 ≥50 ms, 168 avant 190 s (chargement).

**Vérifications.** 24 lignes `hostprio:` pour 24 threads, tous `prio 0 -> 2`, aucun refus ; `spu` et `window` n'existent pas ici (headless, `GOWA_SPU_PARK=0`). OCR : OSD lu à FPS 25 / 39,45 ms, MIN 35 AVG 39 MAX 114,5 ; **bande rouge non vide**.

**Prochaine action.** Pics restants = cadence, pas draw : mesurer les ~30 ms hors draw (`frameprobe2`, non perturbant d'abord) et traiter à part la classe froide shader + `.obb`.
