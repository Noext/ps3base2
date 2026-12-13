# NIGHT-SESSIONS — toutes les sessions GTA de la nuit (13 déc., aucun run)

Fenêtre 20 s `[t_inj+5,20 ; +25,20]`, vb estimé `round(gap/16,667)` (sauf framebudget B, log) ; charge = draws/image 20 s ; ajusté@1000 = brut + pente intra-manche 20 s·(1000−charge) ; `Δ draw` = moyenne 20 s. † = log compteurs (sans `frames.bin`). **INVALIDÉE-lisible** = équité rejetée, 20 s comparable ; **INEXPLOITABLE** = sans `frames.bin`/A/B ou sources ≠.

| Heure | Ordre | A → B | Charge A/B | ≥3 vb brut A→B (Δ) | ≥3 vb @1000 A→B (Δ) | ≥4 vb brut A→B | Δ draw ms | Verdict | Raison (validité) |
|---|---|---|---:|---|---|---|---:|---|---|
| 20:52 | BA | `unversioned` → `pollless-1927` | 1291† / 1088† | n/a | n/a | n/a | −5,6† | rejetée compteurs | **INEXPLOITABLE** : pas de `frames.bin`, fenêtres non comparables, charge −16 % |
| 22:28 | BA | `c36ba73b` → `witness-1950` (A/A) | 1159† / 1031† | n/a | n/a | n/a | n/a | `unknown` (crash script) | **INEXPLOITABLE** : erreur syntaxe après A, aucun verdict/`frames.bin` |
| 23:12 | BA | `unversioned` → `witness-1950` (A/A) | 1183† / 1101† | n/a | n/a | n/a | +0,6† | biais-suspect | Témoin biais d'ordre (−9,48 % fps) ; vb **inexploitable** (pas de `frames.bin`) |
| 23:33 | BA | `unversioned` → `pollless-2120` | 1024† / 1307† | n/a | n/a | n/a | +8,0† | rejetée/perte | **INEXPLOITABLE** : pas de `frames.bin`, draws/flip +27,7 % (alerte) |
| 00:16 | ABBA | `frames-hist-2155` → `pipecache-disk-2350` | 1019 / 962 | 35,2 → 21,4 (−13,8) | 32,0 → 27,6 (−4,4) | 2,2 → 2,4 | −0,3 | invalide équité | **INVALIDÉE-lisible** : A1/A2 fenêtre 5,4 % > 2 % ; 20 s \|A1−A2\|=3,0 pts |
| 01:35 | BA | `frames-hist-2332` → `finishgate-fix-0038` | 1008 / 957 | 47,6 → 39,6 (−8,0) | 46,1 → 48,2 (+2,1) | 4,1 → 3,5 | −7,6 | rejetée compteurs | Équité comparable ; buckets absents ; 20 s inverse plein-fenêtre (+4,06 ms gap) → à rejuger (P2) |
| 01:48 | BA | `frames-hist-2332` → `framebudget-hist-0117` | 948 / 1004 | 33,1 gap → 59,3 log (refusé) | — (sources ≠) | 2,4 → 25,7* | +8,6 | rejetée compteurs | Équité comparable ; Δ vb **refusé** (gap≠log) ; sonde B seule lisible |
| 02:24 | BA | `frames-hist-2332` → `gridanchor-hist-0025` | 1040 / 1046 | 42,2 → 38,0 (−4,1) | 36,4 → 31,5 (−4,9) | 3,2 → 2,7 | 0,0 | rejetée compteurs | **INVALIDÉE-lisible** : `k_resync` 27,8 %, GVBS1 absent ; grille <1 ms, levier écarté |
| 02:36 | BA | `frames-hist-2332` → `fifospin-hist-0214` | — / 1005 | — → 31,4 | — → 30,5 | — → 3,9 | n/a | abort A (menu) | **INEXPLOITABLE** : A bloquée, B seule, `spins=sleeps=0` (code mort) |
| 03:20 | BA | `frames-hist-2332` → `unifone-hist-2332` | 1010 / 973 | 21,9 → 37,0 (+15,1) | 20,7 → 40,3 (+19,6) | 2,3 → 1,6 | −1,9 | rejetée compteurs | Brut 20 s lisible ; régime tardif AUTRE (1072 vs 1001), apparié plein <50 % → **non concluant** (P1 ABBA) |
| 04:08 | ABBA* | `frames-hist-2332` → même DLL (A/A) | 954 / 1007 | 35,5 → 51,3 (+15,8) | 43,9 → 50,0 (+6,0) | 2,4 → 3,2 | +1,5 | interrompue avant A2 | **INVALIDÉE-lisible** : pas d'A2 (shell tué) ; par manche, ≥3 vb suit la charge |
| 04:31 | BA | `frames-hist-2332` → `drawgroups-0152` | 1317† / 1167† | n/a | n/a | n/a | −0,3† | invalide équité | Fenêtre +11,2 % ; vb **inexploitable** (pas de `frames.bin`) ; mesure `drawgroups:` B seule lisible |
| 04:41 | BA | `frames-hist-2332` → `counterbatch-0320` | 1033 / 979 | 43,3 → 44,2 (+0,9) | 36,7 → 48,3 (+11,6) | 1,8 → 9,3 | +0,9 | invalide équité | **INVALIDÉE-lisible** : fenêtre équité +20,5 %, fenêtres 20 s comparables (n=393/471) ; levier actif, neutre |
| 05:00 | BA | `frames-hist-2332` → `drawbatch-0329` | — / — | n/a | n/a | n/a | n/a | abort nav B×2 | **INEXPLOITABLE** : app arrêtée en nav, monde non atteint, aucune manche |

\* framebudget B en estimé-gap : ≥3 vb 50,6 %, ≥4 vb 28,1 % — toujours incomparable à A-gap pour Δ≥4 (attente du tick log ≠ gap).

## Ce que la nuit a appris sur la mesure

La charge explique l'essentiel : à DLL égale (04:08), ≥3 vb suit `draws/image` (r=0,97, pente ≈0,15–0,20 pt/draw, résidus ≤6 pts) ; le « bruit » 24–59 % disparaît à charge fixée. Le biais d'ordre BA existe (−9,48 % fps à code égal, 23:12) : tout verdict BA mono-session reste suspect. La fenêtre 20 s est la bonne (spread 9,1 % ; divergence dès 15 s ; |A1−A2| 13,4→3,0 pts), mais l'équité reste à corriger : seuils ±10 %/2 % cassent counterbatch et pipecache.
