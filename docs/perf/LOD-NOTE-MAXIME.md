# Note LOD-cull pour Maxime — étude seule, aucune session

> Copier tel quel. Décision sur l'écart visuel, pas sur le code.

1. Sujet : étude LOD-cull — retirer des draws pour tenir les 33,4 ms, prototype désactivé par défaut, aucune session lancée.
2. Rappel (DRAWS-MODEL `b2a17c81`) : ≈700 draws tiennent en 33,4 ms ; l'image médiane en fait 1049 (p99 : 1330). Pour 100 % ≤33,4 ms, il faudrait retirer **27–35 % des draws en médiane, 44–51 % en queue**.
3. Ce qui serait retiré : les draws opaques dont le span de vertices est sous `PS3BASE_LODCULL_MIN_VERTS` (seuils testables **16/32/64/128**), hors cible principale et hors blend non trivial ; défaut 0 = aucun filtrage, `PS3BASE_LODCULL=0` = historique exact.
4. Garde-fous : UI/effets protégés (blend non trivial, cible principale, prepass depth jamais filtré) ; compteurs `lodcull: skipped=N kept=N threshold=… guarded=N` par fenêtre de 1000 draws sous seuil.
5. Gain estimé (seuils 32–64 verts) : de l'ordre de **−10 à −25 % de draws/image**, soit **≈−3 à −8 ms de gap** sur la médiane (b≈24 µs/draw) — à mesurer, pas promis ; insuffisant à lui seul face au −27…−35 % / −44…−51 % requis.
6. Écart visuel attendu : pop-in au seuil et perte de détail lointain (petits props, géométrie fine) ; aucun effet garanti nul sans captures.
7. Fiche technique : `docs/perf/VARIANT-LODCULL.md` (branche `perf/lodcull`, commit `9b994ff5`, base `76ae9448`, build `lodcull-0145`) — étude seule, hors pile anti-spike, paquet `_candidates/gta/lodcull-0145.dll/.json` marqué `etude-seule`.
8. Critère si autorisé : captures **t0/t30/t60** vs référence ; toute régression visible = rejet ; `draws/image` −X % et `gap` −Y ms par seuil, `skipped=` cohérent avec la baisse mesurée.
9. Les captures avant/après ne seront produites **que si Maxime autorise une session de comparaison`.
10. Décision demandée : autoriser ou non une session de comparaison captures ; sans accord, le prototype reste figé et désactivé.

## Ce que je ne propose pas

- Retirer des draws sans mesure préalable `drawgroups` (répartition par groupe) : tout choix de seuil serait aveugle.
- Modifier le rendu sans l'accord de Maxime : aucune session, aucun run, aucune console tant que l'accord n'est pas donné.

## Liens

- `PRODUCT-DECISION.md` (`f675391d`) : arbitrage qualité visuelle vs 100 % ≤33,4 ms, questions 1–3 pour Maxime.
- `DRAWS-MODEL.md` (`b2a17c81`) : `gap ≈ a + b·draws`, xmax≈700 vs médiane 966–1071, levier nombre de draws requis.
- `MECHANISM-RUNBOOK.md`, `SPIKE-STACK.md`, `ARTIFACTS-INDEX.md` : `lodcull` n'y figure dans aucune liste de sessions ni dans la pile (étude seule, hors pile).
