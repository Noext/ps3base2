#!/usr/bin/env bash
# Tests synthétiques de xbox-closure-report.sh — aucune console, aucun run.
# Sessions A/B fabriquées (frames.bin GFRM1+GVBS1 + ps3base.log ly-) :
# conformes (B apparié ≤20 %), non conforme (B bad), tronquée (fenêtre KO),
# source estimée gap sur B (exact contre estimé = REFUS), DEVICE_LOST>0 sur
# A, restauration absente. Vérifie rapport + verdicts + codes retour.
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
TOOL="$HERE/xbox-closure-report.sh"
PY=$(command -v python3 || true)
[ -n "$PY" ] || { echo "skip: python3 absent" >&2; exit 0; }
CASES=0; FAILS=0
check() { CASES=$((CASES+1)); if [ "$2" = 0 ]; then echo "ok $CASES - $1"; else FAILS=$((FAILS+1)); echo "FAIL $CASES - $1 $3" >&2; fi; }

TMPD=$(mktemp -d "${TMPDIR:-/tmp/opencode}/closure-test.XXXXXX" 2>/dev/null \
    || mktemp -d /tmp/closure-test.XXXXXX) || { echo "mktemp impossible" >&2; exit 1; }
trap 'rm -rf "$TMPD"' EXIT

"$PY" - "$TMPD" <<'PYEOF'
import os, struct, sys
tmp = sys.argv[1]
MAGIC = b"GFRM1\x00\x00\x00"
GFRM = struct.Struct("<d12f6I")
GVBS = struct.Struct("<4q3q2Q2I")
VB_MS = 1000.0 / 60.0
LY_T = 10.0


def vb_clean(i):
    if i % 200 == 0:
        return 4
    if i % 25 == 0:
        return 3
    return 2


def vb_bad(i):
    if i < 160:
        return 3
    if i < 240:
        return 4
    return 2


def write_leg(root, name, kind, mode="log", truncated=False, dl=False):
    leg = os.path.join(root, name)
    os.makedirs(leg, exist_ok=True)
    n = 400
    span = 17.0 if truncated else 19.8
    out = bytearray(MAGIC)
    lines = ["I   %.6f [ 100] input: vpad file: ly- at 0.20s for 62.00s" % LY_T]
    for i in range(n):
        t = LY_T + 5.2 + span * i / (n - 1)
        nb = vb_clean(i) if kind == "clean" else vb_bad(i)
        draws = 1100 + ((i % 5) - 2) * 10
        gap = nb * VB_MS
        out += GFRM.pack(float(t), float(gap), 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                         0.0, 0.0, 0.0, 0.0, 0.0, int(draws), 0, 0, 0, 0, 0)
        if mode == "log":
            out += GVBS.pack(int(t * 1e9), 0, 0, int(t * 1e9), 0, 0, 0,
                             int(nb), 1000, 0, 0)
            lines.append(
                "I   %.6f [ 200] wgpu: framebudget: f=%d draws=%d "
                "draw_ms=1.000 top1_ms=1.000 top5_ms=1.000 submit_ms=0.100 "
                "wait_ms=1.000 vb=%d total_ms=%.3f"
                % (t, i, draws, nb, gap))
    if dl:
        lines.append("I   %.6f [ 300] DEVICE LOST (fixture)" % (LY_T + 6.0))
    with open(os.path.join(leg, "frames.bin"), "wb") as fh:
        fh.write(bytes(out))
    with open(os.path.join(leg, "ps3base.log"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def sess(name, ka, kb, mode_a="log", mode_b="log", trunc_a=False, dl_a=False,
         restored=True):
    root = os.path.join(tmp, name)
    os.makedirs(root)
    write_leg(root, "A", ka, mode_a, trunc_a, dl_a)
    write_leg(root, "B", kb, mode_b, trunc_a)
    sl = []
    if restored:
        sl.append("00:01:00  c36ba73b restaurée: md5=c36ba73beeb2ce327c031a3249c4a6ff (flux)")
        sl.append("00:02:00  partage final: c36ba73b prouvée (md5=c36ba73beeb2ce327c031a3249c4a6ff)")
    with open(os.path.join(root, "session.log"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(sl) + "\n")
    return root


sess("bonne1", "clean", "clean")
sess("bonne2", "clean", "clean")
sess("mauvaise", "clean", "bad")
sess("tronquee", "clean", "clean", trunc_a=True)
sess("mixte", "clean", "clean", mode_a="log", mode_b="gap")
sess("devlost", "clean", "clean", dl_a=True)
sess("norest", "clean", "clean", restored=False)
print("fixtures OK")
PYEOF
[ $? -eq 0 ] || { echo "génération des fixtures impossible" >&2; exit 1; }

run() { # $1=sortie-json-ou-vide, reste=args -> rc ; sortie dans $TMPD/out.txt
    local js="$1"; shift
    if [ -n "$js" ]; then
        timeout 900 bash "$TOOL" "$@" --json >"$TMPD/out.txt" 2>&1
    else
        timeout 900 bash "$TOOL" "$@" >"$TMPD/out.txt" 2>&1
    fi
    return $?
}
has() { grep -qF "$2" "$TMPD/out.txt"; }
tailof() { tail -c 600 "$TMPD/out.txt"; }

# 1. deux conformes -> JALON ATTEINT rc=0
run "" "$TMPD/bonne1" "$TMPD/bonne2"; rc=$?
{ [ $rc -eq 0 ]; }; check "bonne+bonne rc=0" $? "$(tailof x)"
has x "JALON ATTEINT"; check "bonne+bonne verdict global" $? "$(tailof x)"
has x "conforme"; check "bonne+bonne verdict session" $? ""
has x "Fenêtre"; check "fenêtre dite" $? ""
has x "n/bras"; check "n/bras dit" $? ""
has x "apparié ±10 %"; check "apparié dit" $? ""
has x "Δgap apparié"; check "Δgap dit" $? ""
has x "DEVICE_LOST"; check "DEVICE_LOST dit" $? ""
has x "restauration"; check "restauration dite" $? ""
has x "p50="; [ $? -ne 0 ]; check "jamais de p50 en conclusion (valeurs)" $? "$(tailof x)"
{ grep -qF "jamais de p50" "$TMPD/out.txt"; }; check "refus p50 dit" $? ""

# 2. une conforme + une non conforme -> À CONFIRMER rc=1
run "" "$TMPD/bonne1" "$TMPD/mauvaise"; rc=$?
{ [ $rc -eq 1 ]; }; check "bonne+mauvaise rc=1" $? "$(tailof x)"
has x "À CONFIRMER"; check "bonne+mauvaise verdict" $? "$(tailof x)"
has x "non conforme"; check "mauvaise non conforme" $? ""

# 3. fenêtre KO -> INVALIDE rc=2
run "" "$TMPD/bonne1" "$TMPD/tronquee"; rc=$?
{ [ $rc -eq 2 ]; }; check "fenêtre KO rc=2" $? "$(tailof x)"
has x "INVALIDE"; check "fenêtre KO verdict global" $? "$(tailof x)"
has x "invalide"; check "fenêtre KO verdict session" $? ""
has x "NON exploitable"; check "fenêtre KO raison" $? ""

# 4. deux non conformes -> NON ATTEINT rc=1
run "" "$TMPD/mauvaise" "$TMPD/mauvaise"; rc=$?
{ [ $rc -eq 1 ]; }; check "mauvaise+mauvaise rc=1" $? "$(tailof x)"
has x "NON ATTEINT"; check "mauvaise+mauvaise verdict" $? "$(tailof x)"

# 5. exact contre estimé -> REFUS, invalide rc=2
run "" "$TMPD/bonne1" "$TMPD/mixte"; rc=$?
{ [ $rc -eq 2 ]; }; check "exact vs estimé rc=2" $? "$(tailof x)"
has x "INVALIDE"; check "exact vs estimé verdict" $? "$(tailof x)"
has x "REFUS"; check "refus dit" $? ""

# 6. DEVICE_LOST>0 -> invalide rc=2
run "" "$TMPD/devlost" "$TMPD/bonne2"; rc=$?
{ [ $rc -eq 2 ]; }; check "DEVICE_LOST rc=2" $? "$(tailof x)"
has x "DEVICE_LOST="; check "DEVICE_LOST dit" $? ""

# 7. restauration absente -> invalide rc=2
run "" "$TMPD/norest" "$TMPD/bonne2"; rc=$?
{ [ $rc -eq 2 ]; }; check "restauration absente rc=2" $? "$(tailof x)"
has x "restauration c36ba73b non prouvée"; check "restauration raison" $? ""

# 8. --json : verdict + sessions + params
run j "$TMPD/bonne1" "$TMPD/bonne2"; rc=$?
"$PY" - "$TMPD/out.txt" "$rc" <<'PYEOF'
import json, sys
ok = True
try:
    d = json.load(open(sys.argv[1], encoding="utf-8"))
    ok = (d["verdict"] == "JALON ATTEINT" and d["code_retour"] == 0
          and int(sys.argv[2]) == 0
          and len(d["sessions"]) == 2
          and d["params"]["target_pct_ge3"] == 20
          and all(s["valide"] and s["conforme"] for s in d["sessions"])
          and "## Session 1" in d["markdown"])
except Exception as exc:
    ok = False
    print("json: %s" % exc, file=sys.stderr)
sys.exit(0 if ok else 1)
PYEOF
check "json JALON ATTEINT structuré" $? "$(tailof x)"

# 9. --target surcharge : cible 3 % rend les bonnes non conformes -> NON ATTEINT
run "" "$TMPD/bonne1" "$TMPD/bonne2" --target 3; rc=$?
{ [ $rc -eq 1 ]; }; check "target=3 rc=1" $? "$(tailof x)"
has x "NON ATTEINT"; check "target=3 verdict" $? "$(tailof x)"

# 10. usage : une seule session -> rc=2, sans traceback
run "" "$TMPD/bonne1"; rc=$?
{ [ $rc -eq 2 ]; }; check "une session rc=2" $? "$(tailof x)"
has x "Traceback"; [ $? -ne 0 ]; check "usage sans traceback" $? ""

# 11. session absente -> rc=2
run "" "$TMPD/bonne1" "$TMPD/absente"; rc=$?
{ [ $rc -eq 2 ]; }; check "session absente rc=2" $? "$(tailof x)"

# 12. FORGE : sessions assemblées forge-sessions/<tag>/<A1|B1|B2|A2>/
#     (frames/frames.bin GFRM1+GVBS1, logs/ps3base.log, traces/, screenshots/)
"$PY" - "$TMPD" <<'PYEOF'
import os, struct, sys
tmp = sys.argv[1]
MAGIC = b"GFRM1\x00\x00\x00"
GFRM = struct.Struct("<d12f6I")
GVBS = struct.Struct("<4q3q2Q2I")
VB_MS = 1000.0 / 60.0
LY_T = 10.0


def vb_clean(i):
    if i % 200 == 0:
        return 4
    if i % 25 == 0:
        return 3
    return 2


def vb_bad(i):
    if i < 160:
        return 3
    if i < 240:
        return 4
    return 2


def write_run(root, run, kind, mode="log", verdict=None, dl=False):
    rdir = os.path.join(root, run)
    os.makedirs(os.path.join(rdir, "frames"), exist_ok=True)
    os.makedirs(os.path.join(rdir, "logs"), exist_ok=True)
    os.makedirs(os.path.join(rdir, "traces"), exist_ok=True)
    os.makedirs(os.path.join(rdir, "screenshots"), exist_ok=True)
    n = 400
    out = bytearray(MAGIC)
    lines = ["I   %.6f [ 100] input: vpad file: ly- at 0.20s for 62.00s" % LY_T]
    for i in range(n):
        t = LY_T + 5.2 + 19.8 * i / (n - 1)
        nb = vb_clean(i) if kind == "clean" else vb_bad(i)
        draws = 1100 + ((i % 5) - 2) * 10
        gap = nb * VB_MS
        out += GFRM.pack(float(t), float(gap), 0.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                         0.0, 0.0, 0.0, 0.0, 0.0, int(draws), 0, 0, 0, 0, 0)
        if mode == "log":
            # paires GFRM1+GVBS1 entrelacées ; log avec framebudget vb=
            out += GVBS.pack(int(t * 1e9), 0, 0, int(t * 1e9), 0, 0, 0,
                             int(nb), 1000, 0, 0)
            lines.append(
                "I   %.6f [ 200] wgpu: framebudget: f=%d draws=%d "
                "draw_ms=1.000 top1_ms=1.000 top5_ms=1.000 submit_ms=0.100 "
                "wait_ms=1.000 vb=%d total_ms=%.3f"
                % (t, i, draws, nb, gap))
        # mode "gap" : GFRM1 seul + log SANS framebudget => vb estimé round(gap)
    if dl:
        lines.append("I   %.6f [ 300] DEVICE LOST (fixture forge)" % (LY_T + 6.0))
    if verdict:
        lines.append("I   %.6f [ 400] verdict: %s" % (LY_T + 20.0, verdict))
    with open(os.path.join(rdir, "frames", "frames.bin"), "wb") as fh:
        fh.write(bytes(out))
    with open(os.path.join(rdir, "logs", "ps3base.log"), "w",
              encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")
    with open(os.path.join(rdir, "traces", "frametimeline.csv"), "w",
              encoding="utf-8") as fh:
        fh.write("t_ms,gap_ms,draw_ms,draws\n")
        for i in range(0, n, 40):
            t = LY_T + 5.2 + 19.8 * i / (n - 1)
            nb = vb_clean(i) if kind == "clean" else vb_bad(i)
            fh.write("%.3f,%.3f,1.000,%d\n"
                     % (t * 1000.0, nb * VB_MS, 1100 + ((i % 5) - 2) * 10))


def forge_sess(tag, ka, kb, mode_a="log", mode_b="log", verdicts=None,
               dl_a=False, missing=None):
    root = os.path.join(tmp, "forge-sessions", tag)
    os.makedirs(root)
    verdicts = verdicts or {}
    for run, kind, mode in (("A1", ka, mode_a), ("B1", kb, mode_b),
                            ("B2", kb, mode_b), ("A2", ka, mode_a)):
        if missing and run in missing:
            continue
        write_run(root, run, kind, mode,
                  verdicts.get(run) or "run-%s-ok" % run,
                  dl_a and run == "A1")
    return root


forge_sess("bonnefg1", "clean", "clean",
           verdicts={"A1": "forge-A1-OK", "B1": "forge-B1-OK",
                     "B2": "forge-B2-OK", "A2": "forge-A2-OK"})
forge_sess("bonnefg2", "clean", "clean")
forge_sess("mauvaisefg", "clean", "bad")
forge_sess("mixtefg", "clean", "clean", mode_a="log", mode_b="gap")
forge_sess("manquantefg", "clean", "clean", missing=("B2",))
forge_sess("devlostfg", "clean", "clean", dl_a=True)
print("fixtures forge OK")
PYEOF
[ $? -eq 0 ] || { echo "génération des fixtures forge impossible" >&2; exit 1; }

# 12a. forge : deux sessions conformes -> JALON ATTEINT rc=0
run "" --forge "$TMPD/forge-sessions/bonnefg1" "$TMPD/forge-sessions/bonnefg2"; rc=$?
{ [ $rc -eq 0 ]; }; check "forge bonne+bonne rc=0" $? "$(tailof x)"
has x "JALON ATTEINT"; check "forge bonne+bonne verdict global" $? "$(tailof x)"
has x "Runs forge"; check "runs forge dits" $? ""
has x "forge-A1-OK"; check "verdict forge par run dit" $? ""
has x "n/bras"; check "forge n/bras dit" $? ""
has x "apparié ±10 %"; check "forge apparié dit" $? ""

# 12b. forge : une conforme + une non conforme -> À CONFIRMER rc=1
run "" --forge "$TMPD/forge-sessions/bonnefg1" "$TMPD/forge-sessions/mauvaisefg"; rc=$?
{ [ $rc -eq 1 ]; }; check "forge bonne+mauvaise rc=1" $? "$(tailof x)"
has x "À CONFIRMER"; check "forge bonne+mauvaise verdict" $? "$(tailof x)"

# 12c. forge : sources mixtes (exact contre estimé) -> INVALIDE rc=2
run "" --forge "$TMPD/forge-sessions/bonnefg1" "$TMPD/forge-sessions/mixtefg"; rc=$?
{ [ $rc -eq 2 ]; }; check "forge exact vs estimé rc=2" $? "$(tailof x)"
has x "INVALIDE"; check "forge exact vs estimé verdict" $? "$(tailof x)"
has x "REFUS"; check "forge refus dit" $? ""

# 12d. forge : manche manquante -> INVALIDE rc=2
run "" --forge "$TMPD/forge-sessions/bonnefg1" "$TMPD/forge-sessions/manquantefg"; rc=$?
{ [ $rc -eq 2 ]; }; check "forge manche manquante rc=2" $? "$(tailof x)"
has x "INVALIDE"; check "forge manche manquante verdict" $? "$(tailof x)"
has x "REFUS"; check "forge manche manquante raison" $? ""

# 12e. forge : DEVICE_LOST dans logs/ -> INVALIDE rc=2
run "" --forge "$TMPD/forge-sessions/bonnefg1" "$TMPD/forge-sessions/devlostfg"; rc=$?
{ [ $rc -eq 2 ]; }; check "forge DEVICE_LOST rc=2" $? "$(tailof x)"
has x "DEVICE_LOST="; check "forge DEVICE_LOST dit" $? ""

echo "$CASES cas, $FAILS échec(s)"
[ "$FAILS" -eq 0 ]
