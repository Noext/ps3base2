# AB-VERDICT — lire `stallprobe3` en une commande

`python3 scripts/xbox-ab-verdict.py ps3base.log`

Par image : `rM = cpu_MainThread/gap_ms` (et `rS = Σcpu/gap`). Médiane et p90
par classe : lentes (`sample` absent ou 0), normales (`sample=1`). Règle sur la
médiane `rM` : `≥ 0,8` → **A**, code PPU trop lent ; `≤ 0,5` avec MainThread
`running` → **B**, privé de CPU ; entre → **mixte** ; `≤ 0,5` mais `blocked`
→ **sommeil demandé** (ni A ni B). `rS > 1,3` sur les lentes signale une
compétition entre threads. Refus si moins de 20 lentes exploitables, `cpu=`
absent, ou aucun `sample=1` (code retour 1). Affiche le top 5 des threads par
CPU cumulé. `--json` pour la machine ; seuils surchargeables.
