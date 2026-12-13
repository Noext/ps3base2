# FRUSTUM-GAP-TABLE — manche ON `-0723` en ms de gap

**Loi.** `drawgroups-0152` (512/img) : v1+v2 59,6 % à 24,1 µs. Le 0,12 ms/pt vaut à 512/img ; à ~1000/img : 0,24 ms/pt de draw [0,24 ; 0,33]. Gap/draw 0,46 [0,17 ; 0,79] (`GAP-VS-DRAW`, seul apparié propre) ⇒ Δgap ≈ 0,11 ms/pt [0,04 ; 0,26]×N/1000.

Base −1,95 ms (`mirror-lite` seul ; `pipecache` retranché en `PIPECACHE-REVISED`, le −6,3 du CEILING mélange draw/gap et compte un levier à refaire). Besoin 11,6 [9 ; 16] ms (`SENSITIVITY`) ; @1000 : 33,3 % → 12,4 % (−6,3) → 4,8 % (−12).

| `skipped/tested` | Δgap | Cumul | ≥3 vb @1000* | ≤5 % ? |
|---:|---:|---:|---:|:---|
| 5 % | 0,6 [0,2 ; 1,3] | 2,5 | ~23 % | Non |
| 10 % | 1,1 [0,4 ; 2,6] | 3,1 | ~21 % | Non |
| 15 % | 1,7 [0,6 ; 3,9] | 3,6 | ~20 % | Non |
| 20 % | 2,2 [0,8 ; 5,2] | 4,2 | ~18 % | Non |
| 25 % | 2,8 [1,0 ; 6,5] | 4,7 | ~17 % | Non (haut 8,5 : bas limite) |
| 30 % | 3,3 [1,2 ; 7,8] | 5,3 | ~15 % | Non (haut 9,8 : bas) |
| 40 % | 4,4 [1,6 ; 10,4] | 6,4 | ~12 % | Non (haut 12,4 : central) |

\* central `SENSITIVITY` ; [ ; ] = ratio [0,17 ; 0,79] × c_s [24 ; 33] µs.

**Coût.** Net/draw = p·c_s − c_t : positif ⟺ `us/tested` < 2,4·p_pts µs (10 % → 2,4). <1 µs suffit dès p > 4 % ; au-dessus du seuil : négatif, abandon.

**Lecture.** Campagne pixel dès ≥10 % (≥3 fenêtres, `us/tested < 1 µs`) : levier partiel, pas le jalon. ≤5 % central : jamais (40 % → 6,4 < 9) ; plausible ≥30 % ratio haut seulement. <10 % → OFF définitif.
