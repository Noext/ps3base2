# TRIAGE — ordre Xbox, seuils d'effet : le seuil de 5 % ne se prouve pas sur un ABBA unique (aucun run)

Réf. **39,78 ms/image** ; +5 % fps ⇔ **levier seul ≥1,89 ms**.
Stack : −6,4 ms. Bruit entre-démarrages mesuré (2 A/A BA, même code,
`AA-NOISE-2026-12-12.md`) : Δfps = **+8,96 %** (22:28) puis **−8,63 %**
brut crosscheck (**−9,48 %** script session ; apparié 10 % :
+4,75 % / −9,89 % ; aligné 1200 : +7,14 % / −13,14 %) → σ_manche
≈ 7–10 pts (s_Δ ≈ 12–14 pts). **Pas de biais d'ordre fixe** : à ordre
BA constant le signe s'inverse. Un Δ unique (BA, ABBA ou apparié)
entre −10 % et +10 % est dans le bruit entre-démarrages. Prouver
+5 % exige soit n répétitions (n≈16 paires borne optimiste à σ=10 % ;
n≈32–65 à puissance 80 % au σ mesuré), soit une comparaison
intra-session (kill-switch vivant). Un ABBA unique (2 manches/bras,
SE ≈ σ_manche) ne conclut donc pas ; il reste utile comme
screening (dérive intra-session, spikes), pas comme preuve ≥5 %. Le
critère « ≥5 % apparié IC∌0 » ne s'applique qu'à une estimation
poolée sur n répétitions ou intra-session. **Lecture spikes** : le
taux ≥50 ms de la référence varie de 2,2 à 12,5 % entre sessions
(4,09→3,40 % en AA 22:28, 6,25→7,42 % en AA 23:12) → une manche A
anormalement lente se signale, ne se lit pas comme un effet.

| Candidate | Borne haute (ms/img) | Mécanisme / preuve déjà là | Pixel | Coût | P(≥5 %) |
|---|---|---|---|---|---|
| `pollless-2120` | **prometteur, non prouvé** | ≥50 ms : 1,09 % (B) vs réf saine 1,88–2,20 % (A/A) ⇒ **÷~2 plausible, pas ÷8** (la manche A pollless, 8,83 %, 21,05 fps vs 23,16 en A/A, était anormale) ; fps +15 % observé : la correction « −~9 % biais d'ordre » est **retirée** (pas de biais d'ordre fixe démontré : Δ AA BA = +8,96 % puis −8,63 %/−9,48 %, `AA-NOISE-2026-12-12.md`) ⇒ effet compatible avec le bruit entre-démarrages, non quantifié ; paire appariée invalide (draws/flip −14,2 %) ⇒ rejouer (n répétitions ou intra-session) | a P0 | n répétitions / intra-session | **moyenne** : seul levier à effet documenté sur les spikes ; le « +6 % » n'est pas établi (dans σ_manche ≈ 7–10 pts) |
| `submitbatch2-2126` | **2,0** (0–1,9 µs/draw) | 1 `QueueSubmit`/trame vs ~4 ; `chunkpost` 6,66 µs/draw dont `Finish` ~76 % non adressé → seul `Submit` supprimé (`PASS-COUNT`) ; préflight OK, non testé | c* P2 | ABBA | **moyenne** : seule borne ≥1,89 hors cumul ; si `Submit`<15 % du poste → <1 ms |
| `unifone-2206` | 2,41 (2,30 µs/draw) | 4 `ring_reserve`+resize → 1 bloc/draw (`DRAW-COST`) ; non testé | c P2 | ABBA | **moyenne** : borne calée sur poste mesuré, mais P2 avant verdict fps |
| `statememo-2023` | n.i., ≤3,19+1,73* | mémo BG/VB/IB sur encoder unique ; `before` bind 3,19 hors `record` | b P1 | ABBA | basse : aucun poste isolé ; `saved=0` possible |
| `precreate-probe-2021` | ~0 en médiane | supprime F1 (11/41 spikes ≥50 ms, `SLOWCREATE` méd. 139 ms) : effet histogramme, pas médiane | a P0 | ABBA | basse (médiane) ; **haute sur critère ≥50 ms = 0** |
| `putspin-2015` | ≤17,76 théorique | réveil `put` FIFO ; F2 = 5/41 spikes à wait 40–64 ms, cause non prouvée (`WAIT-MAP`) ; hits à prouver | a P0 | ABBA | basse : spin 75 µs ≠ attente 40–64 ms |
| `texbatch-2050` | ≤3,83, visé ~0 | uploads différés/flush avant submit = lissage, `upload_bytes` inchangé ; spikes début de marche | c P2 | ABBA | basse (médiane) ; moyenne sur ≥50 ms |
| `texmemo2-2134` | 1,24 (1,18 µs/draw) | vues/sampler resservis si clé complète (`DRAW-COST`) ; non testé | c P2 | ABBA | basse seule (<1,89) |
| `vslots2-2156` | 1,47 (~1,40 µs/draw) | `SetVertexBuffer` dense évité ; non testé | c P2 | ABBA | basse seule (<1,89) |
| `chunkbudget-2056` | ≤1,9 négatif possible | flush à budget temps 8 ms vs coupe quadratique à 800 (rejeté : 3 vb 13→57 %) | a P0 | ABBA | basse |

\* `statememo` : borne = postes `before` entiers, jamais atteignable.

## Vagues

1. **D'abord** : `pollless` → `submitbatch2` → `unifone` →
   `statememo` (seuls `submitbatch2`/`unifone` franchissent 1,89 ms
   seuls ; `statememo` tranche le poste `before`, 3,19 ms).
2. **Réserve** : `precreate-probe`, `texbatch` (spikes, pas médiane),
   `putspin` si hits, cumul `texmemo2`+`vslots2` (2,7 ms si disjoints).
3. **Écartées** : `pollonce` (doublon) ; `chunk800/0/1600` ;
   `interleave`=`vtxoffload` (doublon, classe d) ; `clearless` ;
   `ringbatch`/`bindmemo`/`pipememo` (≤0,38 ms) ; `sublock`/
   `earlypresent` (d) ; affinité/priorités/threads/ring/taille
   (≤1 ms ou réfutés) ; `flipdecouple`/`bindlayout`/`vtxcache2`
   (perte/neutre).

## Ordre des 6 premières sessions

| # | Session | Contenu | Budget |
|---|---|---|---|
| 1 | S1 `pollless` (A1,B1) | ABBA moitié 1 | ≤10 min |
| 2 | S2 `pollless` (B2,A2) | ABBA moitié 2, pooled | ≤10 min |
| 3 | S1 `submitbatch2` (A1,B1) | idem | ≤10 min |
| 4 | S2 `submitbatch2` (B2,A2) | idem | ≤10 min |
| 5 | S1 `unifone` (A1,B1) | idem | ≤10 min |
| 6 | S2 `unifone` (B2,A2) | idem | ≤10 min |

**Arrêt** : pas d'arrêt « Δ<+5 % après un ABBA » (un ABBA unique ne
prouve ni n'infirme +5 %, SE ≈ 9 pts) ; arrêter sur effet estimé
poolé intra-session ou sur n répétitions (IC95 incluant le bruit
entre-démarrages, cf. `AA-NOISE-2026-12-12.md`), dérive intra-session
ou preuve pixel en échec. Budget « 2 sessions ≈16 min/candidat »
(48 min pour 3 candidats) = screening seulement, pas preuve ≥5 %.
Cumul par stack ensuite.
