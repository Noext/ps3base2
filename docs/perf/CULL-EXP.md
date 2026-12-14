# CULL-EXP — retirer des draws (EXPÉRIMENTAL, HORS FIDÉLITÉ)

**Statut : expérience hors fidélité. L'image change par construction ; aucun run de ce build ne vaut validation de l'objectif.**

Variante par fraction (indépendante du contenu) : voir `CULL-FRACTION.md`
(`PS3BASE_CULL_FRACTION=<0..100>`, un seul réglage, tri du plan ~18 µs/image).

Variables (0 = désactivé) : `PS3BASE_CULL_MIN_VERTS=<n>` saute les draws à moins de n sommets ; `PS3BASE_CULL_MAX=<k>` borne les draws soumis par image. Ligne par image : `cull: skipped=… of … (…%) verts=…`.

Gain attendu, base `drawgroups-0152` (512 draws/image : 100 <16, 205 16–63, 207 ≥64) portée à 1 100 draws, ≈24 µs/draw, 26,4 ms :

| seuil | retirés | % | ms |
|---|---:|---:|---:|
| MIN_VERTS=16 | 215 | 19,5 | 5,2 |
| MIN_VERTS=32 | 362 (est.) | 32,9 | 8,7 |
| MIN_VERTS=64 | 655 | 59,6 | 15,7 |
| MAX=900 | 200 | 18,2 | 4,8 |
| MAX=825 | 275 | 25,0 | 6,6 |
| MAX=700 | 400 | 36,4 | 9,6 |

Coût visuel : débris dès 16 ; petits props et géométrie fine lointaine à 32/64 ; particules opaques (quads 4 sommets) et HUD, sans garde. Attendu : popping, trous lointains.

Protocole : un run par seuil, captures appariées même seed/trajet, ≥200 paires ; pixels différents (canal >8) et blocs 16×16. Zéro pixel exigé seulement pour conclure « invisible ».
