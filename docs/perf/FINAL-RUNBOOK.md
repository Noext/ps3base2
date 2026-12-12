# FINAL-RUNBOOK — déclarer l'objectif atteint (30 fps verrouillés)

Références : `EXEC-PLAN.md`, `OBJECTIVE-EVIDENCE.md`,
`XBOX-TIMELINE-SESSION.md`, scripts `xbox-proof/scripts/`. Objectif :
**100 % ≤33,4 ms, 0 ≥50 ms, 2 sessions consécutives même build candidat**.

## 1. Pré-requis (bloquants, avant tout contact console)

- [ ] **A/A valide** : `/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json`
      présent, `mode=temoin-AA`, verdict `pas-de-biais`/`bruit-mesure`,
      **|Δfps| < 2 %** (`--require-aa` refuse exit 2 sinon, avant tout
      contact console/SMB). Absent/périmé = session 0 à refaire (voir §4).
- [ ] **Candidate avec sonde `frames.bin`** : DLL candidate (branche sonde,
      ex. `pollless-probe-2009`) déposée sur le NAS (`smb:_candidates/gta/`),
      md5/taille relus **en flux**, build-id ≠ `unversioned` ≠ `c36ba73b`,
      pré-vol posix OK (`PREFLIGHT-ABI.md`). **Jamais de md5 deviné.**
- [ ] **`EXEC-PLAN.md` à jour** : candidate, md5, taille, `EXPECT_B_ID`,
      ordre et tags S1/S2 y figurent ; écart au plan = stop.
- [ ] Verrou libre : `tail -n 1 /root/Dev/ps3/console.lock` = `free`,
      `fuser` vide ; une seule GTA à la fois ; autorisation explicite.

## 2. Deux sessions consécutives (S1 puis S2, même build, même vpad)

**vpad figé** (une fois, réutilisé partout) :

```sh
printf 'ly-@0.20:62\n' > /root/Dev/ps3/xbox-proof/vpad-frozen.txt
```

**Fenêtre mesurée** : `ly-` +5,20 s → +62,20 s (marche `ly-@0.20:62`,
57 s) ; captures t0/t30/t60 ; purge des caches avant chaque manche.

**Par session** (S1 = `final-s1`, S2 = `final-s2`, **même candidate**) :

```sh
# --dry-run d'abord (exit 2 = md5/source illisibles, rien touché) :
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json \
FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=<md5 relu flux> B_SIZE=<taille> EXPECT_B_ID=<id> \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --dry-run \
  --require-aa --order ABBA smb:_candidates/gta/<cand>.dll final-s1

# Session réelle (identique sans --dry-run) :
AA_NOISE_FILE=/root/Dev/ps3/xbox-proof/fair-session-aa/aa-noise.json \
FAIR_VPAD_FILE=/root/Dev/ps3/xbox-proof/vpad-frozen.txt \
B_MD5=<md5 relu flux> B_SIZE=<taille> EXPECT_B_ID=<id> \
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh \
  --require-aa --order ABBA smb:_candidates/gta/<cand>.dll final-s1
```

La candidate sonde exige la sentinelle `sessionframes` pré-déposée
(`LocalState\sessionframes`, vide) **avant** le lancement : le script fair
ne la dépose pas — la déposer et la relire d'abord (procédure
`XBOX-TIMELINE-SESSION.md` §3 : la DLL pose alors `GOWA_SESSION=1`,
`GOWA_FRAMETIMELINE=1`, `GOWA_SLOW_FRAME_MS=0` ; preuve exigée :
`sessionframes armed` dans `ps3base.log`).

**Récupération** (après arrêt du paquet `unif`, via le portail) :
`LocalState\session\` → `frames.bin`, `frametimeline.csv`,
`ps3base.log`, dans `B1`/`B2` (repli : découverte des dossiers horodatés).

**Restauration** : `c36ba73b` (md5 `c36ba73beeb2ce327c031a3249c4a6ff`,
69 076 418 o) redéployée et **prouvée par md5 relu en flux** après chaque
manche (+ trap EXIT ; exit 3 = alarme, restaurer à la main, ne pas
relancer). Supprimer la sentinelle `sessionframes` après récupération.

**Archivage — jamais d'écrasement** : le script réécrit son dossier
(`: > session.log`, manches écrasées) ; avant S2, déplacer S1 hors du
chemin du script :

```sh
mv /root/Dev/ps3/xbox-proof/fair-session-final-s1 \
   /root/Dev/ps3/xbox-proof/fair-session-final-s1-archived
# idem après S2 avant tout rerun ; tout dossier existant = mv daté
# (jamais rm, jamais > par-dessus)
```

Preuve commune par session : `session.log`, `prev-md5.txt`,
`verdict.json`, `fair-verdict.json`, `metrics-paired.json`, par manche
`{A1,B1,B2,A2}` : `ps3base.log`, `share-md5.txt`, `purge.log`, captures
t0/t30/t60 (+ `frames.bin`/`frametimeline.csv` en B1/B2).

## 3. Vérifications (toutes exigées, dans l'ordre)

```sh
S1=/root/Dev/ps3/xbox-proof/fair-session-final-s1-archived
S2=/root/Dev/ps3/xbox-proof/fair-session-final-s2

# 1) preuve 2 sessions — exit 0 exigé (1 = échec, 2 = invalide) :
/root/Dev/ps3/xbox-proof/scripts/xbox-two-session-check.sh "$S1" "$S2"

# 2) histogrammes par manche candidate (fenêtre ly- +5,20 → +62,20 s) :
python3 /root/Dev/ps3/artifacts/perf-draws-tools/frames_report.py "$S1/B1/frames.bin"
python3 /root/Dev/ps3/artifacts/perf-draws-tools/frames_report.py "$S2/B1/frames.bin"
python3 /root/Dev/ps3/artifacts/perf-draws-tools/frametimeline_report.py \
  "$S1/B1/frametimeline.csv" --check

# 3) restauration md5 finale (référence A) :
smbclient -A /root/.config/xbox-smb-rw.auth //192.168.100.100/xbox-dev \
  -D gta-unif -Tc - ps3base_uwp.dll | tar -xOf - | md5sum
# doit valoir c36ba73beeb2ce327c031a3249c4a6ff
```

Critères (sinon objectif **non** atteint) :

| Critère | Exigence |
|---|---|
| `xbox-two-session-check.sh S1 S2` | **exit 0** (identité build/md5/vpad/fenêtre, `frames.bin` candidat des 2 côtés) |
| Histogramme **agrégé** S1+S2 | **100 % ≤33,4 ms** (chaque session aussi) |
| ≥50 ms | **0** (sur chaque session, donc sur l'agrégat) |
| Frame max | ≤33,4 ms |
| `vblanks/flip` | **2,00** (sonde log candidat, fenêtre `ly-`) |
| Draw p99 | **<27 ms** (par session et agrégat, `frames_report.py`) |
| DEVICE LOST | **0** (logs candidats) |
| Restauration | md5 relu = référence A, prouvée dans chaque `session.log` |
| Équité (session fair) | draws/flip ≤10 %, fenêtre ≤10 %, A1/A2 ≤2 %, build-id A≠B |

## 4. Si ça ne passe pas

- **Une seule des 2 sessions passe** (l'autre a une image >33,4 ms ou
  ≥50 ms, ou exit ≠0) : **rejet** — l'objectif n'est pas atteint.
  Archiver les deux dossiers (pas d'écrasement), diagnostiquer via
  `faulty_frames` du check (poste dominant) / `frametimeline.csv`, puis
  **refaire deux sessions consécutives complètes** sur le même build.
  Jamais de mix S1 d'un build + S2 d'un autre, jamais de « 1,5 session ».
- **Écart A/A > seuil** (|Δfps| ≥2 %, verdict `biais-suspect`, ou
  `aa-noise.json` absent/refusé exit 2) : **mesure invalide** — refaire
  la session 0 (`--aa`, ordre `ABA` explicite si dérive à encadrer)
  avant toute mesure ; un A/B sans A/A frais ne prouve rien.
- **Gain dans le bruit** (Δfps ≤ seuil A/A, ou histogramme inchangé à
  ±bande) : **rejet du levier**, pas de déclaration. Relever le compteur
  du levier (ex. `saved=0`, `cl_skipped=0`) : mémo inopérant ou chemin
  non pris = rejet immédiat, retour à l'étape précédente de la pile
  (`STACK-PLAN.md`).
- Exit 4 (invalide) ou capture noire/artefact : session à refaire après
  cause corrigée ; exit 3 (restauration non prouvée) : restaurer à la
  main (§2) **avant** tout rerun.

## 5. Gabarit de rapport final

À remplir uniquement si §3 est entièrement vert ; sinon indiquer le
critère rouge et la session fautive. Coller la sortie du check.

> **Objectif atteint — 30 fps verrouillés.**
> Candidate : `<build-id>` (md5 `<...>`, `<taille>` o), A = `c36ba73b`.
> A/A : `aa-noise.json` |Δfps| = `<x>` % (<2 %), verdict `<...>`.
> Sessions : S1=`fair-session-final-s1-archived`, S2=`fair-session-final-s2`
> (même build, même vpad `ly-@0.20:62`, fenêtre +5,20→+62,20 s).
>
> | Critère | S1 | S2 | Agrégat |
> |---|---|---|---|
> | Images retenues | `<n>` | `<n>` | `<n>` |
> | ≤33,4 ms | `<100 %>` | `<100 %>` | `<100 %>` |
> | ≥50 ms | 0 | 0 | 0 |
> | Frame max (ms) | `<≤33,4>` | `<≤33,4>` | `<≤33,4>` |
> | Draw p99 (ms) | `<…>` | `<…>` | `<…>` (<27) |
> | `vblanks/flip` | 2,00 | 2,00 | 2,00 |
> | DEVICE LOST | 0 | 0 | 0 |
> | Restauration md5 | prouvée | prouvée | `c36ba73b…` |
>
> `xbox-two-session-check` : exit 0, verdict `valide`
> (`two-session-check.json`/`.md` joints). Captures t0/t30/t60 saines.

Interdits inchangés : aucun serveur HTTP, aucun fichier >50 Mo dans
`/tmp`, transferts en flux (`smbclient`/`curl`) uniquement. Ce runbook
ne vaut pas autorisation de lancement.
