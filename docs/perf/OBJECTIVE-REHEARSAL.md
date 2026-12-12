# OBJECTIVE-REHEARSAL — reconnaître l'objectif en <2 min

Objectif : 100 % ≤33,4 ms, 0 ≥50 ms, marche 60 s + conduite 60 s, 2 sessions.

```sh
python3 tools/frames_report.py tests/fixtures/objective/perfect/S1/B
python3 tools/frametimeline_report.py tests/fixtures/objective/perfect/S1/B/frametimeline.csv --check
bash scripts/xbox-session-verdict.sh tests/fixtures/objective/perfect/S1
python3 scripts/xbox-abba-report.py tests/fixtures/objective/perfect
bash scripts/xbox-two-session-check.sh tests/fixtures/objective/perfect/S1 tests/fixtures/objective/perfect/S2
python3 tools/gen_objective_fixtures.py F/parfait F/presque   # régénère
```

Parfaite : 0 >33,4 ms ; `--check` OK 0 ; verdict **adopte** 0 ; **VALIDE** 0.
Presque (idx 900, 52 ms) : verdict **partiel** nommant idx 900 ; **ECHEC** exit 1 nommant idx 900/seuil >=50.

Trou : aucun outil ne vérifie la conduite 60 s (fenêtre = dernier `ly-`) ; two-session avertit si `cross`/`lx-` absent, et si couverture < fenêtre. À câbler.
