# DRAW-DEDUP — doublons exacts de draws dans la même image

Analyse seule : aucun run.

**Archives : indécidable.** Aucune ne journalise l'identité d'un draw (pipeline, bind group, offsets), donc aucune clé répétée par image n'est comptable — déjà noté « n/a non mesuré » (`DRAW-COUNT-REDUCTION`).

| Archive | Clé/draw ? | Compteur réel |
|---|---|---|
| `drawgroups-0152` | non | marges taille `v1..v5` + µs/classe (60 `present()`) |
| `drawbatch` | consécutifs seuls | `merged/refused` (état/taille/autre) /5000 draws ; session avortée, 0 ligne, refus « different pipeline » |
| `framebudget` | non | agrégats/image : draws, `draw_ms`, top5 |
| `mirror-lite` | bind group seul | `hash_hit` 99 % = réemploi BG, sans offsets ni géométrie |
| Logs B ×24 | — | 0 ligne offset/pipeline par draw |

**Borne** (1061 draws/img, draw 23,5 ms/img ; gap = 0,46 × draw ; ≥3 vb @1000 = 33,3 %) :

| Doublons | draws/img | −draw | −gap | ≥3 vb @1000 |
|---:|---:|---:|---:|---:|
| 5 % | 53 | 1,18 ms | 0,54 ms | 30,9 % (−2,4 pts) |
| 10 % | 106 | 2,35 ms | 1,08 ms | 28,4 % (−4,9 pts) |
| 20 % | 212 | 4,70 ms | 2,16 ms | 23,8 % (−9,5 pts) |

Jalon ≤5 % = 11,6 ms de gap : 20 % de doublons = 19 % du budget.

**Sonde minimale** (ride-along) : à l'émission wgpu, hash sans allocation (pipeline, VP/FP, bind group, offsets dyn, blend, slots pointeur+offset, base_vertex, comptes, passe) dans table fixe 4096 remise à zéro à chaque `present()` ; doublons exacts/image. Coût <0,3 µs/draw.

**Conclusion** : morte comme levier jalon. GTA émet chaque objet une fois par passe ; un doublon strict suppose un bug moteur, et la borne plafonne à −9,5 pts. Pas de session dédiée.
