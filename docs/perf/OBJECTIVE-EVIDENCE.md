# OBJECTIVE-EVIDENCE — 30 fps verrouillés

Preuve : 100 % ≤33,4 ms, 0 ≥50 ms, 2 sessions même build candidat.

## 1. Artefacts/session

`session.log` (verrou, déploiements, restauration md5) ; `A/ps3base.log`, `B/ps3base.log` (build-id des deux bras, compteurs) ; `B/frames.bin`, `B/frametimeline.csv` ; captures t0/t30/t60 ; `share-md5.txt` par manche ; `aa-noise.json` (session 0 A/A).

## 2. Vérification

```sh
/root/Dev/ps3/xbox-proof/scripts/xbox-fair-ab-session.sh --require-aa --order ABBA --match-draws 10 <B> <tag>
/root/Dev/ps3/xbox-proof/scripts/xbox-two-session-check.sh S1 S2   # exit 0 exigé
python3 /root/Dev/ps3/artifacts/perf-draws-tools/frames_report.py B/frames.bin
python3 /root/Dev/ps3/xbox-proof/scripts/frametimeline_report.py B/frametimeline.csv
md5sum <partage>   # final = référence A, restauration prouvée
```

## 3. Critères

Histogramme agrégé S1+S2 : 100 % ≤33,4 ms, 0 ≥50 ms/session ; frame max ≤33,4 ms ; draw p99 consigné ; `vblanks/flip=2,00` ; draws/flip ≤10 % ; A1≈A2 ±2 % ; 0 DEVICE LOST ; restauration md5 prouvée.

## 4. Invalidation

draws/flip >10 % ; build-id A=B ou `unversioned` ; session interrompue/exit≠0 ; capture noire/artefact.

## 5. Tableau final

|Critère|Exigence|S1|S2|Agrégat|
|---|---|---|---|---|
|≤33,4ms|100%|||
|≥50ms|0|||
|max-frame|≤33,4ms|||
|draw-p99|consigné|||
|vblanks/flip|2,00|||
|A1/A2|±2%|||
|DEVICE-LOST|0|||
|restauration-md5|prouvée|||
