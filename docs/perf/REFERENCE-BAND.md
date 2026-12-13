# REFERENCE-BAND — bande inter-sessions (analyse, aucun run)

Fenêtre `ly-`+5,20→+62,20 s, `frames.bin` GFRM1 (linéaire) ; †=blocs `rsx: flip` sans fichier. `gridanchor-0025` abort 02:00 exclu.

| Manche | build-id | moy/méd ms | p95/p99/p99,9/max ms | spk/min | ≤33,4 % | draws/img |
|---|---|---:|---|---:|---:|---:|
| A1·00:16 | frames-hist-2155 | 43,07/41,07 | 57,27/80,80/172,39/580,8 | 125,3 | 5,4 | 1143 |
| A2·00:26 | frames-hist-2155 | 43,05/42,72 | 51,92/60,29/104,38/113,3 | 110,5 | 3,7 | 1110 |
| A·01:39 | frames-hist-2332 | 39,63/38,66 | 50,46/66,85/104,25/115,2 | 77,9 | 9,4 | 1058 |
| A·01:52 | frames-hist-2332 | 42,72/42,60 | 50,68/62,20/111,52/120,0 | 97,9 | 5,1 | 1087 |
| A·20:52† | c36ba73b | 43,44/— | — | 195,8† | n/a | 1300 |

dispersion n=4 frames : moy 42,12±1,67, p99 67,5±9,3, p99,9 123,1±33,0, spk 102,9±20,1. Autres logs† (moy,spk,draws) : c36 A22:28 40,96/56,8/1159, A23:12 38,27/94,7/1059, A23:33 37,64/45,3/1049 ; witness B22:28 37,45/51,6/1031, B23:12 42,17/103,2/1091. Même binaire : 2155 moy stable, p99,9 104–172 ; 2332 moy 39,6–42,7 ; Δ2155−2332 +1,88 ms <1σ.

Seuils 1 paire 95% (σ√2) : |Δmoy|≤4,6, |Δp99|≤25,7, |Δp99,9|≤91 ms bruit ; spikes hors ÷1,75/×1,75 (ABBA ÷1,49). `max` jamais critère.

Oui : référence contemporaine chaque session (A `frames-hist`, ABBA) ; sans elle invalide.
