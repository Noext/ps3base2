# VARIANCE-TARGET — ≥3 vb : ni travail seul, ni attente seule

Fenêtre marche `ly-` +5→for, `gap>50 ms` = ≥3 vb estimé (`round(gap/16,667)`,
26 % mal classés vs tick log, cf. `VB-DIST`). Poolé : 16 manches archivées
(`sessions/*` A/B) + `mirror-lite` A1/A2/B1/B2, n=19 818, lentes 1 936 (9,8 %).
Recoupement exact : `framebudget-hist/B` (log `framebudget`, vb tick réel,
n=1 187 walk, lentes 665/56,0 % — dont 347 à 3 vb, 318 à ≥4 vb). `critpath.bin`
vide partout (0 o) : rien à en tirer. Attente = `gap − draw` (GFRM1).

| Catégorie (draw > gap−draw ?) | n | % lentes | gap méd | draw méd | attente méd |
|---|---:|---:|---:|---:|---:|
| Travail-dominantes (poolé) | 1 023 | 52,8 | 53,3 | 33,8 | 21,2 |
| Attente-dominantes (poolé) | 913 | 47,2 | 57,7 | 23,9 | 34,0 |
| `framebudget` B exact : travail | 259 | 39,0 | — | — | — |
| `framebudget` B exact : attente | 406 | 61,0 | — | — | — |
| dont 3 vb (`framebudget`) | 347 | — | — | 24,5 | 20,4 |
| dont ≥4 vb (`framebudget`) | 318 | — | — | 24,3 | 45,9 |

**911/1 936 (47 %) n'ont ni draw ni attente >33,4 ms** : ce sont deux moitiés
qui s'additionnent. Le partage travail/attente est instable par manche
(6,7 % finishgate-B à 87,0 % fifospin-B ; mirror B1+B2 19,6 % travail contre
A1+A2 60,3 % — même session ABBA, sens inverse du levier).

**Travail : pics isolés dans `record`, pas de compilation ni d'upload.**
Extraction GFRM1 : 84 % de runs isolés (run=1), pas de dérive (1ʳᵉ/2ᵉ moitié
32,9→35,0 ms). Top 10 % des travail-dominantes = 65 % de l'excès `draw−33,4` ;
extrêmes 114–178 ms à 89 µs/draw contre 25,7 normal et 23,4 baseline, portés
par la phase `record` (méd. 80,7 ms vs 24,8 normal, 17,4 baseline) — donc
émission/commandes d'un draw, pas `tex` (méd. 0,37 ms ; >1 ms : 3,0 %),
ni pipelines (compteur plat à 0 sur 1 023/1 023 en run Xbox/wgpu),
ni uploads (55 % des extrêmes en ont, méd. 26 Ko seulement).

**Attente : stall réel `flip_wait`/`present_tail`, pas la grille.**
Sur timeline walk-like (gap 50–200, ≥700 draws), les 152 attente-dominantes :
`flip_wait` méd. 39,1 ms (95 % >16,7 ms), `present_tail` méd. 36,2 ms,
`stageu` méd. 12,4 ms ; alignement vblank méd. 7,6 ms (seuls 17–18 % à <3 ms
du tick). Arrivée juste après un tick n'explique donc qu'une minorité.

| Levier | Contre-factuel mesuré | Espoir |
|---|---|---|
| Warm-up (précompiler) | `tex>1 ms` 3,0 % ; pipelines 0 | **≈0** : pas de pic de compilation mesuré |
| Réduire le travail (−5 ms) | poolé 9,8→6,7 % ; `framebudget` : 17/259 travail-dominantes repassent ≤2 vb | faible seul : la masse est à cheval |
| Synchroniser présentation | `free` plafonnée 16,7 ms : 9,8→3,1 % ; attente −5 ms : →8,0 % | **le plus fort en borne**, mais `flip_wait` tenu par le tick : gain réel = part non-grille |

**Verdict** : attaquer d'abord la présentation (borne −6,7 pts), puis le
travail `record` des extrêmes (65 % de l'excès dans 10 % des images) ; le
warm-up n'a pas de cible mesurée. Le coût moyen/draw ne suffit plus : à
charge ~1 000, −5 ms de gap ne ramène que de 9,8 à 4,9 % poolé (−11,6 ms → 3,2 %).
