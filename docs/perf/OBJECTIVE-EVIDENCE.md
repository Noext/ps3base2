# OBJECTIVE-EVIDENCE — preuve « 30 fps verrouillés »

Objectif atteint seulement si : **100 % des frames ≤33,4 ms, 0 frame ≥50 ms,
sur 2 sessions consécutives du même build candidat**, équité A/B prouvée.

## 1. Artefacts par session (`fair-session-<tag>/`, archivé avant la suivante)

| Artefact | Contenu exigé |
|---|---|
| `session.log` | verrou console, déploiements par manche, restauration md5 prouvée |
| `A/ps3base.log` | build-id bras A, compteurs, vblanks/flip |
| `B/ps3base.log` | build-id bras B (≠ A), compteurs, DEVICE LOST |
| `B/frames.bin`, `B/frametimeline.csv` | sonde par frame du candidat (build sonde) |
| captures t0/t30/t60 par manche | rendu non noir, aucun artefact du levier |
| `share-md5.txt` par manche | md5 relu en flux avant/après chaque manche |
| `aa-noise.json` (session 0) | bruit A/A, seuil de significativité (`AA_NOISE_FILE`) |

## 2. Commandes de vérification

```sh
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA --match-draws 10 smb:_candidates/gta/<id>.dll <tag>
/root/Dev/ps3/xbox-proof/scripts/xbox-two-session-check.sh <S1> <S2>   # exit 0 exigé
python3 /root/Dev/ps3/artifacts/perf-draws-tools/frames_report.py <S1>/B/frames.bin
python3 /root/Dev/ps3/xbox-proof/scripts/frametimeline_report.py <S1>/B/frametimeline.csv
md5sum <partage>   # final = référence A (c36ba73b), restauration prouvée
```

## 3. Critères chiffrés et signatures

- Histogramme agrégé S1+S2 (candidat) : **100 % ≤33,4 ms** ; **0 ≥50 ms** sur chaque session.
- Frame max ≤33,4 ms ; draw p99 consigné (reset_boundary exclus).
- `vblanks/flip = 2,00` ; draws/flip ≤10 % ; A1≈A2 ±2 %.
- 0 DEVICE LOST ; restauration du partage prouvée par md5 relu.

## 4. Preuve invalidée si

- draws/flip >10 % entre bras (non comparable) ;
- build-id A = build-id B (B non déployé, ou `unversioned`) ;
- session interrompue, fenêtre incomplète, exit ≠0 ;
- capture t0/t30/t60 noire ou artefact visuel du levier.

## 5. Tableau final

| Critère | Exigence | S1 | S2 | Agrégat |
|---|---|---|---|---|
| frames ≤33,4 ms | 100 % | | | |
| frames ≥50 ms | 0 | | | |
| frame max | ≤33,4 ms | | | |
| draw p99 | consigné | | | |
| vblanks/flip | 2,00 | | | |
| A1/A2 | ±2 % | | | |
| DEVICE LOST | 0 | | | |
| restauration md5 | prouvée | | | |
