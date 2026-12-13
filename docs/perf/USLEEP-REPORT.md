# USLEEP-REPORT — le jeu dort-il trop, ou notre `usleep` ?

`usleepprobe2` écrit une ligne par `(thr, lr)` et une ligne `total`.
`scripts/xbox-usleep-report.py <log>` agrège, trie par surcoût
(`over_med × n`), affiche top 10 et totaux, puis verdict.

- verdict sur le **pire ratio par entrée** (les sommeils longs diluent le
  ratio global) : `over_med` médian ≤ 100 µs et ratio ≤ 1,1 ⇒ « usleep
  honore la demande, le jeu dort trop » ; ratio > 1,3 ⇒ « notre usleep dort
  plus que demandé » ; sinon « mixte » ;
- refus si moins de 3 entrées distinctes ou totaux absents : `indéterminé`,
  exit 3 ;
- test : `python3 scripts/test_xbox_usleep_report.py` (3 threads, `term`
  1000/1400 ⇒ « notre usleep dort plus que demandé »).
