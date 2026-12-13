# CHARGE-CALIBRATION — `CHARGE_DPF`/`CHARGE_BAND`, 25 manches archivées

Lecture seule. 25 manches `fair-session-*` uniques ; 19 avec tardif
≥20 s (`frames.bin`). Court = garde `[lo, lo+6,5]`, 2–3 flips.

**`draws/flip` court : mauvais proxy.** ρ(court, tardif)=0,22 ; interpolé
0,12 ; pente `counters` 0,22 ; `draws/image` précoce 0,03. Plein fenêtre
ρ=0,98. Le court est quantifié (1000,0…1166,7) et les régimes ne divergent
qu’à 15–25 s. Garde 1083±15 %=[921, 1245] : 0/14 faux rejets, 0/5 attrapés.

| Régime tardif | n | Tardif méd (p10–p90) | Court méd (p10–p90) | Plein méd |
|---|---|---|---|---|
| BAS ≈999 | 5 | 989 (972–1012) | 1000 (1000–1133) | 993 |
| HAUT ≈1154 | 9 | 1150 (1116–1168) | 1042 (1000–1092) | 1072 |
| AUTRE | 5 | 1072 (967–1251) | 1000 (1000–1133) | 1033 |

**Bandes.** Tardif `CHARGE_BAND` ±10 % : **inchangé** — 0/14 faux rejets
(5/5 BAS dans [899, 1099], 9/9 HAUT dans [1039, 1269]), attrape >20 %
(1250, 1252 hors BAS ; 907 hors HAUT) ; BAS↔HAUT=+15,5 %, d’où ±10 %.
Garde courte : **centre 1050, ±25 %=[788, 1313]** (0/25 faux rejets) ;
plus étroit rejette du normal (max 1167) sans rien séparer. Aucun
indicateur à ~10 s ne sépare BAS/HAUT : garde grossière (gel/casse),
tri post-manche sur le tardif.
