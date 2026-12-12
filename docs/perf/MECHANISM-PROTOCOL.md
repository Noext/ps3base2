# MECHANISM-PROTOCOL — juger le mécanisme par famille (aucun run)

Décision superviseur (13/12) : `spikes/min` sur 16 min est trop bruité
(CV 35–55 %, MDE −50…−89 %, `LIVE-POWER`). Chaque famille se juge sur
**son compteur de mécanisme**. Le total (`spikes/min`, p99) ne sert
qu'au verdict final de la pile, route déterministe, fenêtres longues.
Complète `EXEC-PLAN.md`/`SPIKE-SESSIONS.md`, commandes inchangées.

## 1. Famille → compteur → signe → invalidation

| Famille | Compteur (preuve) | Si le levier marche | Ce qui invalide |
|---|---|---|---|
| `pipecache` | `pipelines (created)`/`SLOWCREATE` en jeu + durée cumulée, froid vs chaud | boot 2 : `created`→0, `SLOWCREATE`→0, `pipecache: loaded>0` obligatoire | boot 2 `loaded=0`, ou `created`↑ en jeu |
| `precreate`/`-walk` | `pipelines created at load` (+`listed/created/missed`), 0 création en jeu | load ≥1, plat dès menu, 0 `SLOWCREATE` en marche | absent/0 au load, ou ↑ en marche (invalide) |
| `asyncpipe` | `created_async` vs `created_sync` (+`queue`) | async↑, sync≈0 régime stable, 0 `SLOWCREATE` bloquant | sync↑ en régime stable |
| `finishgate` | attentes flip ≥5/10/20/50 ms + `wait_ms` moyen | buckets ≥20/≥50↓, `wait_ms`↓, chunks sautés↑ | gros waits inchangés, famine ring |
| `texprewarm`/`texbudget` | uploads et bytes en marche | uploads marche↓, pics début↓ | `preloaded=0`, texture stale |
| `timeres` | `wake_err_us` p95/max | p95/max↓ vs ±3 ms réf., 3-vblank↓ | inchangés |
| `vblanksync`/`gpustamp` | cause nommée sur les ≥50 ms | classés : GPU réel/grille/FIFO/tick manqué | `gpu`=0 tjrs, GVBS1 absent |

## 2. max et p99.9 partout

Rapporter **max** et **p99.9** en plus de `spikes/min` (ex. qui a
convaincu : A max 581 ms → B 180/198 ms). Sans `frames.bin` : p99
`n/a`. Le compteur valide la famille ; max/p99.9 = pas de régression
de queue.

## 3. Règles

- **Une session par mécanisme suffit, sans ABBA** (kill-switch ou
  froid/chaud suffisent quand le compteur bouge dans le sens prédit).
- **`pipecache` = 2 boots consécutifs de la même DLL**, jamais purgé
  entre les deux.
- Le total ne tranche que le verdict final de la pile.

## 4. Candidates NAS (13/12) : compteur exposé ?

| Candidate | Compteur requis | Exposé ? |
|---|---|---|
| `pipecache-disk-2350` | `pipecache: loaded/created/missed/hits` | **oui** (`13279135`) |
| `precreate-posix-2350` | `pipelines created at load` | **oui** (rebuild 13/12, md5 à relire) |
| `asyncpipe-posix-2357` | `created_async/created_sync/queue` | **oui** (`bae6f1f5`) |
| `async-20261212` | idem | **non** (0 compteur, 698af0d8) — écarter |
| `finishgate-2242` | buckets + `wait_ms` | **non** (`waits/chunk/frame` seuls) — à instrumenter |
| `texprewarm-2305` | `preloaded/bytes/skipped` | **oui** (`afa94784`) |
| `texbudget-2145` | uploads/évictions marche | **partiel** (compteurs base 76ae9448, pas de ligne dédiée) |
| `timeres-2345` | `wake_err_us p50/p95/max` | **oui** (`49ae9664`) |
| `vblanksync-2316` / `gpustamp-2212` / `timers-2205` | GVBS1 / `gpu_ms` / `timers agg` | **oui** (sondes mesure) |

Méthode : inventaire flux NAS + code des branches (`git show`), aucun run.
