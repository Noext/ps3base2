#!/bin/sh
# tests/deploy_contract.sh -- does tools/xbox/deploy.sh speak the Device Portal
# protocol we documented? Runs it against tests/mock_deviceportal.py, which
# checks the auth header, the CSRF token, the multipart field name and the
# endpoints. NOT a substitute for a console: it proves the SHAPE of the
# requests, which is the part that can be checked without one.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
repo=$(dirname "$here")
tmp=$(mktemp -d)
trap 'kill "$pid" 2>/dev/null || true; rm -rf "$tmp"' EXIT INT TERM

openssl req -x509 -newkey rsa:2048 -nodes -keyout "$tmp/key.pem" -out "$tmp/cert.pem" \
    -days 1 -subj '/CN=127.0.0.1' >/dev/null 2>&1
cat "$tmp/key.pem" "$tmp/cert.pem" > "$tmp/mock.pem"

MOCK_CERT="$tmp/mock.pem" MOCK_PORT=11443 python3 "$here/mock_deviceportal.py" >"$tmp/mock.log" 2>&1 &
pid=$!
for _ in $(seq 1 50); do curl -sk https://127.0.0.1:11443/__ping >/dev/null 2>&1 && break; sleep 0.2; done

printf 'not a real package' > "$tmp/app.msix"
printf 'not a real certificate' > "$tmp/app.cer"
printf 'XBOX_PUBLISHER_DISPLAY="Test"\n' > "$tmp/game.env"

XBOX_DEVICE_PASSWORD=mock tools/xbox/deploy.sh --config "$tmp/game.env" \
    --host 127.0.0.1 --user mockuser --package "$tmp/app.msix" --cert "$tmp/app.cer" > "$tmp/out.log" 2>&1 \
    || { echo "FAIL: deploy.sh exited non-zero"; cat "$tmp/out.log"; exit 1; }

curl -sk https://127.0.0.1:11443/__requests > "$tmp/req.json"
python3 - "$tmp/req.json" <<'PY'
import json, sys
reqs = json.load(open(sys.argv[1]))
paths = [r['path'] for r in reqs]
ok = True
def check(cond, msg):
    global ok
    print(('ok   ' if cond else 'FAIL ') + msg)
    ok = ok and cond
check('/api/auth/csrf-token' in paths, 'demande le jeton CSRF')
check(any(r['path'] == '/api/app/packagemanager/certificate' and r['method'] == 'POST' for r in reqs), 'televerse le certificat')
check(any(r['path'] == '/api/app/packagemanager/package' and r['method'] == 'POST' for r in reqs), 'televerse le paquet')
posts = [r for r in reqs if r['method'] == 'POST']
check(all(r['csrf'] == 'mock-csrf-token' for r in posts), 'reutilise le jeton sur chaque POST')
api = [r for r in reqs if r['path'].startswith('/api/')]
check(api and all(r['auth'].startswith('Basic ') for r in api), 'authentifie chaque requete /api/')
check(all(r['bytes'] > 0 for r in posts), 'envoie un corps non vide')
sys.exit(0 if ok else 1)
PY

echo '=== deploy.sh output ==='
cat "$tmp/out.log"
