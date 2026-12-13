# FAMILY-STATUS — vérité des familles de spikes ≥50 ms (analyse, aucun run)

Corpus marche `ly-→fin` : **880 images ≥50 ms** (9 journaux). « Attribuées » =
partition `SPIKE-FAMILIES-ALL` ; écart F1/partition = corpus 572 s vs 560 s,
recouvrement pipelines inclus dans F1. Session images : `20261213-0016`.

| Famille | ≥50 ms attribuées | Preuve chiffrée | Statut | Mesure qui manque |
|---|---:|---|---|---|
| (a) Pipelines en jeu | 117/880 | 117 explosions `draw ≥50 ms` ; pipecache `max 581→180`, `p99.9 172→139`, Δgap −1,83 ms [−3,19 ; −0,66] ; B2 : 7 nouveaux états seulement, `missed=0, hits=110` | confirmée | Deux-boots `pipecache-disk-2350` : boot2 `loaded>0`, `created` en jeu →~0 hors états nouveaux |
| (b) Attente au flip (pure) | 137/880 | `wait ≥40 ms`, `draw <50`, uploads 0 ; 419 des 1 313 tous corpus | partielle | `framebudget-0014` : `wait_ms`/`submit_ms`/`vb` par image, appariée ±5 ms |
| (c) Uploads de textures | 0/880 | 83–95 % des spikes sans upload (113/119, 55/66, 141/170) ; r poolé +0,01 ; lag ±1 image ≤0,07 | réfutée | Aucune : `frames.bin` `uploads`/`upload_kb`/`tex` par image déjà là |
| (d) I/O / GC / alloc | 0/880 | `GC`/`device_lost`/`unmap` = 0 ; alloc chemin chaud = 0 ; `fs: open` en marche ≈5/fichier, rafales sans période | réfutée | Aucune requise ; compteur par image seulement si réouverture |
| (e) Mixte draw+attente | 588/880 (F1 **606/880**) | F1 `draw >26,5 ms` : 606/880, marge médiane 9,7 ms ; lentes = plus de draws (z +0,80, ρ +0,53) mais résidu +11…+21 ms à draws fixes | partielle | `framebudget` : séparer `draw_ms`/`top1_ms` vs `wait_ms`/`submit_ms` dans l'image appariée |
| (f) Résiduel non attribué | 38/880 | `draw <50`, `wait <15`, sans marqueur ; `frames.bin` ne sépare ni attente, ni submit, ni `top1` | inconnue | `framebudget-0014` par image (`draw/top1/submit/wait/vb`) sur les ≥50 ms |

**Prochain verrou : (e)+(f), la part attente/submit du résidu.** Pipelines sont
confirmés mais bornés (117, et 7 états nouveaux en B2) ; uploads et I/O/GC/alloc
sont réfutés. À draws fixés, +11…+21 ms restent sans nom :
c'est lui, pas un compteur absent de plus. **Session qui le lève : #1
`framebudget-0014`** (sonde fixe+marche ≤16 min) — apparier les ≥50 ms A/B sur
`total_ms` (±5 ms) et comparer `draw_ms`/`wait_ms`/`submit_ms` dans la même
image ; `wait` dominant → `finishgate-fix` instrumenté ensuite.

**Répartition en marche (corr. 13/12).** Fenêtre `ly-` +5,2→+62,2 s, n=1 187
(pas le log entier 4 173 frames) : vb=1 83 (7,0 %), vb=2 439 (37,0 %), vb=3
347 (**29,2 % — franchissements par le draw**), vb=4 206 (17,4 %), vb=5 97
(8,2 %), vb=6–11 16 (1,3 %) ; **≥4 vb : 318 (26,8 % — stalls d'attente)** ;
total moyen 48,0 ms. Lu contre le corpus ≥50 ms ci-dessus : en marche, la
famille attente (26,8 %) pèse **autant que le draw (29,2 %)** et seulement
37 % des images sont à 2 vb — les ≥4 vb sont les plus visibles. Priorité
leviers : attente au même rang que draw, pas derrière.

**Seuil de référence (`REFERENCE-BAND` `190e3368`, n=4).** |Δmoy| ≤4,6 ms =
bruit (1 paire). Cette fenêtre : 48,0 ms contre 42,12 ± 1,67 ms sur les quatre
manches de référence — écart +5,88 ms hors bande. Scène ou build ? Non
tranché ; toute comparaison de famille sur cette fenêtre doit le rappeler.

> ⚠️ **`pipecache-nofs` : ne pas l'utiliser.** Il n'écrit jamais son cache sur
> la console : son seul flush est dans `shutdown()`, sans appelant, et l'arrêt
> passe par `ExitProcess` — boot2 `loaded=0` donnerait un faux verdict cache
> mort. Pour un test deux-boots : **`pipecache-disk-2350` uniquement**.
