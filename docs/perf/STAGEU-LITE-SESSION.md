# STAGEU-LITE-SESSION — session `stageu-lite` (aucun run)

`stageu-lite` : seul lot de `mirror-lite` à forte probabilité de transférer
(zero-fill supprimé, span exact ; `MIRROR-TRANSFER-PROBABILITY` `02fcec7a`).
B en build : `<n>`/md5/taille à compléter au dépôt NAS, relu en flux.
Flux seuls ; aucun serveur HTTP, rien >50 Mo sur noext.

## 1. Pré-vol

1. A=`frames-hist-2332` relu en flux : md5 `fbb1c43f067fded4ce823aa051a0584a`, 63 591 936 o.
2. B relu en flux = `B_MD5`/`B_SIZE` du dépôt ; build-id exact à l'ancre.
3. `xbox-hist-verify.py --counters 'stageulite:'` → **ARMABLE** ; sinon arrêt.
4. md5 script prod `xbox-fair-ab-session.sh` = `c79ef84f6fb1ba984d6c8dfd96104e18`.
5. Console libre ≥300 s après `free` ; autre équipe `free`, sinon refus (exit 2), rien lancé.

## 2. Lancement

Fenêtre 20 s `ly-@0.20:25`, `--probe frames-hist`, détaché, ABBA (960) ou BA (480) :

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=<B_MD5> B_SIZE=<B_SIZE> EXPECT_B_ID=stageu-lite-hist-<n> WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag stageu-lite ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/stageu-lite-hist-<n>.dll' stageu-lite-hist-<n>
```

BA : `--order BA BUDGET=480`. Suivi : lectures courtes `xbox-session-follow.sh <pid|log>` ;
contrôles A1, B1, B2, A2, restauration `c36ba73b` prouvée.

## 3. Ce que la session doit montrer

- `stageulite:` présent, `writes`/`bytes` > 0 des deux bras (sinon B non armé).
- Δ µs/draw (B−A) de **−1 à −2 µs/draw**, IC95 excluant 0 — signature `_STAGEU` seul.
- `stageu` en baisse dans `timers`/`phases` si disponible (sinon `n/a`, pas `0`).
- `DEVICE_LOST=0` ; divergent = invalidant.

## 4. Preuve pixel — obligatoire, avant tout verdict

Zero-fill supprimé : un trou laisserait des **octets périmés** dans le span.
Captures même seed/trajet par bras (t0/t30/t60), puis :

```sh
python3 scripts/xbox-capture-diff.py --a <cap-A> --b <cap-B> --check
```

Écart = rejet, même si Δ µs/draw est vert. Pas de PSNR.

## 5. Verdict

| Issue | Critère | Action |
|---|---|---|
| `levier actif` | Δ ≤ −1 µs/draw, IC excluant 0, pixel identique | Garder ; empiler `ringmap`, puis `frustumcull` |
| `neutre` | Δ > −1 µs/draw ou IC incluant 0 | **Abandonner ce lot** ; passer à `ringmap`/`frustumcull` |
| invalidant | pixel divergent ou `DEVICE_LOST>0` | Rejet ; corriger le trou, retester une fois |

Analyse : `xbox-verdict-all.py`, `xbox-ms-per-draw.py`, `xbox-load-adjusted.py --reference-load 1000` sur `fair-session-stageu-lite-hist-<n>`. Clôture : archive, `free` GTA, ligne au `VERDICT-JOURNAL.md`.

## 6. Ce que ce levier ne prouve pas

Il ne teste que `_STAGEU`, pas les autres lots (`_BGKEY`, `_BE`, `_PROBES`…).
Si le banc était porté par `_BGKEY`, ce verdict ne le dira pas : Δ nul ici
n'exclut pas un gain `_BGKEY` ailleurs, et Δ vert ne valide pas le combiné.
Isolation complète = séquence H0→H4 (`MIRROR-ISOLATION`), hors de cette session.
