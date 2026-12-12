# Rapport ABBA

`scripts/xbox-abba-report.py DOSSIER_ABBA [--json] [--reference-ref FPS]`
(lecture seule, stdlib, tolérant : absent → `n/a`, jamais de traceback).

Par manche `A1/B1/B2/A2` (fenêtre `ly-`+5,20..+62,20) : build-id, md5,
flips, fps, ≥50 ms (n, %), ≥100 ms, worst, vblanks/flip, % 3 vb,
draws/flip informatif. Compteurs `>50ms`/`>100ms` **par bloc de
60 flips** : somme fenêtre, jamais cumulatifs.

Agrégat `A=(A1+A2)/2`, `B=(B1+B2)/2` ; dérive (invalide >4 %) ;
IC bootstrap 95 % blocs appariés si ≥8. Verdict : `gain prouvé`
(Δfps ≥5 %, IC hors 0, %≥50 −30 % ou 0/0), `neutre`, `perte`,
`invalide` (dérive, build-id, DEVICE LOST, N<300).

Référence anormale : A1/A2 >5 % sous la médiane déclarée
(`--reference-ref`, JSON, env) → alerte, non concluant.
Vérifié : A/A 2228 et pollless 2052 en ABBA simulé dupliqué.
