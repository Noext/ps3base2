# VERDICT-JOURNAL — journal des verdicts (13 déc., aucun run)

Méthode finale (`METHOD-V3`, `REPLAY-FIXED-EQUITY` 05:33) : fenêtre 20 s `ly-@0.20:25`, ≥300 images/manche, équité = fenêtre demandée (span signalé, non rejetant), verdict sur `% ≥3 vb` et `% ≥4 vb` **ajustés @1000 draws/img** (domaine 950–1200), seuils 6,1 pts simple / 4,3 pts ABBA poolé, `|A1−A2|≤5 pts`, plus `Δdraw` et le compteur du levier. Le brut plein-fenêtre ne décide plus.

**Prouvé** = mécanisme exercé et vb ajustés cohérents au-delà du seuil. **Non concluant** = sous le seuil ou IC incluant 0 : statut « à refaire ». Les bruts plein-fenêtre de `finishgate`/`nopace` ne survivent ni à la fenêtre 20 s ni à la charge fixée : rouverts en ABBA, pas confirmés.

| Levier | Famille | Date/heure | Résultat brut | À charge ajustée @1000 | Statut final | Raison (1 ligne) |
|---|---|---|---|---|---|---|
| `pipecache` | pipelines | 13/12 00:16 ABBA | ≥3 vb 35,2→21,4 % (−13,8) ; Δgap −1,83 ms [−3,19 ; −0,66], max 581→180 ms | 32,0→27,6 % (−4,4) | **prouvé** | Créations pipelines →~0, Δdraw −1,48 ms (`record` 104 %) : mécanisme et vb concordent (B2 exclue, scène). |
| `finishgate` | attente | 13/12 01:35 BA | 47,6→39,6 % ; plein-fenêtre Δgap +4,06 ms, spikes/min +81 % | 46,1→48,2 % (+2,1) | **à refaire** | La 20 s inverse le plein-fenêtre, mais buckets absents (0 ligne) : rebuild vérifié au binaire, puis ABBA (P2). |
| `nopace` | attente | 13/12 03:02 BA | 24,2→61,3 % plein-fenêtre (+37,1) | 46,6→46,8 % (+0,2) ; apparié 20 s −11,1 (couv. 50 %) | **à refaire** | +37,1 = charge tardive 976→1252 draws/img ; à charge fixée, neutre : l'effet grille se rejoue en ABBA. |
| `unifone` | draw/record | 13/12 03:20 BA | 21,9→37,0 % (+15,1) | 20,7→40,3 % (+19,6), régime tardif AUTRE | **à refaire (non concluant)** | Exercé (1 réserve/draw, 0 directe) mais Δdraw −0,027 ms, IC ∋ 0, couverture appariée 34,6 % <50 % (P1 ABBA). |
| `counterbatch` | draw/record | 13/12 04:41 BA | 43,3→44,2 % (+0,9) | 36,7→48,3 % (+11,6, descriptif) | **clos-neutre** | Actif (~15 M d'updates épargnées), Δdraw IC ∋ 0 : équité corrigée comparable, aucun gain à charge fixée. |
| `pollless` | draw | 12/12 23:33 BA | n/a (`frames.bin` absent) ; compteurs 226 vs 48 spikes/min | n/a | **invalide** | Log seul, draws/flip +27,7 % : inexploitable ; le rejet compteurs n'est pas probant (P3 optionnel, ABBA). |
| `vslots2` | draw/record | 13/12 05:02 BA | 21,6→52,7 % | 21,1→43,5 % (+22,4) | **à refaire** | `rejete` compteurs (pipelines non plats) et vb défavorable en BA : ABBA requis avant tout cumul. |
| `gridanchor` | attente | 13/12 02:24 BA | 42,2→38,0 % (−4,1) | 36,4→31,5 % (−4,9) | **invalide** | `k_resync` 27,8 % >10 %, GVBS1 absent ; grille précise <1 ms en régime normal, cause écartée. |
| `fifospin` | attente | 13/12 02:36 BA | B seul 31,4 % | B seul 30,5 % | **invalide** | A abortée au menu ; B `spins=sleeps=0` ×71 : code mort sous fps-unlock, aucun A/B. |
| `spikestack2` | pile (a/e) | 13/12 02:48 BA | B seul 44,8 % | B seul 52,0 % | **invalide** | A abortée au menu, aucun A/B ; la pile inclut `unifone` (nul) : ne relancer qu'en ABBA complet. |
| `drawbatch` (`drawbatch-0329`) | draw | 13/12 05:00 BA | n/a | n/a | **invalide** | Crash (manche B avortée avant le monde), `merged` non prouvé : interdite ; `drawbatch-fix-0525` à valider. |
| `drawgroups` | sonde | 13/12 04:31 BA | n/a (sans `frames.bin`) | n/a | **invalide** | Mesure seule : v1+v2 59,6 % (7,35 ms/img projeté), distance `d_unk` 100 % non concluante ; refaire avec `drawgroups-fix`. |
| `ringmap` (`ringmap-0455`) | record | — (non lancé) | n/a | n/a | **invalide** | Code corrompu (re-map impossible, repli invalide), non lancé : hors jeu jusqu'à `ringmap-fix`. |
| `mirror-lite` | draw/record | 13/12 06:21–06:37 ABBA | 15–16 µs/draw vs 14,3 réf. (aucun gain) ; `hash_hit_pct` 99 (clé marchait) ; `memo_hits` 11 % (187 k / 1,65 M) | n/a — clos sur µs/draw | **clos-neutre** | Banc RADV non transféré sur D3D12 Xbox, comme annoncé par `MIRROR-TRANSFER-PROBABILITY` : aucun Δ µs/draw négatif, pas de levier. Voir `MIRROR-LITE-RESULT`. |
| `frustumcull` | cull | — (à mesurer) | n/a | n/a | **à mesurer (campagne pixel)** | En attente de campagne pixel ON/OFF ≥200 paires identiques avant tout verdict vb. |
| `stageu-lite` | draw | — (en build) | n/a | n/a | **en build** | Piste ouverte sans verdict, md5/taille à compléter au dépôt. |

**Encore à mesurer, dans l'ordre** : 1. `stageu-lite` (lot isolé `_STAGEU`, 1–2 µs/draw attendus, en build) ; 2. `frustumcull` (5–15 % de draws hors champ → 1–2 ms nets ; campagne pixel ≥200 paires avant verdict vb). `mirror-lite` est clos-neutre (15–16 µs/draw vs 14,3 réf., `hash_hit_pct` 99, `memo_hits` 11 % ; banc RADV non transféré, `MIRROR-TRANSFER-PROBABILITY` confirmé — voir `MIRROR-LITE-RESULT`).

**Cumul réaliste et jalon** : `pipecache` prouvé −1,83 ms + `stageu-lite` 1–2 + `frustumcull` 1–2 = **4–6 ms**, contre 9–16 ms requis pour ≤5 % d'images lentes. **Aucun levier à image identique restant ne peut atteindre le jalon** ; l'objectif strict est inatteignable sans changer d'architecture ou retirer des draws visibles. Recommandation : livrer `pipecache` + ce qui se confirme (`stageu-lite`, `frustumcull`) et poser l'arbitrage à Maxime maintenant (écart visuel accepté, cible révisée, ou changement d'architecture) plutôt que de continuer à mesurer. `ringmap` reste corrompu hors jeu.
