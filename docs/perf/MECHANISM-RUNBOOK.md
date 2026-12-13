# MECHANISM-RUNBOOK — file de nuit, une session par mécanisme

Aucun run. `SLOW-FRAME-SIGNATURE` (`fe025be7`) : résidu `gap−draw` +11…+21 ms sur les lentes → cause `wait`/`submit`, seule `framebudget` la mesure ; uploads réfutés (`WTEX-CORRELATION`) ; `pipecache` confirmé, 7–12 créations en jeu.

Commandes (`--dry-run` d'abord) : #1 `B_MD5=3f1aaa07… B_SIZE=64438272 EXPECT_B_ID=framebudget-0014 xbox-fair-ab-session.sh --require-aa --order AB smb:_candidates/gta/framebudget-0014.dll framebudget-0014` · #2 `CAND_MD5=baecc3a1… EXPECT_ID=pipecache-nofs-0039 BUDGET=960 xbox-two-boot-session.sh --probe frames-hist smb:_candidates/gta/pipecache-nofs-0039.dll pipecache-nofs-0039` · #3–6 gabarit ABBA (`AA_NOISE_FILE/FAIR_VPAD_FILE/B_MD5/B_SIZE/EXPECT_B_ID`, `smb:_candidates/gta/<id>.dll <tag>`).

**Verdict/garde-fous** : mécanisme d'abord, une session suffit ; `max`/`p99.9` toujours ; `spikes/min` secondaire ; fps jamais. Verrou append-only ; `c36ba73b` restaurée prouvée (exit 3 = stop) ; `free…(gta…)` avant prise ; alternance GTA/LEGO ; priorité 3 LEGO > forge > GTA ; ≤16 min ; flux seuls, rien >50 Mo sur noext, aucun `http.server`.

| # | Candidate | md5/taille | Durée | Compteur → attendu | Invalide si |
|---|---|---|---|---|---|
| 1 | `framebudget-0014` sonde | `3f1aaa07`/64438272 | ≤16 min fixe+marche | ≥50 ms : `wait`/`submit` vs `draw`/`top1`/image | lignes absentes, somme≠`total` |
| 2 | `pipecache-nofs-0039` ⛔ | `baecc3a1`/63619584 | 2 boots ≤960 s | jeu `created=0`, `deferred`↑ ; `flush` prouvé, boot2 `loaded>0` | flush sans appelant (`NOFS-TWO-BOOT`), `loaded=0` |
| 3 | ~~`finishgate-fix-0038`~~ **REJETÉE** | `988f1ec2`/63595008 | — | — (`FINISHGATE-REJECTED.md`) | Δgap +4,06 ms, spikes +81 % |
| 4 | `gridanchor` ⛔/`timeres-2345` | —/`991bc91e`/63579648 | ≤16 min | `wake_err_us` p95/max ↓ vs ±3 ms | inchangés |
| 5 | `precreate-walk-0030` | `b571bc27`/63608832 | ≤16 min | `listed=105`, `created`≈105, `sync`≈0 | `missed=105`, `sync`↑ |
| 6 | `vblanksync-2316` sonde | `22b220cd`/68626474 | ≤16 min | cause nommée des ≥50 ms (GVBS1) | GVBS1 absent |

**REJETÉE, retirée de la file** : `finishgate-fix-0038` (session 01:35–01:42 BA, équité comparable : Δgap +4,06 ms IC95 [3,05 ; 5,02], spikes 77,9→141,3/min, p99 66,85→69,65 ms ; compteurs `finishgate-mech` absents du binaire `988f1ec2` — `FINISHGATE-REJECTED.md`). ⛔ Non scellés/ne pas ordonnancer : `gridanchor` (aucun paquet), `texbudget-mech` (uploads réfutés), `pipecache-nofs-0039` #2 **conditionnel** — flush sans appelant (`NOFS-TWO-BOOT.md`), deux boots seulement si flush prouvé. Renommée : `pipecache-disk-2350`→**`pipecache-nofs-0039`** (zéro écriture en jeu, flush à l'arrêt). md5 courts = JSON, complet relu en flux.

**Pile restante (image identique)** : `pipecache` + coût CPU par draw ; `DRAWS-MODEL` : insuffisant pour 100 % ≤33,4 ms. **Fidélité** : runtime seulement, jamais le rendu ; retirer des draws (LOD/culling/fréquence) = étude seule sans Maxime.
