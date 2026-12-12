# MECHANISM-RUNBOOK — file de nuit, une session par mécanisme

Aucun run. #1 : `CAND_MD5=13279135… BUDGET=960 scripts/xbox-two-boot-session.sh --probe frames-hist smb:_candidates/gta/pipecache-disk-2350.dll pipecache-2350`
#2–7, gabarit : `AA_NOISE_FILE=…/aa-noise.json FAIR_VPAD_FILE=…/vpad-frozen.txt B_MD5=… B_SIZE=… EXPECT_B_ID=<id> xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA smb:_candidates/gta/<id>.dll <tag>` (`--dry-run` d'abord).

**Verdict** : mécanisme d'abord, une session suffit ; `max`/`p99.9` toujours ; `spikes/min` secondaire ; fps jamais.

**Garde-fous** : verrou append-only (`>>`) ; `c36ba73b` restaurée prouvée (md5 flux ; exit 3 = stop) ; ligne `free … (gta …)` avant prise ; alternance GTA/LEGO ; priorité 3 LEGO > forge > GTA ; ≤16 min ; flux seuls, rien >50 Mo sur noext, aucun `http.server`.

| # | Candidate | md5/taille | Durée | Compteur → attendu | Invalide si |
|---|---|---|---|---|---|
| 1 | `pipecache-disk-2350` | `13279135…`/? | 2 boots ≤960 s | boot2 `loaded>0`, `created` jeu →0 | `loaded=0`/absent |
| 2 | `finishgate-fix` ⛔ | à sceller | ≤16 min | `waits50`, `wait_ms_max` ↓ | gros waits |
| 3 | `precreate-posix-2350` ⛔ | à relire | l1+l2 ≤16 min | `created at load` ≥1, 0 jeu | 0, ou ↑ jeu |
| 4 | `asyncpipe-posix-2357` | `bae6f1f5…`/? | ≤16 min | `created_async` ↑, `created_sync` ≈0 | sync ↑ stable |
| 5 | `texbudget-mech` ⛔ | base `90351e58` | ≤16 min | `evict`/`upload_bytes` ↓ | stale, `preloaded=0` |
| 6 | `timeres-2345` | `49ae9664…`/? | ≤16 min | `wake_err_us` p95/max ↓ | inchangés |
| 7 | `vblanksync-2316` | `22b220cd…`/68626474 | ≤16 min | cause des ≥50 ms | GVBS1 absent |

⛔ Non scellés, ne pas ordonnancer : `finishgate-fix` (`waits50` non instrumenté), `precreate-posix-2350` (rebuild 13/12, md5 à relire), `texbudget-mech` (pas de ligne dédiée sur `90351e58…`). md5 courts = JSON ; complet relu en flux.
