# STALLPROBE-ACCEPT — invalider un run en 30 s

Une ligne `stall:` n'est **recevable** que si les 7 champs sont présents.

| champ | invalide si |
|---|---|
| `gap_ms` | absent, ≤ 50 |
| `t` | absent, ou décroissant d'une ligne à l'autre |
| `rsx_silence_ms` | absent, nul, ou > `gap_ms` |
| `rsx_silence_at` | absent, ou hors `[t, t+gap_ms]` |
| `rsx_wait` | absent (attendu : `fifo_empty`, `sema_wait`, `put`, `get`, `none`) |
| `threads=[...]` | < 3 threads ; thread `blocked` sans `sys=N` ni `since=ms` ; `since` > `gap_ms` ; `running` sans `pc=0x..` ; espace interne (le parseur coupe au 1er espace) |
| `unblocked_by` | absent alors que `rsx_wait=none` |

**Contrôles de run** — un seul échec ⇒ run invalide, aucune conclusion :

- 140–160 lignes `stall:` sur 195 s (≈ une par image > 50 ms de la fenêtre monde) ;
- ≥ 1 ligne avec `rsx_wait=sema_wait` ou `fifo_empty` ;
- ≥ 3 lignes listant un thread PPU `blocked` **avec** un numéro de syscall.

**Vérification automatique** :

```
python3 scripts/xbox-stall-report.py <log>
```

Tableau non vide obligatoire (images > 50 ms, causes → spikes → ms cumulées). Si « aucune ligne `stall:` » : run invalide, on ne conclut pas.
