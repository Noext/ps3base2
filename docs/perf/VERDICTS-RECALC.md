# Verdicts recalculés au seuil 5 % — sessions archivées

Recalcul : `xbox_ab_crosscheck.py --paired A/ps3base.log B/ps3base.log --match-draws 10`
sur les logs archivés (`xbox-proof/sessions/**`, `fair-session/`). Référence bruit :
A/A 22:28 `+4,75 %` apparié, IC95 `[-2,13 ; +6,29]` à code identique
(`AA-NOISE-2026-12-12.md`, commit `e0859b6d`) — le seuil ±2 % est inutilisable.

Classes : `gain ≥5 % IC∌0` · `neutre (<5 %)` · `perte` · `invalide (draws/flip >12 %)` · `n/a (pas de paire)`.

| Session (archive) | Ancien verdict | Nouveau verdict (seuil 5 %) | Conséquence |
|---|---|---|---|
| `20261212-2052-pollless` (B=`pollless-1927`) | apparié **adopte** `+9,57 %` (seuil 2 %) ; compteurs precreate **rejete** | **invalide** : `+6,64 %` apparié (8 paires), IC `[+0,13 ; +6,48]` ∌0, mais draws/flip ratio `0,858` (−14,2 %) >12 % | **à rejouer en ABBA** (prometteur, non concluant) |
| `archive-manual/20261212-bindlayout-session` (B=`bindlayout-clean-1435`) | **rejete** (`−1,39 %` fps) | **neutre** : `−0,49 %` apparié (11 paires), IC `[-4,24 ; +3,16]` inclut 0, draws/flip ≤10 % | **neutre** — abandonné comme levier |
| `archive-manual/20261212-session-precreate1711b` (B=`precreate-1711b`) | **rejete** (compteurs precreate) | **n/a (pas de paire)** : B crash au boot, monde non atteint (`session.log` ABORT) ; les logs archivés portent `flipdecouple-1656`, autre paire (apparié `−14,53 %`, IC inclut 0 → perte flipdecouple, déjà rejetée) | **rejete** (1711b win32) ; `1711d` posix à tester en ABBA |
| `archive-manual/20261212-frametimeline-session` (manche unique `frames-timeline-1641`) | **invalide** (validation FAIL, CSV vide, sonde non armée ; ABORT console occupée) | **n/a (pas de paire)** : aucune manche A/B | **à rejouer en ABBA** (sonde seule) |
| `chunk800` (`chunk800-1807`, 20:37) | **rejete** (`CHUNK800-REJECT.md` : record ↓, 3 vb 13 %→57 %) | **n/a (pas de paire archivée)** : logs écrits dans `precreate-session/` puis écrasés à 20:52, absents de `sessions/**` | **rejete maintenu** (décision file, non recalculable) |
| `interleave` (`interleave-1720`, 20:44) | **rejete** (compteurs precreate seuls) | **n/a (pas de paire archivée)** : mêmes logs écrasés, absents de `sessions/**` | **à rejouer en ABBA** si verdict voulu |
| `20261212-2228-aa` = `fair-session/` (A/B même code `76ae9448`) | bruit `+4,75 %` apparié, IC `[-2,13 ; +6,29]` | **neutre (<5 %)** : `+4,75 %` apparié (7 paires), IC inclut 0, draws/flip ratio `0,890` (−11,0 %) ≤12 % | **neutre** — calibration du bruit, aucun levier |

Aucun ancien « gain » ne survit au seuil 5 % avec paire valide et draws/flip ≤12 % :
`pollless` est le seul candidat au-dessus de 5 % avec IC ∌0, mais sa paire est invalide
(draws/flip −14,2 %) — ABBA obligatoire avant toute adoption.
