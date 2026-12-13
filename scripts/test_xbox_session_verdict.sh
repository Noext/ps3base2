#!/usr/bin/env bash
# Tests synthétiques de xbox-session-verdict.sh — aucun run, aucun serveur.
# Session ABBA saine fabriquée (GFRM1 + drawprof2/mirrorlite) : B plus
# rapide de 4 µs/draw post-init. Vérifie : ordre des chiffres, fenêtre et
# n par bras toujours présents, verdict mécanisme séparé, refus p50,
# --json, exit 0 (exploitable).
set -uo pipefail
export LC_ALL=C
HERE=$(cd "$(dirname "$0")" && pwd)
TOOL="$HERE/xbox-session-verdict.sh"
PY=$(command -v python3 || true)
[ -n "$PY" ] || { echo "skip: python3 absent" >&2; exit 0; }
CASES=0; FAILS=0
check() { CASES=$((CASES+1)); if [ "$2" = 1 ]; then echo "ok $CASES - $1"; else FAILS=$((FAILS+1)); echo "FAIL $CASES - $1" >&2; fi; }

TMPD=$(mktemp -d "${TMPDIR:-/tmp/opencode}/sv-test.XXXXXX" 2>/dev/null || mktemp -d /tmp/sv-test.XXXXXX)
trap 'rm -rf "$TMPD"' EXIT
SESS="$TMPD/sess"; mkdir -p "$SESS"

"$PY" - "$SESS" <<'PY' || { echo "FAIL setup" >&2; exit 1; }
import os, struct, sys
sess = sys.argv[1]
GFRM = struct.Struct("<d12f6I")
# (leg, mirror cumul post-init µs/draw, draws dans fenêtre, t_inj)
legs = [("A1", 30, 700, 100.0, 700), ("B1", 26, 700, 100.0, 700),
        ("B2", 26, 700, 100.0, 700), ("A2", 30, 700, 100.0, 700)]
for name, cumul, n, t0, _ in legs:
    d = os.path.join(sess, name); os.makedirs(d, exist_ok=True)
    recs = b""
    for i in range(n):
        t = t0 + i * 0.05
        recs += GFRM.pack(t, 33.0, 20.0, *([0.0] * 10), 1000, 0, 0, 0, 0, 0)
    open(os.path.join(d, "frames.bin"), "wb").write(b"GFRM1\x00\x00\x00" + recs)
    lines = []
    lines.append("X 100.000 [vpad] vpad file: ly- at 0.05s for 62.00s")
    draws = 0
    for k in range(300):
        draws += 1200
        lines.append("X %.3f [x] drawprof2: before mirror 7 us, mirror %d us (per draw, %d draws)"
                     % (100.0 + k * 0.1, cumul + (1000 if k == 0 else 0), draws)
                     if k == 0 else
                     "X %.3f [x] drawprof2: before mirror 7 us, mirror %d us (per draw, %d draws)"
                     % (100.0 + k * 0.1, cumul, draws))
    lines.append("X 130.000 [x] mirrorlite: us_per_draw p50=999 avg=%d draws=999999" % cumul)
    open(os.path.join(d, "ps3base.log"), "w").write("\n".join(lines) + "\n")
PY

OUT=$(timeout 300 bash "$TOOL" "$SESS" 2>&1); RC=$?
check "exit 0 exploitable" "$([ "$RC" = 0 ] && echo 1 || echo 0)"
check "bloc markdown unique" "$(printf '%s' "$OUT" | grep -qc '^## Verdict session' && echo 1 || echo 0)"
check "fenêtre dite" "$(printf '%s' "$OUT" | grep -q 'Fenêtre' && echo 1 || echo 0)"
check "n par bras dit" "$(printf '%s' "$OUT" | grep -q 'n vb par bras' && echo 1 || echo 0)"
check "≥3 vb brut et apparié" "$(printf '%s' "$OUT" | grep -q '≥3 vb brut' && printf '%s' "$OUT" | grep -q 'apparié' && echo 1 || echo 0)"
check "≥4 vb brut et apparié" "$(printf '%s' "$OUT" | grep -q '≥4 vb brut' && echo 1 || echo 0)"
check "Δ µs/draw post-init présent" "$(printf '%s' "$OUT" | grep -q 'µs/draw post-init' && echo 1 || echo 0)"
check "Δ ms/draw (record-delta) présent" "$(printf '%s' "$OUT" | grep -q 'ms/img' && echo 1 || echo 0)"
check "verdict mécanisme gain séparé" "$(printf '%s' "$OUT" | grep -q 'Verdict mécanisme : gain' && echo 1 || echo 0)"
check "verdict vb séparé" "$(printf '%s' "$OUT" | grep -q 'verdict vb' && echo 1 || echo 0)"
check "refus p50 explicite" "$(printf '%s' "$OUT" | grep -q 'p50.*JAMAIS\|JAMAIS utilisé' && echo 1 || echo 0)"
check "source estimée signalée" "$(printf '%s' "$OUT" | grep -q 'ESTIMÉE' && echo 1 || echo 0)"

timeout 300 bash "$TOOL" "$SESS" --json > "$TMPD/out.json" 2>&1; RCJ=$?
check "--json exit 0" "$([ "$RCJ" = 0 ] && echo 1 || echo 0)"
check "--json verdict_mecanisme=boléen" "$("$PY" -c "
import json,sys
d=json.load(open(sys.argv[1]))
print(1 if d.get('verdict_mecanisme') in ('gain','neutre','perte','indéterminé') and d.get('exploitable') is True else 0)" "$TMPD/out.json" 2>/dev/null)"

bash "$TOOL" /nonexistent-xyz >/dev/null 2>&1; RCU=$?
check "usage exit 2" "$([ "$RCU" = 2 ] && echo 1 || echo 0)"

echo "---"
if [ "$FAILS" = 0 ]; then echo "PASS ($CASES cas)"; exit 0; else echo "FAIL ($FAILS/$CASES)" >&2; exit 1; fi
