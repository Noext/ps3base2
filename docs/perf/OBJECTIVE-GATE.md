# Gate objectif (`xbox-objective-gate.py`)

Objectif : 100 % ≤33,4 ms, 0 ≥50 ms, marche 60 s + conduite 60 s,
2 sessions. Aucun outil ne le vérifiait depuis `frames.bin`
(GFRM1, champ `gap`) : ce gate le fait.

```sh
python3 scripts/xbox-objective-gate.py SESSION_DIR
python3 scripts/xbox-objective-gate.py S1 S2 --two-sessions --report
```

Fenêtres sur la dernière injection `vpad file:` : marche `ly-`
[t+at+5,0 ; t+at+for] (+5,2→+62,2 s) ; conduite `r2` [t+at+5,2 ; t+at+for]
si détectée (DRIVE-PROTOCOL).

**PASS strict** : ≥300 images/fenêtre et toute image <33,4 ms (une ≥33,4 ms
fait échouer ; ≥50 ms à part). Sinon FAIL : comptes exacts (>33,4, ≥33,4,
≥50, >50, max, p99.9) et index des fautives (fenêtre + absolu).
`--two-sessions` : deux PASS et dérive p99 ≤10 %. Sans `frames.bin` : FAIL.

Avertissements (PASS inchangé) : frametimeline non armée, conduite non
détectée, draws/flip divergent >12 %. Exit 0=PASS, 1=FAIL, 2=usage.
`--report` : tableau session. Tests : `test_xbox_objective_gate.py` (22 cas).
