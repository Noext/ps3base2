# FINAL-RUNBOOK — 30 fps verrouillés

Objectif : 100 % ≤33,4 ms, 0 ≥50 ms, 2 sessions même build.

## 1. Pré-requis

A/A valide (`aa-noise.json`, |Δfps|<2 %, sinon `--require-aa` refuse
exit 2) ; candidate sonde `frames.bin` sur NAS, md5 relu en flux,
build-id ≠ `unversioned`/`c36ba73b`, pré-vol posix OK ; `EXEC-PLAN.md`
à jour ; verrou libre.

## 2. Deux sessions

vpad figé `printf 'ly-@0.20:62\n' > xbox-proof/vpad-frozen.txt` ;
fenêtre `ly-` +5,20→+62,20 s ; sentinelle `sessionframes` déposée/relue.
Commande (`--dry-run` d'abord ; S1=`final-s1`, S2 identique) :

```sh
AA_NOISE_FILE=.../aa-noise.json FAIR_VPAD_FILE=.../vpad-frozen.txt B_MD5=<flux> B_SIZE=<taille> EXPECT_B_ID=<id> xbox-proof/scripts/xbox-fair-ab-session.sh [--dry-run] --require-aa --order ABBA smb:_candidates/gta/<cand>.dll final-s1
```

Récupération `LocalState\session`. Restauration `c36ba73b` md5 prouvée
(exit 3 = à la main). Archivage `mv` avant S2, sans écrasement.

## 3. Vérifications

```sh
xbox-proof/scripts/xbox-two-session-check.sh S1 S2   # exit 0
python3 artifacts/perf-draws-tools/frames_report.py B/frames.bin
md5sum <partage>   # = c36ba73b…
```

Agrégat et chaque session : 100 % ≤33,4 ms, 0 ≥50, max ≤33,4,
`vblanks/flip` 2,00, p99 <27 ms, 0 `DEVICE LOST`, md5 restauré, ≤2 % A1/A2.

## 4. Échecs

1 passe/2 : rejet, refaire 2 sessions. A/A > seuil : invalide,
refaire `--aa`. Gain dans le bruit : levier rejeté.

## 5. Rapport

> Objectif atteint — 30 fps verrouillés. Candidate `<id>` (A/A
> |Δfps|=`<x>` %), S1/S2=`…`. ≤33,4 ms 100 %/100 %, ≥50 ms 0/0, p99 `<>`,
> `vblanks/flip` 2,00, check exit 0.

Flux seuls ; jamais de serveur HTTP ni >50 Mo dans `/tmp`.
