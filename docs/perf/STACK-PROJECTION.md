# STACK-PROJECTION — jalon ≥3 vb ≤5 % à image identique (aucun run)

**Verdict.** ≤5 % : oui @1000 en cumul réaliste, limite @1150, jamais robuste sans ABBA. ≈0 : non (manque ≥19 ms). Tout dépend de `mirror-lite` sur Xbox, jamais mesuré.

| Levier | ms/img | Statut |
|---|---:|---|
| `mirror-lite` | 7,7–8,5 | mesuré banc RADV seulement |
| `ringmap` | 1,5–2,5 | estimé, non testé |
| `texmemo2` | 1,24 | borne poste, non testée |
| `vslots2` | 1,47 | borne poste, non testée |
| `bindmemo` | 0,38 | borne poste, non testée |
| `unifone` | 0 | **mesuré Xbox nul** |
| `drawbatch` | 0,5–2 | non mesuré |
| `counterbatch` | — | non chiffré |

**Cumul** (chevauchements inclus) : réaliste ≈14,1 ms (8,1+2,0+1,24+1,47+1,25 ; `bindmemo` exclu, déjà dans `mirror-lite` ; `unifone`/`counterbatch` 0) ; optimiste ≈16,1 ms. Besoin `VB-SAVING-SIM` (estimé) : ≤5 % = 8,5–15,6 ms ; ≈0 = 34,8–49,8 ms.

**Projections** (base 33 % @1000, 53 % @1150 ; σ 6,8 pts). ≥3 vb @1000 : réaliste ≈0–2 %, optimiste ≈0–1 %. @1150 : réaliste ≈1–5 %, optimiste ≈0–4 % (jalon arithmétique, non robuste). ≥4 vb : estimé 1,2–3,0 % → ≈0–2 %, **0 strict impossible** (k≥62 ms) ; tick exact 26,8 % (attentes 43–118 ms) quasi inchangé.

**Priorités.** Mesurer d'abord `mirror-lite` (ABBA Xbox) : effondrement type `unifone` (2,41→0) ⇒ cumul ≲8 ms, jalon perdu même @1000. Plus incertain : `drawbatch` (0–2 ms, contigus inconnus).
