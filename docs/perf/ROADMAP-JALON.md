# ROADMAP-JALON — ≥3 vb ≤5 % à image identique (aucun run)

**État.** `LOAD-CURVE` : 33 % à 1000 draws/image, 53 % à 1150. Fenêtre 20 s, σ = 6,8 pts à charge fixée ; verdict si |Δ| > 6,1 pts (BA) / 4,3 pts (ABBA), |A1−A2| ≤ 5 pts. Besoin : 9–16 ms pour ≤5 % (`VB-SAVING-SIM`). Effets projetés solo, non additifs garantis.

| # | Levier, gain ms/img (cum.) | ≥3 vb @1000/@1150 | Session | Passage / risque |
|---|---|---|---|---|
| 1 | `mirror-lite`, 7,7–8,5 (7,7–8,5) | 3–6 %/8–14 % | BA 8 min | Δ IC95<0, captures, 0 `DEVICE_LOST` / jamais mesuré Xbox |
| 2 | `ringmap`, 1,5–2,5 (9,2–11,0) | 1–4 %/5–10 % | ABBA 16 min | idem / en build, aucune DLL NAS |
| 3 | `texmemo2`, 1,24 (10,4–12,2) | 0–3 %/3–8 % | ABBA 16 min | idem + `saved>0` / mémo sans état partagé = 0 |
| 4 | `vslots2`, 1,47 (11,9–13,7) | 0–2 %/2–6 % | ABBA 16 min | idem + préflight rejoué / entrelacement supposé |
| 5 | `drawbatch`+`counterbatch`, 0,5–2 (≈12–16) | 0–2 %/1–5 % | ABBA 16 min | idem + draws inchangés / contigus inconnus, ordre |
| 6 | `pipecache` re-vérif., −1,83 Δgap confirmé | ≈inchangé | deux-boots ≤960 s | boot2 `loaded>0` / effet vb neutre prévisible |

**Jalon.** Projeté franchi dès l'étape 1 à 1000 draws (non robuste, σ = 6,8 pts), solidement à l'étape 2, aux deux charges à l'étape 4 — à prouver par ABBA, jamais au cumul théorique. Échec = ne pas empiler.

**Hors périmètre sans accord de Maxime** : retrait de draws (culling/LOD/fréquence, `lodcull` −10…−25 % ≈ −3…−8 ms ; requis −27…−35 %). Aucune catégorie image-identique ≥10–20 % prouvée (`DRAW-COUNT-REDUCTION`).
