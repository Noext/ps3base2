# FINAL-PROJECTION — trois leviers, un jalon, pas l'objectif

Leviers (ms/img) : `mirror-lite` 7,7–8,5, mesuré au banc seulement ; `ringmap` 1,5–2,5 ; `frustumcull` 3,7–6,2, borné par la part hors champ réelle (30–50 % supposée, inconnue). `mirror-lite` peut s'effondrer comme `unifone` (2,41→0 en session) : le pessimiste le compte à 3 ms.

| Scénario | `mirror-lite` | `ringmap` | `frustumcull` | Cumul | ≥3 vb @1000 | ≥3 vb @1150 | Jalon ≤5 % |
|---|---:|---:|---:|---:|---:|---:|---|
| Pessimiste | 3,0 | 1,5 | 2,0 | **6,5** | ~4–18 % (~8) | ~15–35 % (~22) | Non @1150 ; incertain @1000 |
| Médian | 6,0 | 2,0 | 4,0 | **12,0** | ~1–5 % (~3) | 2,4–7,0 % (~5) | Oui @1000 ; indécis @1150 |
| Optimiste | 8,5 | 2,5 | 6,2 | **17,2** | ~0–3 % (~1) | ~1–4 % (~2) | Oui aux deux charges |

Lecture : `VB-SAVING-SIM` — ≤5 % exige k = 9,0 ms (A) à 15,6 ms (A1) à charge haute (réf. 56 %) ; k = 12 donne 2,4–7,0 %. À 1000, base ≈33 % ; 150 draws ≈23 pts (0,153 pt/draw) ≈3–4 ms. Fourchettes A/A1, pas IC.

## Décision par session

- Après `mirror-lite` : voie confirmée ou effondrée (Δdraw IC<0, `hash_hits>0`, pixels identiques) ; si effondrée, cumul max ≈8,7 ms, jalon haute charge perdu.
- Après `ringmap` cumulé : additivité vérifiée en Δdraw (1,5–2,5 ms seuls, sous seuil en ≥3 vb).
- Après `frustumcull` : `skipped/kept` tranche la part hors champ ; jalon atteignable sans toucher au rendu.

## Hors de portée, même en optimiste

17,2 ms ≪ 35–50 ms pour ≤0,5 %, 62–539 ms pour zéro strict (`VB-SAVING-SIM`, queues 581 ms). L'objectif ≈0 (0 ≥50 ms, 100 % ≤33,4 ms) reste impossible sans attaquer `record` (13–17 ms/img, bundles) — ≤5 % n'est pas l'objectif.

> **Maxime :** en optimiste, ≤5 % aux deux charges ; en médian, seulement à charge 1000 ; ≈0 dans aucun scénario — à condition que `mirror-lite` tienne en session et que le hors-champ réel ≥30 %, sinon bundles ou cible revue.
