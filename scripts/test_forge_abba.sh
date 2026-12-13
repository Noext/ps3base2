#!/usr/bin/env bash
# Tests synthétiques de forge-abba.sh — faux client, aucun POST réel.
# Couverture : garde file équipe, garde doublon (serveur + historique),
# épingle md5/taille, wait/download/status, amorçage submit-A.json.
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
TOOL="$HERE/forge-abba.sh"
[ -f "$TOOL" ] || { echo "forge-abba.sh absent" >&2; exit 1; }
PY=$(command -v python3 || true)
[ -n "$PY" ] || { echo "skip: python3 absent" >&2; exit 0; }

TMPD=$(mktemp -d "${TMPDIR:-/tmp/opencode}/forge-abba-test.XXXXXX" 2>/dev/null \
    || mktemp -d /tmp/forge-abba-test.XXXXXX) || { echo "mktemp impossible" >&2; exit 1; }
trap 'rm -rf "$TMPD"' EXIT
mkdir -p "$TMPD/pioche"

cat > "$TMPD/fakeclient.py" <<'PYEOF'
#!/usr/bin/env python3
import json, os, sys
RUN = "fake-A"
def emit(o): print(json.dumps(o))
def main(argv):
    if not argv: return 64
    cmd, st = argv[0], os.environ.get("FAKE_STATUS", "done")
    if cmd == "runs":
        data = [{"id": RUN, "status": st, "submitted_by": "perf-gta",
                 "scenario_code": "gta_drive",
                 "dll": {"build_id": "frames-hist-vb2-0838"}}]
        if st == "none": data = []
        emit({"data": data}); return 0
    if cmd == "submit":
        emit({"id": RUN, "status": st}); return 0
    if cmd == "status":
        emit({"id": argv[1], "status": st}); return 0
    if cmd == "wait":
        emit({"id": argv[1], "status": os.environ.get("FAKE_TERMINAL", "done")}); return 0
    if cmd == "artifacts":
        emit({"data": [{"id": "a1", "kind": "frames", "name": "frames.bin",
                        "size_bytes": 4, "sha256": ""}]}); return 0
    if cmd == "download":
        import hashlib, pathlib
        run = argv[1]
        d = pathlib.Path("forge-runs") / run[:8] / "frames"
        d.mkdir(parents=True, exist_ok=True)
        (d / "frames.bin").write_bytes(b"FAKE")
        m = {"run_id": run, "files": []}
        (pathlib.Path("forge-runs") / run[:8] / "manifest.json").write_text(
            json.dumps(m), encoding="utf-8")
        emit({"run_id": run, "files": 1, "errors": [], "bytes": 4}); return 0
    return 64
if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
PYEOF

mkdir -p "$TMPD/pioche/forge-runs"
# submit-A.json canonique : xbox-proof/forge-runs/, sinon copie moteur/ps3base2
SEED=""
for c in "$HERE/../forge-runs/submit-A.json" \
         /root/Dev/ps3/xbox-proof/forge-runs/submit-A.json \
         /root/Dev/ps3/moteur/forge-runs/submit-A.json \
         /root/Dev/ps3/moteur/ps3base2/forge-runs/submit-A.json; do
    [ -f "$c" ] && { SEED=$c; break; }
done
[ -n "$SEED" ] && cp "$SEED" "$TMPD/pioche/forge-runs/submit-A.json" || true

CASES=0; FAILS=0
check() { CASES=$((CASES+1)); if [ "$2" = 0 ]; then echo "ok $CASES - $1"; else FAILS=$((FAILS+1)); echo "FAIL $CASES - $1 (rc=$2)" >&2; fi; }

run_tool() { # $1=statut serveur, reste = args forge-abba
    local st=$1; shift
    (cd "$TMPD/pioche" && FAKE_STATUS=$st FORGE_ABBA_CLIENT="$TMPD/fakeclient.py" \
        FORGE_ABBA_CANDIDATES=/root/Dev/ps3/moteur/_candidates/gta \
        bash "$TOOL" "$@")
}

# amorçage depuis submit-A.json (A1 seedée ; status rafraîchit le statut
# depuis le serveur — fake = done)
run_tool done status >/dev/null 2>&1
"$PY" -c "
import json,sys
d=json.load(open('$TMPD/pioche/forge-runs/abba-state.json'))
leg=d['legs']['A1']
assert leg['run_id']=='run-1797150582264960973-286066', leg
assert leg['build_id']=='frames-hist-vb2-0838', leg
assert leg['status'] in ('done','failed'), leg
assert any(h['run_id']==leg['run_id'] for h in d['history']), d['history']
" 2>/dev/null; check "amorçage submit-A.json → A1 seedée + status rafraîchi" $?

# submit A libre (serveur done, queue libre) → A1 remplacée par fake-A done
run_tool done submit A >/dev/null 2>&1; rc=$?
check "submit A libre → rc 0" $([ $rc -eq 0 ] && echo 0 || echo 1)

# garde file équipe : serveur queued → refus rc 7, aucun POST
run_tool queued submit B >/dev/null 2>&1; rc=$?
check "garde file équipe (serveur queued) → rc 7" $([ $rc -eq 7 ] && echo 0 || echo 1)

# garde doublon historique : historique A1 queued, serveur libre (none) → submit A2 refusé
"$PY" - "$TMPD/pioche/forge-runs/abba-state.json" <<'PYEOF'
import json, sys
p = sys.argv[1]
d = json.load(open(p))
d["legs"]["A1"]["status"] = "queued"
d["history"][0]["status"] = "queued"
json.dump(d, open(p, "w"), indent=1)
PYEOF
# le faux client en mode none ne liste rien → la file serveur est libre,
# seul l'historique d'état porte le doublon
(cd "$TMPD/pioche" && FAKE_STATUS=none FORGE_ABBA_CLIENT="$TMPD/fakeclient.py" \
    FORGE_ABBA_CANDIDATES=/root/Dev/ps3/moteur/_candidates/gta \
    bash "$TOOL" submit A2 >/dev/null 2>&1); rc=$?
check "garde doublon historique (A2, A1 queued) → rc 7" $([ $rc -eq 7 ] && echo 0 || echo 1)

# épingle md5 KO → rc 8
mkdir -p "$TMPD/badcand"
"$PY" - "$TMPD/badcand/mirror-vb2-0902.json" <<'PYEOF'
import json, sys
d = json.load(open("/root/Dev/ps3/moteur/_candidates/gta/mirror-vb2-0902.json"))
d["md5"] = "0" * 32
json.dump(d, open(sys.argv[1], "w"))
PYEOF
(cd "$TMPD/pioche" && FAKE_STATUS=done FORGE_ABBA_CLIENT="$TMPD/fakeclient.py" \
    FORGE_ABBA_CANDIDATES="$TMPD/badcand" \
    bash "$TOOL" submit B >/dev/null 2>&1); rc=$?
check "épingle md5 KO → rc 8" $([ $rc -eq 8 ] && echo 0 || echo 1)

# wait terminal + download
run_tool done wait fake-A >/dev/null 2>&1; rc=$?
check "wait done → rc 0" $([ $rc -eq 0 ] && echo 0 || echo 1)
run_tool done download fake-A >/dev/null 2>&1; rc=$?
check "download done → rc 0, artefacts présents" $([ $rc -eq 0 ] && [ -f "$TMPD/pioche/forge-runs/fake-A/frames/frames.bin" ] && echo 0 || echo 1)

# download non terminal refusé sans --force
run_tool queued download fake-A >/dev/null 2>&1; rc=$?
check "download queued refusé → rc 7" $([ $rc -eq 7 ] && echo 0 || echo 1)

# dry-run : aucun POST, aucun état écrit
rm -rf "$TMPD/pioche/forge-runs"; mkdir -p "$TMPD/pioche/forge-runs"
[ -n "$SEED" ] && cp "$SEED" "$TMPD/pioche/forge-runs/submit-A.json" || true
run_tool done submit A --dry-run >/dev/null 2>&1; rc=$?
check "submit --dry-run → rc 0, aucun état écrit" $([ $rc -eq 0 ] && [ ! -f "$TMPD/pioche/forge-runs/abba-state.json" ] && echo 0 || echo 1)

echo "forge-abba: $((CASES-FAILS))/$CASES cas OK"
[ $FAILS -eq 0 ]
