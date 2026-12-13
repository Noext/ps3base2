# MEDIAN-TARGET — `audiooff` : ce que la médiane peut, et ne peut pas

Source : `run-1797196032979581268-384897`, `ps3base.log`, build `gta-ea91273a5e32-e3b0c4`.
Fenêtre 180 s (221,16→401,16 s), 4 403 intervalles `wgpu: submit(frame): enter`, mesure `scripts/xbox-verdict.py`.
Objectif : <5 images ≥50 ms/min (≤14/180 s), 0 ≥60 ms, p50 ≤39 ms.

## Distribution exacte (tranches de 1 ms ; 8 images >70 ms, max 80,5)

| tranche | n | % | tranche | n | % | tranche | n | % |
|---|---:|---:|---|---:|---:|---|---:|---:|
| 25–26 | 0 | 0.00 | 40–41 | 453 | 10.29 | 55–56 | 0 | 0.00 |
| 26–27 | 0 | 0.00 | 41–42 | 464 | 10.54 | 56–57 | 4 | 0.09 |
| 27–28 | 0 | 0.00 | 42–43 | 432 | 9.81 | 57–58 | 5 | 0.11 |
| 28–29 | 0 | 0.00 | 43–44 | 295 | 6.70 | 58–59 | 4 | 0.09 |
| 29–30 | 7 | 0.16 | 44–45 | 263 | 5.97 | 59–60 | 2 | 0.05 |
| 30–31 | 1 | 0.02 | 45–46 | 198 | 4.50 | 60–61 | 2 | 0.05 |
| 31–32 | 8 | 0.18 | 46–47 | 123 | 2.79 | 61–62 | 1 | 0.02 |
| 32–33 | 22 | 0.50 | 47–48 | 80 | 1.82 | 62–63 | 0 | 0.00 |
| 33–34 | 44 | 1.00 | 48–49 | 51 | 1.16 | 63–64 | 0 | 0.00 |
| 34–35 | 104 | 2.36 | 49–50 | 23 | 0.52 | 64–65 | 1 | 0.02 |
| 35–36 | 210 | 4.77 | 50–51 | 25 | 0.57 | 65–66 | 3 | 0.07 |
| 36–37 | 312 | 7.09 | 51–52 | 10 | 0.23 | 66–67 | 3 | 0.07 |
| 37–38 | 364 | 8.27 | 52–53 | 12 | 0.27 | 67–68 | 0 | 0.00 |
| 38–39 | 391 | 8.88 | 53–54 | 4 | 0.09 | 68–69 | 0 | 0.00 |
| 39–40 | 470 | 10.67 | 54–55 | 4 | 0.09 | 69–70 | 0 | 0.00 |

## Cumul

| seuil | n | % |
|---|---:|---:|
| ≤30 | 7 | 0.16 |
| ≤32 | 16 | 0.36 |
| ≤33,4 | 50 | 1.14 |
| ≤35 | 186 | 4.22 |
| ≤37 | 708 | 16.08 |
| ≤40 | 1 933 | 43.90 |
| ≤45 | 3 840 | 87.21 |
| ≤50 | 4 315 | 98.00 |

## Le corps est continu, pas quantifié

Le corps s'étale de 34 à 45 ms sans pic à 33,3/50/66,7. Classes : 1 vb 1,09 %, 2 vb 96,96 %, 3 vb 1,75 %, 4 vb 0,20 % ; résidu modulo 16,67 médian 7,21 ms (uniforme 8,33), distance au multiple le plus proche 5,70 ms. Le submit n'est pas verrouillé au vblank, seule la présentation l'est.

## Gain de p50 nécessaire pour <5/min

| gain uniforme | seuil équivalent | ≥50 restants | /min |
|---:|---:|---:|---:|
| 5,0 | 55,0 | 33 | 11,0 |
| 7,2 | 57,2 | 28 | 9,3 |
| 10,0 | 60,0 | 18 | 6,0 |
| 12,0 | 62,0 | 15 | 5,0 |
| **14,89** | **64,89** | **14** | **4,67** |

Uniforme : **−14,89 ms**, p50 40,60→25,71. Multiplicatif : **×0,7705 (−22,95 %)**, p50→31,28, soit **−9,32 ms**.

## Corps vs queue

| classe | n | % des ≥50 | /min | nature |
|---|---:|---:|---:|---|
| 50–60 ms | 70 | 79,5 | 23,3 | corps (2 vb raté de 0–10 ms) |
| ≥60 ms | 18 | 20,5 | 6,0 | queue additive |
| dont ≥65 ms | 14 | 15,9 | 4,7 | plancher incompressible |

La queue seule (6,0/min) dépasse le budget : **aucun gain de médiane ne passe <5/min sans retirer ≥4 des 18 stalls** ; 0 ≥60 exige les 18 (ou 30,6 ms uniformes, absurde). Inversement, retirer les stalls ne suffit pas : le corps doit gagner ~10 ms pour effacer le 50–60. **Il faut les deux**.
