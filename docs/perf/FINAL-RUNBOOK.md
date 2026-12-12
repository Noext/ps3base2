# FINAL-RUNBOOK — 30 fps verrouillés

Objectif : 100 % ≤33,4 ms, 0 ≥50 ms, 2 sessions consécutives même build
candidat. Refs : `EXEC-PLAN.md`, `OBJECTIVE-EVIDENCE.md`. Lancement sur
autorisation seule.

## 1. Pré-requis bloquants

- A/A valide : `xbox-proof/fair-session-aa/aa-noise.json`, mode
  `temoin-AA`, |Δfps| <2 % (sinon `--require-aa` refuse, exit 2).
- Candidate sonde `frames.bin` déposée sur NAS : md5/taille relus en
  flux, build-id ≠ `unversioned`, ≠ `c36ba73b`, pré-vol posix OK.
  Jamais de md5 deviné.
- `EXEC-PLAN.md` à jour (candidate, md5, `EXPECT_B_ID`, tags) ;
  verrou console libre, une GTA à la fois.

## 2. Deux sessions consécutives (même build, même vpad)

vpad figé (1 fois, jamais modifié ensuite) :

```sh
printf 'ly-@0.20:62\n' > /root/Dev/ps3/xbox-proof/vpad-frozen.txt
```

Fenêtre mesurée `ly-` +5,20 s → +62,20 s, captures t0/t30/t60, purge
avant chaque manche. Sentinelle `LocalState\sessionframes` déposée et
relue avant lancement (preuve : `sessionframes armed` au log).

```sh
S=/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json \
FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=<md5-relu-flux> B_SIZE=<taille> EXPECT_B_ID=<id> \
$S [--dry-run] --require-aa --order ABBA smb:_candidates/gta/<cand>.dll final-s1
```

Puis même commande sans `--dry-run` pour `final-s1`, puis identique
`final-s2`. Récupération (portail, après arrêt) : `LocalState\session`
→ `frames.bin`, `frametimeline.csv`, `ps3base.log` en `B1/B2`.
Restauration `c36ba73b` prouvée par md5 relu en flux après chaque
manche (exit 3 = alarme : restaurer à la main, ne pas relancer) ;
sentinelle supprimée. Archivage : `mv` le dossier avant S2/rerun
(le script réécrit le sien) — jamais d'écrasement.

## 3. Vérifications (toutes exigées)

```sh
/root/Dev/ps3/xbox-proof/scripts/xbox-two-session-check.sh S1 S2   # exit 0 exigé
python3 /root/Dev/ps3/artifacts/perf-draws-tools/frames_report.py B/frames.bin
md5sum <partage>   # final = référence A c36ba73b…
```

Critères : histogramme agrégé **et** chaque session 100 % ≤33,4 ms,
0 ≥50 ms, frame max ≤33,4 ms, `vblanks/flip` = 2,00, draw p99 <27 ms,
0 `DEVICE LOST`, restauration md5 prouvée, draws/flip ≤10 %, A1/A2 ≤2 %.

## 4. Échecs

- Une seule des 2 sessions passe : **rejet** ; archiver les deux
  dossiers, diagnostiquer (`faulty_frames`), refaire 2 sessions
  consécutives complètes, même build.
- Écart A/A > seuil ou `aa-noise.json` absent : **mesure invalide** ;
  refaire la session 0 `--aa` avant de mesurer.
- Gain dans le bruit (Δfps ≤ seuil A/A, compteur du levier = 0) :
  **rejet du levier**, pile inchangée.

## 5. Gabarit de rapport final

> Objectif atteint — 30 fps verrouillés. Candidate `<build-id>`
> (md5 `<…>`), A=`c36ba73b` ; A/A |Δfps|=`<x>` % ; S1=`…s1-archived`,
> S2=`…s2`. ≤33,4 : 100 %/100 %/100 % ; ≥50 : 0/0/0 ; max `<>` ms ;
> draw p99 `<>` ms ; `vblanks/flip` 2,00 ; DEVICE LOST 0 ;
> restauration md5 prouvée ; `xbox-two-session-check` exit 0.

Interdits : aucun serveur HTTP, aucun fichier >50 Mo dans `/tmp`,
transferts en flux uniquement.
