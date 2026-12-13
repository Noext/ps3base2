# PIXEL-VIA-FORGE — preuve pixel `mirror-lite` via forge (préparation, aucun run)

Possible aujourd'hui (`/root/Dev/forge`) : `gta_drive` pousse un vpad fixe
`ly-@0.20:62,triangle@63:1,r2@64:62` (`spec.rs:102`, put+relecture `real.rs:1275`) —
entrées identiques entre runs. Captures via `probes` : `measure_interval_ms`
(1–30000) accepté, mais `measure_shots` plafonné à 60 (`process_run.rs:607`),
défaut réel 5×30 s. Aucun champ `env` (`SubmitRun`) : `PS3BASE_MIRROR_LITE`
non injectable.

Manque : (1) `env` → `LocalState\env.txt` avant launch ; (2) plafond ≥200
captures ; (3) `watchdog_identical=3` désactivable — faux `frozen_screen`
à 0,2 s sur écrans statiques. DLL cible : lecteur `env.txt` générique requis.

Commande une fois livré (même DLL, deux runs ; renommer `shot-k`→`img-(k+1)`) :

```sh
curl -X POST $FORGE/api/runs -d '{"game":"gta","dll_path":"_candidates/gta/mirror-vb2-0902.dll","scenario_code":"gta_drive","env":{"PS3BASE_MIRROR_LITE":"1"},"probes":{"measure_shots":200,"measure_interval_ms":200},"max_duration_s":1200}'
# idem avec "0", télécharger les artefacts, puis :
python3 xbox-pixel-proof.py --pairs ON OFF --min 200
```
