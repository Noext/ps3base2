# AA-RESULT-0408 — `% ≥3 vb` suit la charge

A/A ABBA du 13/12 04:08 (`frames-hist-2332` `fbb1c43f…` des deux côtés),
interrompue avant A2. Fenêtre marche 60 s, vb estimé (`source=estimée`).

| Manche | n | % ≥3 vb | % ≥4 vb | draws/image tardif (≥20 s) |
|---|---:|---:|---:|---:|
| A1 | 1347 | 51,7 % (697) | 1,6 % | 1110 |
| B1 | 1282 | 66,9 % (858) | 2,5 % | 1250 |
| B2 | 1405 | 35,9 % (504) | 1,8 % | 1058 |

`≥3 vb` croît monotonement avec `draws/image` (1058 → 35,9 % ; 1110 →
51,7 % ; 1250 → 66,9 %). À DLL identique, la variance est de la **charge**.

## Archives REGIMES — 5 manches A (`frames-hist-2332`), + AA 04:08 (†)

| draws/image tardif | % ≥3 vb | manche |
|---:|---:|---|
| 976,2 | 24,2 % | `nopace-hist-0124` A |
| 1000,8 | 26,7 % | `unifone-hist-2332` A |
| 1019,2 | 24,3 % | `finishgate-fix-0038` A |
| 1057,7 | 35,9 % | B2 † |
| 1110,4 | 51,7 % | A1 † |
| 1149,9 | 57,4 % | `framebudget-hist-0117` A |
| 1158,3 | 58,8 % | `gridanchor-hist-0025` A |
| 1249,8 | 66,9 % | B1 † |

Droite (8 points) : `% ≥3 vb = −154,3 + 0,181 × draws/image`, r = 0,97,
ρ = 0,98, résidus ≤ 6,1 pts. Archives seules : −180,5 + 0,206x (r = 0,98).
Plat sous ~1020 draws (bande BAS), puis bascule BAS↔HAUT.

1. Mesurer à **charge appariée** ou en **ms/draw** ; `% ≥3 vb` brut sans
   `draws/image` n'est pas comparable.
2. La bande de bruit historique (24–59 %, s = 18,1 pts) n'existe que si la
   charge n'est pas contrôlée ; à charge égale, résidus ≤ 6 pts.
3. La session n'est pas « instable » : elle mesure des **scènes
   différentes**. |A1−A2| ≤ 5 pts ne vaut qu'à charge appariée.

## Incident

Shell tué par le daemon avant A2 ; app arrêtée, verrou `free` avec mention
d'avortement (`console.lock`). Restauration `c36ba73b` vérifiée
indépendamment (`prev-md5.txt` relu en flux).
