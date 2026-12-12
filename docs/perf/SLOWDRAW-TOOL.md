# slowdraw_report — cibler les draws lents (`slowdraw-2324`)

Après un run (DLL md5 `2b39a882…f9cba`, sonde active par défaut) :

```
python3 scripts/slowdraw_report.py session/ps3base.log [--json] [--top 20] [--slow-ms 1]
grep -c 'slowdraw:' session/ps3base.log
```

Sortie : top draws, corrélations `us↔units/verts/idx/chunk`, cumuls par `pipe`/`chunk`, compteurs >26,5/>50 ms, conclusion. Tolérant, jamais de traceback.

Volumétrie attendue : flush ≤1/s (60 frames ou 1 s) = résumé + ≤10 draws ≈ 660 lignes/min, quelques Mio/h de `slowdraw:` dans `ps3base.log`.

Seuil : défaut 1 ms/draw (≈65× la médiane ~15 µs) ; 0,1–0,5 ms si cohorte <3 (repli quartile affiché), 5 ms si tout est lent. 26,5 ms = falaise agrégée/trame, comptée à part — plancher top-10, pas total réel.
