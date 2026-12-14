# FIFO-READ — lire la famine

Le journal ne mesure pas la famine. `rsx: fifo 5s:` donne l'occupation,
`fifo 5s packets:` le split par type. La famine se déduit, dans la même
fenêtre : `famine_ms = idle% × intervalle`, `draw_ms = draw% × intervalle`,
l'intervalle venant des `wgpu: submit(frame): enter`. Identité vérifiée :
`busy + famine = intervalle`.

```
python3 scripts/xbox-fifo-report.py A.log --label-a stackop B.log --label-b stackppu
```

Fenêtre 180 s, médianes, écart B−A. `--selftest` : 84 % → famine 6,00.

Runs du soir : stackop 84,1 % / 6,10 ms ; stackppu 77,5 / 9,18 ; base 79,6 /
8,49 ; deux runs du même build 84,5/5,88 et 85,0/6,17. La famine varie de
0,3 ms à build identique, la trame de 3 ms.

`ringfast` seul confirme le modèle si `fifo_busy` baisse (≈1,9 ms), la famine
monte d'autant, `draw_ms` baisse et la trame ne bouge pas. Il l'infirme si la
famine reste à 6,1, ou si la trame raccourcit.
