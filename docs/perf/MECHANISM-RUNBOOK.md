# MECHANISM-RUNBOOK — file de nuit, une session par mécanisme

Aucun run : commandes prêtes, verdict au compteur. #1 :
`CAND_MD5=13279135… EXPECT_ID=pipecache-disk-2350 BUDGET=960 scripts/xbox-two-boot-session.sh --probe frames-hist smb:_candidates/gta/pipecache-disk-2350.dll pipecache-2350`
#2–7, gabarit (`xbox-proof/scripts/xbox-fair-ab-session.sh`) :
`AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt B_MD5=… B_SIZE=… EXPECT_B_ID=<id> … --require-aa --order ABBA smb:_candidates/gta/<id>.dll <tag>`

**Verdict** : mécanisme d'abord — une session suffit. Toujours rapporter `max` et `p99.9` ; `spikes/min` secondaire ; fps hors jugement.

**Garde-fous** : verrou append-only (`>>`, jamais `>`) ; restauration `c36ba73b` prouvée (md5 en flux ; exit 3 = stop) ; dernière ligne `free … (gta …)` exigée avant prise ; alternance GTA/LEGO, une instance à la fois ; priorité 3 : LEGO > forge > GTA ; ≤16 min/session ; flux `smbclient`/`curl` seuls, rien >50 Mo sur noext, aucun `http.server`.

| # | Candidate (`smb:_candidates/gta/…`) | `B_MD5`/taille | Durée | Compteur → attendu | Invalide si |
|---|---|---|---|---|---|
| 1 | `pipecache-disk-2350.dll` | `13279135…`/? | 2 boots ≤960 s | boot2 `loaded>0` ; `created` en jeu →0 | `loaded=0`/absent boot2 (code 4) |
| 2 | `finishgate-fix.dll` ⛔ | à sceller | ≤16 min | `waits50` ↓, `wait_ms_max` ↓ | gros waits inchangés |
| 3 | `precreate-posix-2350.dll` ⛔ | à relire | l1+l2 ≤16 min | `pipelines created at load` ≥1, 0 en jeu | 0 au load, ou ↑ en marche |
| 4 | `asyncpipe-posix-2357.dll` | `bae6f1f5…`/? | ≤16 min | `created_async` ↑, `created_sync` ≈0 | sync ↑ en régime stable |
| 5 | `texbudget-mech.dll` ⛔ | base `90351e58`/63578624 | ≤16 min | `evict`/`upload_bytes` en marche ↓ | `preloaded=0`, texture stale |
| 6 | `timeres-2345.dll` | `49ae9664…`/? | ≤16 min | `wake_err_us` p95/max ↓ | inchangés |
| 7 | `vblanksync-2316.dll` | `22b220cd…`/68626474 | ≤16 min | cause nommée des ≥50 ms | GVBS1 absent, `gpu`=0 toujours |

⛔ **Non scellés — ne pas ordonnancer** : `finishgate-fix` (instrumentation `waits50`/`wait_ms_max` à builder), `precreate-posix-2350` (md5 rebuild 13/12 à relire en flux), `texbudget-mech` (compteurs dédiés absents de `texbudget-2145` `90351e58…`). md5 courts = préfixe JSON ; complet relu en flux avant tout lancement.
