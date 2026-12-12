# Biais d'ordre BA

Tout BA donne B ≈ −4 % (chunk800, interleave, asyncpipe ; flipdecouple
−15,6 %) : A, second, profiterait du warm-up de B. Logs archivés
(`ly- +5,20 s…+62,20 s`), aucun run.

| BA complète | B (1er) | A (2d) | Δ |
|---|---|---|---|
| `precreate` (`pollless-1927`) | 24,38 ms, 25,09 fps | 30,55 ms, 24,09 fps | **+4,18 %** |
| `bindlayout` | 22,62 ms, 24,79 fps | 21,99 ms, 25,14 fps | −1,39 %, IC∋0 |

A-second n'est pas systématiquement meilleur ; les A varient de 39 %
entre sessions, écrasant un effet de 4 %. Aucune AB archivée.
0-20 s→20-57 s (`draw`) : +24,3/+5,7 % (`precreate` A/B), +0,2/+4,0 %
(`bindlayout`) : dégradation post-spawn, aucune montée en régime.
Piège : `precreate-session/` réécrit par levier (annexe `interleave`,
logs `pollless`) ; Δ pris dans les launch-logs.

**Trancher** : une session A/A BA, B=`witness-1950` (md5 `078a9bb592…`) :
`scripts/xbox-precreate-ab-session.sh --aa --order BA`. Ordre ABA
(A1, B, A2 ≤10 min) et `--aa` (seuil ±2 %) ajoutés ; `bash -n` +
dry-runs OK. B≈−4 % ⇒ biais prouvé, verdicts BA à refaire en ABA/ABBA.
