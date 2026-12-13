# PRE-SESSION-CHECKLIST

## 1. Script de prod
- [ ] md5 `xbox-proof/scripts/xbox-fair-ab-session.sh` = `c79ef84f6fb1ba984d6c8dfd96104e18`.
- [ ] Marqueurs : `FAIR_ALLOW_SAME_ID` · `ly-@0.20:25` · `FAIR_MIN_WIN_IMAGES` · `charge-post-warn`.

## 2. DLL
- [ ] md5 **relu en flux** = `B_MD5` (jamais le JSON seul) ; taille, build-id relevés.
- [ ] `xbox-hist-verify` = ARMABLE.

## 3. Tour
- [ ] Libre ≥300 s après `free` (strict) ; aucun Grove.

## 4. Lancement
- [ ] **Détaché** : `setsid nohup` via `xbox-session-detached.sh`, log fichier.
- [ ] Lectures courtes du log.

## 5. Après
- [ ] Deux bras complets ; `frames.bin` relu **après** arrêt de l'app.
- [ ] Restauration `c36ba73b` prouvée ; `free` écrit ; archivage immédiat.

## 6. Verdict
- [ ] `% ≥3 vb` et `% ≥4 vb` ajustés @1000 ; `Δ draw` ; pixel-proof si levier visuel.

## Incidents vécus cette nuit
- **md5 faux** — JSON cru, transfert tronqué : DLL fausse, verdict nul. → flux, taille, build-id, hist-verify avant lancement.
- **Shell tué** — premier plan tué avant A2 (13/12 04:08). → détaché `setsid nohup`, log fichier, lectures courtes.
- **Équité** — build-id identique, <300 images/fenêtre, charge hors domaine : manche invalidée. → marqueurs, `FAIR_ALLOW_SAME_ID`, ajustés @1000, `charge-post-warn`.
