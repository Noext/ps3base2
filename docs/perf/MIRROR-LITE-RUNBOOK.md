# MIRROR-LITE-RUNBOOK — session `mirror-lite` (aucun run)

A=`frames-hist-2332`, B=`mirror-lite-hist-0452`. Flux seuls ; aucun serveur HTTP, rien >50 Mo sur noext. Détail : `MIRROR-LITE-LAUNCH.md`.

## 1. Pré-vol

1. md5 B relu en flux = `e9844786ee6b70f277859a64b62103d0`, taille 63 610 368 o.
2. `xbox-hist-verify.py --counters 'mirrorlite:'` → **ARMABLE**.
3. md5 script prod `xbox-fair-ab-session.sh` = `c79ef84f6fb1ba984d6c8dfd96104e18`.
4. Console libre ≥300 s après `free` ; autre équipe `free`, sinon refus (exit 2), rien lancé.

## 2. Lancement

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=e9844786ee6b70f277859a64b62103d0 B_SIZE=63610368 EXPECT_B_ID=mirror-lite-hist-0452 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag mirror-lite ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/mirror-lite-hist-0452.dll' mirror-lite-hist-0452
```

ABBA 960 détaché, fenêtre `ly-@0.20:25`, log fichier append-only.

## 3. Suivi

Lectures courtes `xbox-session-follow.sh <pid|log>` ; contrôles A1, B1, B2, A2, puis restauration `c36ba73b` prouvée.

## 4. Analyse

`SESSION=fair-session-mirror-lite-hist-0452` :

```sh
python3 scripts/xbox-verdict-all.py "$SESSION"
python3 scripts/xbox-mirror-verify.py "$SESSION" --pixels
python3 scripts/xbox-ms-per-draw.py "$SESSION"
python3 scripts/xbox-load-adjusted.py "$SESSION" --reference-load 1000
python3 scripts/xbox-capture-diff.py --a <cap-A> --b <cap-B> --check
```

Compteurs `mirrorlite:` : `hash_hits`, miss, memo, Δ µs/draw IC95. divergent/`DEVICE_LOST>0` = invalidant.

## 5. Décision

| Issue | Critère | Action |
|---|---|---|
| Gain confirmé | `actif`, `hash_hits>0`, pixel ok | Empiler `ringmap`, puis `frustumcull` |
| Gain partiel | `partiel` : Δ<0 avec hits | Garder, compléter |
| Gain nul | `inactif`/`n/a`, `hash_hits=0` | Banc RADV non transféré : instrumenter (clé BG, `StageU`) |

Clôture : archivage `xbox-archive-sessions.sh`, `free` GTA écrit, ligne au `VERDICT-JOURNAL.md`.
