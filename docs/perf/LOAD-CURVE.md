# LOAD-CURVE — `% ≥3 vb` suit la charge, toutes DLL

Analyse longue, aucun run. Fenêtre marche, vb estimé `round(gap/16,667)`, charge `draws/image` tardif ≥20 s. 19 manches `frames.bin` exploitables ; sans `frames.bin` exclues. `framebudget-B` exclue du fit : source `log` exacte (`≥4 vb` 26,8 % vs 2,1 % ailleurs).

## Nuage (trié par charge)

| draws/img tardif | % ≥3 vb | % ≥4 vb | manche (DLL) |
|---:|---:|---:|---|
| 976 | 24,2 | 1,7 | nopace A (2332) |
| 989 | 34,0 | 2,5 | fifospin B |
| 1001 | 26,7 | 1,2 | unifone A (2332) |
| 1019 | 24,3 | 1,9 | finishgate A (2332) |
| 1058 | 35,9 | 1,8 | aa-abba B2 (2332) † |
| 1073 | 41,3 | 0,9 | unifone B |
| 1110 | 51,7 | 1,6 | aa-abba A1 (2332) † |
| 1117 | 46,3 | 4,9 | pipecache A1 (2155) |
| 1131 | 56,7 | 1,0 | spikestack2 B |
| 1138 | 40,7 | 1,5 | pipecache B1 |
| 1150 | 57,4 | 1,5 | framebudget A (2332) |
| 1158 | 58,8 | 3,0 | gridanchor A (2332) |
| 1164 | 64,9 | 2,4 | finishgate B |
| 1167 | 55,2 | 2,3 | gridanchor B |
| 1169 | 59,7 | 1,4 | pipecache A2 (2155) |
| 1250 | 66,9 | 2,5 | aa-abba B1 (2332) † |
| 1252 | 61,3 | 2,5 | nopace B |
| 907 | 32,4 | 3,4 | pipecache B2 ‡ |
| 969 | 51,5 | 28,4 | framebudget B ‡ |

† session A/A 04:08. ‡ hors fit.

## Fit, DLL, bruit à charge fixée

Fit principal (N=18) : `≥3 vb ≈ −103 + 0,136 × draws/image`, R²=0,79, r=0,89, ρ=0,92, résidu sd 6,8 pts [−11 ; +12]. Logistique `logit(p)=−0,16+0,58·(x−1100)/100`, même table ±1 pt. `2332` seul (N=8) : `−154+0,181x`, R²=0,95, sd 4,4 pts (conforme `AA-RESULT-0408`). Hors pipecache-B2 (charge non monotone, tranches 635–734) : `−129+0,159x`, R²=0,85, sd 5,9 pts.

DLL : shift reste vs 2332 +3,3 pts (p=0,33 ; hors B2 +1,1 pt, p=0,72) ; pentes séparées p=0,27 hors B2. Pipecache ABBA : Δ brut −16,5 pts = Δcharge −121 × 0,136 ; résiduel ≈0. Seule exception : framebudget-B. **La charge seule compte** ; verdict à charge fixée.

`≥4 vb` plat ≈2,1 % (pente ≈0, t=0,04), sd 1,0 pt : bascule 2→3 vb, pas 3→4 vb.

| draws/img | ≥3 vb attendu | IC95 moyenne | ≥4 vb |
|---:|---:|---:|---:|
| 950 | 26 % | [20 ; 33] | 2,1 % |
| 1000 | 33 % | [28 ; 38] | 2,1 % |
| 1050 | 40 % | [36 ; 44] | 2,1 % |
| 1100 | 46 % | [43 ; 50] | 2,1 % |
| 1150 | 53 % | [49 ; 57] | 2,1 % |
| 1200 | 60 % | [55 ; 65] | 2,1 % |

IC95 : droite N=18 (t, df=16). Une manche future : intervalle de prédiction ±15 pts.

Bruit : brut sd 18,1 pts (historique), 14,4 pts ici ; **à charge fixée σ ≈ 6,8 pts** (5,9 hors B2 ; 4,4 pour 2332), vs 1,3 pt binomial. L'essentiel du « bruit de boot » était de la charge.
