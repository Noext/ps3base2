# forge-client.py — Forge sans contact console

`$FORGE_URL=http://192.168.100.184:8000`, jeton `$FORGE_TOKEN` (env seul). Écritures : `forge-runs/<id>/` seul. Un `submit` = un `POST`, aucun retry : en cas de doute, vérifier `runs` avant resoumission explicite.

```sh
export FORGE_URL=http://192.168.100.184:8000
python3 scripts/forge-client.py runs --status queued --limit 20 --json
python3 scripts/forge-client.py submit --game gta --dll-path _candidates/gta/<build>.dll \
  --build-id <build> --description "…" --scenario gta-drive --max-duration 300 --json
ID=$(python3 -c "import json;print(json.load(open('forge-runs/<id>/submit.json'))['id'])")
python3 scripts/forge-client.py wait "$ID" --timeout 1500 --json
python3 scripts/forge-client.py status "$ID" --json
python3 scripts/forge-client.py artifacts "$ID" --json
python3 scripts/forge-client.py download "$ID" --json   # forge-runs/<id>/{screenshots,logs,frames,traces,reports}/ + manifest.json (sha256 vérifié, dll incluse)
```

Sorties : `0` ok/`done` · `1` `failed`/`422` · `2` `aborted` · `3` timeout local `wait` (relancer `wait`) · `4` injoignable · `5` auth · `6` `404` · `7` conflit (sans `--force`) · `8` protocole/sha256 · `64` usage.
