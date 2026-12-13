#!/usr/bin/env bash
# xbox-closure-report.sh — RAPPORT DE CLÔTURE Xbox en UN bloc markdown.
#
# Usage : xbox-closure-report.sh SESSION1 SESSION2 [--target 20] [--json]
#         xbox-closure-report.sh --forge TAG1 TAG2 [--target 20] [--json]
#         xbox-closure-report.sh --help
# MODE FORGE : une session forge est forge-sessions/<tag>/ = 4 runs
#   A1/B1/B2/A2/, chacun frames/frames.bin (+GVBS1 éventuel),
#   logs/ps3base.log, traces/frametimeline.csv, screenshots/.
#   --forge force le mode ; sinon auto-détecté dès qu'une manche porte
#   frames/ ou logs/. Normalisation temporaire par liens symboliques
#   vers la disposition classique (A1/frames.bin + ps3base.log), puis
#   mêmes outils. Manche manquante ou frames.bin absent => invalide ;
#   restauration c36ba73b non exigée (pas de session.log forge) ;
#   DEVICE_LOST relu dans logs/*.log de chaque run ; verdict forge
#   par run affiché. Doc : docs/perf/CLOSURE-FORGE.md.
# Par session, lecture seule, aucun run, aucune console :
#   (a) xbox-window-check.py --json (fenêtre, n/bras, verdict fenêtre),
#   (b) xbox-vb-dist.py --match-draws 10 --json (%≥3 vb et %≥4 vb BRUTS
#       et APPARIÉS ±10 % — jamais de p50, jamais mélangé),
#   (c) xbox-gap-verdict.py --match-pct 10 --json (Δgap apparié + Δdraw),
#   (d) DEVICE_LOST et restauration relus dans session.log (voir ci-dessous).
# Sortie : UN bloc markdown ; pour chaque session : n/bras, fenêtre,
# % ≥3 vb et % ≥4 vb bruts et appariés ±10 %, Δgap apparié, Δdraw,
# DEVICE_LOST, restauration, et une ligne de verdict par session
# (conforme / non conforme / invalide) contre --target (défaut 20 %,
# bras candidat B, cible sur son % ≥3 vb apparié — cf. TARGET20).
# Ligne finale (et exit) : JALON ATTEINT (0) si les deux sessions sont
# conformes et valides ; À CONFIRMER (1) si une seule ; NON ATTEINT (1)
# sinon ; INVALIDE (2) si une session est invalide.
#
# Règles dures :
#   - jamais de p50 ;
#   - un bras en nb exacts (GVBS1/log) et l'autre en estimés (gap/csv)
#     => REFUS d'emblée, dit sur la ligne de verdict (invalide) ;
#     ids de source ≠ hors classe exacte => refus aussi ;
#   - Δgap apparié : si gap-verdict refuse, affiche Δ brut gap/draw ;
#   - DEVICE_LOST : compte session.log (device_lost=…, DEVICE LOST,
#     device lost) + logs de manches (1er log candidat/manche) ; >0 ou
#     illisible => invalide ;
#   - restauration : « c36ba73b prouvée » ou « restaurée: md5=… » dans
#     session.log (ou restore=ok) ; absente => invalide, pas devinée.
# Copies durables : ps3base2/scripts/ + xbox-proof/scripts/ (même fichier).
set -uo pipefail
export LC_ALL=C

usage() {
    awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"
}

SESSIONS=(); TARGET=20; JSON_OUT=0; FORGE=0
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --forge) FORGE=1 ;;
        --json) JSON_OUT=1 ;;
        --target) TARGET="${2:?--target attend un nombre}"; shift ;;
        --target=*) TARGET="${1#--target=}" ;;
        --*) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
        *) SESSIONS+=("$1") ;;
    esac
    shift
done
[ "${#SESSIONS[@]}" -eq 2 ] || { echo "exactement deux sessions requises (voir --help)" >&2; exit 2; }
case "$TARGET" in ''|*[!0-9.]*) echo "target invalide: $TARGET" >&2; exit 2 ;; esac
for s in "${SESSIONS[@]}"; do
    [ -d "$s" ] || { echo "session absente: $s" >&2; exit 2; }
done
S1=$(cd "${SESSIONS[0]}" && pwd); S2=$(cd "${SESSIONS[1]}" && pwd)

# --- forge : forge-sessions/<tag>/<A1|B1|B2|A2>/ (4 runs, cf. en-tête) ---
# Normalisation vers la disposition classique dans un miroir temporaire
# par liens symboliques (aucune copie ; $TMPD créé plus bas) : chaque
# manche devient <TMPD>/forgeN/<run>/ avec frames.bin -> frames/frames.bin,
# ps3base.log -> logs/ps3base.log, frametimeline.csv -> traces/…,
# lien screenshots/ si présent. Manches et verdicts forge lus en Python.
FORGE_MODE=0; FORGE_TAGS=()
for _s in "$S1" "$S2"; do
    for _l in A1 B1 B2 A2; do
        if [ -d "$_s/$_l/frames" ] || [ -d "$_s/$_l/logs" ]; then FORGE_MODE=1; fi
    done
done
[ "$FORGE" -eq 1 ] && FORGE_MODE=1
if [ "$FORGE_MODE" -eq 1 ]; then
    case "$S1" in */forge-sessions/*) FORGE_TAGS+=("$(basename "$S1")") ;;
        *) FORGE_TAGS+=("$(basename "$S1")") ;; esac
    case "$S2" in */forge-sessions/*) FORGE_TAGS+=("$(basename "$S2")") ;;
        *) FORGE_TAGS+=("$(basename "$S2")") ;; esac
fi
PY=$(command -v python3 || true)
[ -n "$PY" ] || { echo "python3 introuvable" >&2; exit 2; }

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
pick() { # $1=nom -> chemin résolu (même dossier, ps3base2, moteur, xbox-proof)
    local f="$1" p
    for p in "$SCRIPT_DIR/$f" \
             "$SCRIPT_DIR/../ps3base2/scripts/$f" \
             "$SCRIPT_DIR/../../ps3base2/scripts/$f" \
             "/root/Dev/ps3/xbox-proof/scripts/$f" \
             "/root/Dev/ps3/moteur/ps3base2/scripts/$f" \
             "/root/Dev/ps3/moteur/scripts/$f" \
             "/root/Dev/ps3/artifacts/xbox-tools/$f"; do
        [ -f "$p" ] && { printf '%s' "$p"; return 0; }
    done
    return 1
}
TOOL_W=$(pick xbox-window-check.py || true)
TOOL_V=$(pick xbox-vb-dist.py || true)
TOOL_G=$(pick xbox-gap-verdict.py || true)
[ -n "$TOOL_W" ] && [ -n "$TOOL_V" ] || {
    echo "outil source introuvable (xbox-window-check.py / xbox-vb-dist.py)" >&2; exit 2; }

TMPD=$(mktemp -d "${TMPDIR:-/tmp/opencode}/closure-report.XXXXXX" 2>/dev/null \
    || mktemp -d /tmp/closure-report.XXXXXX) || { echo "mktemp impossible" >&2; exit 2; }
trap 'rm -rf "$TMPD"' EXIT

# --- forge : miroir temporaire (liens symboliques, zéro copie) ---
if [ "$FORGE_MODE" -eq 1 ]; then
    F1="$TMPD/forge1"; F2="$TMPD/forge2"; mkdir -p "$F1" "$F2"
    for _run in A1 B1 B2 A2; do
        mkdir -p "$F1/$_run" "$F2/$_run"
        for _pair in "frames:frames.bin" "logs:ps3base.log" "traces:frametimeline.csv"; do
            _d=${_pair%%:*}; _f=${_pair##*:}
            [ -e "$S1/$_run/$_d/$_f" ] && ln -s "$S1/$_run/$_d/$_f" "$F1/$_run/$_f"
            [ -e "$S2/$_run/$_d/$_f" ] && ln -s "$S2/$_run/$_d/$_f" "$F2/$_run/$_f"
        done
        [ -d "$S1/$_run/screenshots" ] && ln -s "$S1/$_run/screenshots" "$F1/$_run/screenshots"
        [ -d "$S2/$_run/screenshots" ] && ln -s "$S2/$_run/screenshots" "$F2/$_run/screenshots"
    done
    # Manches forge absentes : marqueur posé pour le refus explicite
    # (le miroir ne doit pas laisser croire à une manche complète).
    : > "$TMPD/forge1.missing-manches"; : > "$TMPD/forge2.missing-manches"
fi

run_tool() { # $1=outil $2=json-sortie $3.. args ; rc conservé, jamais propagé
    local tool="$1" out="$2"; shift 2
    if [ -z "$tool" ]; then : > "$out"; return 127; fi
    timeout 600 "$PY" "$tool" "$@" > "$out" 2>"$out.log"
    return $?
}

# (a) fenêtre, (b) vb bruts+appariés ±10 %, (c) Δgap apparié (+Δdraw)
# forge : les outils lisent le miroir temporaire (disposition classique)
P1="$S1"; P2="$S2"
if [ "$FORGE_MODE" -eq 1 ]; then P1="$F1"; P2="$F2"; fi
run_tool "$TOOL_W" "$TMPD/w1.json" "$P1" --json; RCW1=$?
run_tool "$TOOL_V" "$TMPD/v1.json" "$P1" --match-draws 10 --json; RCV1=$?
run_tool "$TOOL_G" "$TMPD/g1.json" "$P1" --json; RCG1=$?
run_tool "$TOOL_W" "$TMPD/w2.json" "$P2" --json; RCW2=$?
run_tool "$TOOL_V" "$TMPD/v2.json" "$P2" --match-draws 10 --json; RCV2=$?
run_tool "$TOOL_G" "$TMPD/g2.json" "$P2" --json; RCG2=$?

"$PY" - "$S1" "$S2" "$TMPD" "$TARGET" "$JSON_OUT" \
    "$RCW1" "$RCV1" "$RCG1" "$RCW2" "$RCV2" "$RCG2" \
    "$FORGE_MODE" "${FORGE_TAGS[0]:-}" "${FORGE_TAGS[1]:-}" <<'PY'
import json, os, re, sys

(s1p, s2p, tmpd) = sys.argv[1], sys.argv[2], sys.argv[3]
target = float(sys.argv[4])
json_out = sys.argv[5] == "1"
rcs = []
for x in sys.argv[6:12]:
    try:
        rcs.append(int(x))
    except Exception:
        rcs.append(-1)
forge_mode = len(sys.argv) > 12 and sys.argv[12] == "1"
forge_tags = [sys.argv[13] if len(sys.argv) > 13 else "",
              sys.argv[14] if len(sys.argv) > 14 else ""]
NA = "n/a"
RE_DEVICE = re.compile(r"DEVICE\s+LOST|device lost", re.IGNORECASE)
RE_DEVICE_KV = re.compile(r"device_lost\s*=\s*(\d+)")
RE_REST = re.compile(
    r"c36ba73b.*(?:prouv[ée]e|restaur[ée]e\s*:|md5\s*=\s*c36ba73beeb2ce327c031a3249c4a6ff)"
    r"|restore\s*=\s*ok", re.IGNORECASE)
LOG_CANDIDATES = ("ps3base.log", "ps3base-session.log", "nav.log")


def lj(path):
    try:
        with open(path, encoding="utf-8-sig") as fh:
            return json.load(fh)
    except Exception:
        return None


def dig(d, *ks):
    cur = d
    for k in ks:
        if not isinstance(cur, dict):
            return None
        cur = cur.get(k)
    return cur


def isnum(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool)


def fr1(v):
    return NA if not isnum(v) else ("%.1f%%" % v)


def fi(v):
    return NA if not isnum(v) else "%d" % int(round(v))


def fsgn(v, nd=2):
    if not isnum(v):
        return NA
    return ("%+.*f" % (nd, v)).replace(".", ",")


def fic(ic, nd=1):
    if (not isinstance(ic, (list, tuple)) or len(ic) != 2
            or not isnum(ic[0]) or not isnum(ic[1])):
        return NA
    lo = ("%+.*f" % (nd, ic[0])).replace(".", ",")
    hi = ("%+.*f" % (nd, ic[1])).replace(".", ",")
    return "[" + lo + " ; " + hi + "]"


def trap(p):  # garde-fou rendu : jamais de traceback en sortie
    try:
        return p()
    except Exception as exc:
        print("n/a (%s)" % exc, file=sys.stderr)
        return ("", "INVALIDE", 2)


def eval_session(label, path, wj, vj, gj, rcw, rcv, rcg):
    s = {"session": label, "path": path, "valide": True, "conforme": False,
         "raisons": [], "fenetre_ok": None, "candidat": None, "reference": None,
         "source": {}, "exact": {}, "n_brut": {}, "n_app": {},
         "pct_ge3_brut": {}, "pct_ge4_brut": {}, "pct_ge3_app": {},
         "pct_ge4_app": {}, "diff_ge3_app": None, "diff_ge4_app": None,
         "delta_gap_app": None, "delta_gap_ci": None, "delta_gap_brut": None,
         "delta_draw_app": None, "delta_draw_brut": None,
         "gap_verdict": None, "device_lost": None, "device_logs": [],
         "restauration": None, "legs": [], "forge": None, "run_verdicts": {}}

    def invalide(r):
        s["valide"] = False
        s["raisons"].append(r)

    if forge_mode:
        s["forge"] = {"tag": None, "runs_present": {}, "runs_verdict": {},
                      "frames_bin_present": {}}
        for run in ("A1", "B1", "B2", "A2"):
            run_dir = os.path.join(path, run)
            pres = os.path.isdir(run_dir)
            s["forge"]["runs_present"][run] = pres
            s["forge"]["frames_bin_present"][run] = bool(
                pres and os.path.isfile(os.path.join(
                    run_dir, "frames", "frames.bin")))
            s["forge"]["runs_verdict"][run] = pick_run_verdict(run_dir) \
                if pres else None
            s["run_verdicts"][run] = s["forge"]["runs_verdict"][run]
        missing = [r for r in ("A1", "B1", "B2", "A2")
                   if not s["forge"]["runs_present"][r]]
        no_frames = [r for r in ("A1", "B1", "B2", "A2")
                     if not s["forge"]["frames_bin_present"][r]]
        if missing:
            invalide("REFUS forge : manche(s) manquante(s) %s — "
                     "session assemblée forge incomplète" % ", ".join(missing))
        if no_frames:
            invalide("REFUS forge : frames/frames.bin absent sur %s"
                     % ", ".join(no_frames))

    # --- (a) fenêtre ---
    if wj is None:
        s["fenetre_ok"] = False
        invalide("fenêtre illisible (xbox-window-check rc=%s)" % rcw)
    else:
        s["fenetre_ok"] = bool(wj.get("exploitable"))
        if not s["fenetre_ok"]:
            invalide("fenêtre non exploitable (xbox-window-check)")
        s["legs"] = [{"leg": l.get("leg"), "n": l.get("n"),
                      "n_tardif": l.get("n_tardif"), "span_s": l.get("span_s"),
                      "ok": bool(l.get("ok"))}
                     for l in (wj.get("legs") or [])]

    # --- candidat B (référence A), repli A signalé ---
    bras_v = dig(vj, "bras") or {}

    def arm_present(bras, arm):
        e = bras.get(arm) if isinstance(bras, dict) else None
        d = e.get("dist") if isinstance(e, dict) else None
        return bool(d) and bool(d.get("n"))

    if arm_present(bras_v, "B"):
        cand, ref = "B", "A"
    elif arm_present(bras_v, "A"):
        cand, ref = "A", "B"
    else:
        invalide("aucun bras exploitable (xbox-vb-dist sans distribution)")
        # DEVICE_LOST / restauration lus quand même, pour le rapport
        _scan_session_logs(s, path)
        return s
    s["candidat"], s["reference"] = cand, ref

    # --- (b2) sources : exact contre estimé = REFUS (règle dure) ---
    for arm in ("A", "B"):
        e = bras_v.get(arm) if isinstance(bras_v, dict) else None
        if isinstance(e, dict):
            s["source"][arm] = e.get("source_id")
            s["exact"][arm] = bool(e.get("exact"))
    ea, eb = s["exact"].get("A"), s["exact"].get("B")
    sa, sb = s["source"].get("A"), s["source"].get("B")
    if forge_mode and ea is not None and eb is not None and ea != eb:
        invalide("REFUS sources : bras en %s (exact=%s) vs %s (exact=%s) — "
                 "nb exacts contre estimés, jamais mélangés"
                 % (sa or NA, ea, sb or NA, eb))
    elif (sa is not None and sb is not None and sa != sb
          and not (ea and eb)):
        invalide("REFUS sources : ids différents (%s vs %s) — jamais mélangés"
                 % (sa, sb))

    # --- (b1) % ≥3 vb / % ≥4 vb bruts et appariés ±10 % ---
    m = dig(vj, "appariement_draws") or {}
    marms = m.get("arms") if isinstance(m, dict) else None

    def mdist(arm):
        e = marms.get(arm) if isinstance(marms, dict) else None
        return e.get("dist") if isinstance(e, dict) else None

    srcs_dist = 0
    for arm in ("A", "B"):
        d = dig(bras_v, arm, "dist")
        s["n_brut"][arm] = d.get("n") if isinstance(d, dict) else None
        if isinstance(d, dict):
            srcs_dist += 1
        s["pct_ge3_brut"][arm] = dig(bras_v, arm, "dist", "ge3vb", "pct")
        s["pct_ge4_brut"][arm] = dig(bras_v, arm, "dist", "ge4vb", "pct")
        md = mdist(arm)
        s["n_app"][arm] = md.get("n") if isinstance(md, dict) else None
        s["pct_ge3_app"][arm] = dig(md, "ge3vb", "pct") if isinstance(md, dict) else None
        s["pct_ge4_app"][arm] = dig(md, "ge4vb", "pct") if isinstance(md, dict) else None
    dic3 = dig(m, "diff", "ic95_pct") if isinstance(m, dict) else None
    dic4 = dig(m, "diff_ge4", "ic95_pct") if isinstance(m, dict) else None
    s["diff_ge3_app"] = list(dic3) if isinstance(dic3, (list, tuple)) else None
    s["diff_ge4_app"] = list(dic4) if isinstance(dic4, (list, tuple)) else None
    if vj is None:
        invalide("xbox-vb-dist illisible (rc=%s)" % rcv)
        if not isnum(s["pct_ge3_brut"].get(cand)):
            invalide("%% ≥3 vb brut candidat %s indisponible" % cand)
    elif srcs_dist < 2:
        invalide("distribution vb absente sur un bras (n brut indisponible)")
    elif not isinstance(marms, dict) or cand not in marms or ref not in marms:
        invalide("apparié ±10 %% absent (pas de paire A/B)")
    else:
        if m.get("verdict") == "non concluant (charge non comparable)":
            invalide("apparié non concluant : %s" % (m.get("raison") or "charge non comparable"))
        for arm in ("A", "B"):
            if not isnum(s["pct_ge3_app"].get(arm)):
                invalide("%% ≥3 vb apparié %s indisponible" % arm)

    # --- (c) Δgap apparié (±10 %) + Δdraw, repli brut dit ---
    app = dig(gj, "deltas") if isinstance(gj, dict) else None
    bru = dig(gj, "brut") if isinstance(gj, dict) else None
    s["gap_verdict"] = (gj.get("verdict") if isinstance(gj, dict) else None)
    if isinstance(app, dict) and isinstance(app.get("gap"), dict):
        s["delta_gap_app"] = app["gap"].get("delta")
        s["delta_gap_ci"] = app["gap"].get("ci95")
        dr = app.get("draw") if isinstance(app.get("draw"), dict) else {}
        s["delta_draw_app"] = dr.get("delta")
    elif not isinstance(gj, dict):
        s["raisons"].append("xbox-gap-verdict illisible (rc=%s) : Δgap n/a, "
                            "repli brut n/a" % rcg)
    if isinstance(bru, dict):
        s["delta_gap_brut"] = bru.get("gap")
        s["delta_draw_brut"] = bru.get("draw")

    _scan_session_logs(s, path)

    # --- conformité candidat contre --target (apparié ±10 %, borne ≤) ---
    p3 = s["pct_ge3_app"].get(cand)
    if not isnum(p3):
        s["raisons"].append("%% ≥3 vb apparié candidat %s indisponible — "
                            "conformité indécidable (n/a, pas d'invention)" % cand)
    else:
        s["conforme"] = bool(p3 <= target)
        if not s["conforme"]:
            s["raisons"].append("%% ≥3 vb apparié %s = %s > cible %s %%"
                                 % (cand, fr1(p3), ("%g" % target)))
    return s


RE_RUN_VERDICT = re.compile(
    r"[Vv]erdict[^\n:]*:\s*(\S.{1,60}?)(?:\s{2,}|\n|$)", re.IGNORECASE)
RE_VERDICT_FILES = ("verdict.txt", "VERDICT.txt", "verdict.md",
                    "run-verdict.txt", "summary.txt")


def pick_run_verdict(run_dir):
    """Verdict forge d'un run : fichier dédié sinon ligne `verdict:` du log."""
    for sub in ("", "logs"):
        for name in RE_VERDICT_FILES:
            p = os.path.join(run_dir, sub, name) if sub else \
                os.path.join(run_dir, name)
            if os.path.isfile(p):
                try:
                    with open(p, encoding="utf-8", errors="replace") as fh:
                        txt = fh.read().strip()
                except Exception:
                    continue
                if txt:
                    return txt.splitlines()[0].strip()[:80]
    for logname in ("ps3base.log", "session.log"):
        for sub in ("logs", ""):
            logp = os.path.join(run_dir, sub, logname) if sub else \
                os.path.join(run_dir, logname)
            if not os.path.isfile(logp):
                continue
            try:
                with open(logp, encoding="utf-8", errors="replace") as fh:
                    txt = fh.read()
            except Exception:
                continue
            found = None
            for mm in RE_RUN_VERDICT.finditer(txt):
                found = mm
            if found:
                return found.group(1).strip()
    return None


def _scan_session_logs(s, path):
    """DEVICE_LOST (session.log + 1er log/manche) et restauration c36ba73b."""
    total, logs = 0, []

    def scan_file(p):
        nonlocal total
        try:
            with open(p, encoding="utf-8", errors="replace") as fh:
                txt = fh.read()
        except Exception:
            return ""
        for _m in RE_DEVICE_KV.finditer(txt):
            total += int(_m.group(1))
        # toute ligne « DEVICE LOST » / « device lost » non déjà portée par
        # un device_lost=N compte une fois (évite le double comptage kv+txt)
        kv_lines = set()
        for _m in RE_DEVICE_KV.finditer(txt):
            kv_lines.add(txt[:_m.start()].count("\n"))
        for line_no, line in enumerate(txt.splitlines()):
            if (RE_DEVICE.search(line) and line_no not in kv_lines
                    and "device_lost=" not in line):
                total += 1
        return txt

    slog = os.path.join(path, "session.log")
    txt = scan_file(slog) if os.path.isfile(slog) else ""
    if txt:
        logs.append("session.log")
        s["restauration"] = "prouvée (c36ba73b)" if RE_REST.search(txt) else None
    for leg in sorted(os.listdir(path)) if os.path.isdir(path) else []:
        legdir = os.path.join(path, leg)
        if not os.path.isdir(legdir):
            continue
        for name in LOG_CANDIDATES + tuple(
                sorted(f for f in os.listdir(legdir) if f.endswith(".log"))):
            p = os.path.join(legdir, name)
            if os.path.isfile(p):
                scan_file(p)
                logs.append("%s/%s" % (leg, name))
                break
        # forge : logs/ du run (ps3base.log + tout *.log éventuel)
        ldir = os.path.join(legdir, "logs")
        if os.path.isdir(ldir):
            for fname in sorted(os.listdir(ldir)):
                if fname.endswith(".log"):
                    scan_file(os.path.join(ldir, fname))
                    logs.append("%s/logs/%s" % (leg, fname))
    s["device_lost"] = total
    s["device_logs"] = logs
    if not logs:
        s["raisons"].append("DEVICE_LOST illisible (aucun log session/manches)")
    elif total > 0:
        s["raisons"].append("DEVICE_LOST=%d > 0" % total)
    if s.get("restauration") is None:
        if forge_mode:
            s["raisons"].append("restauration c36ba73b non exigée en forge "
                                "(pas de session.log) — mention n/a, pas devinée")
        else:
            s["raisons"].append("restauration c36ba73b non prouvée "
                                "(session.log muet) — invalide, pas devinée")
    s["valide"] = s["valide"] and (total == 0) and \
        (forge_mode or s.get("restauration") is not None)


def verdict_session(s):
    if not s["valide"]:
        return "invalide"
    return "conforme" if s["conforme"] else "non conforme"


def render(sess, target):
    tgt = "%g" % target
    L = []
    if forge_mode:
        L.append("# Rapport de clôture forge — deux sessions (cible ≤ %s %%)" % tgt)
        L.append("")
        L.append("Mode forge : sessions assemblées forge-sessions/&lt;tag&gt;/ "
                 "(4 runs A1/B1/B2/A2, frames/frames.bin, logs/ps3base.log, "
                 "traces/frametimeline.csv, screenshots/). Cible : %% ≥3 vb "
                 "**apparié ±10 %%** (candidat B, ref A) ≤ %s %% (TARGET20) ; "
                 "jamais de p50 ; sources exactes vs estimées jamais mélangées." % tgt)
        L.append("")
    else:
        L += ["# Rapport de clôture Xbox — deux sessions (cible ≤ %s %%)" % tgt,
              "",
              "Cible : %% ≥3 vb **apparié ±10 %%** (bras candidat B, ref A) ≤ %s %% "
              "(TARGET20) ; jamais de p50 ; sources exactes vs estimées jamais "
              "mélangées." % tgt, ""]
    for i, s in enumerate(sess, 1):
        cand, ref = s["candidat"] or NA, s["reference"] or NA
        L.append("## Session %d — %s" % (i, s["session"]))
        L.append("")
        legs = ", ".join("%s n=%s tardif=%s span=%s s %s" % (
            l["leg"], fi(l["n"]), fi(l["n_tardif"]),
            NA if not isnum(l["span_s"]) else "%.2f" % l["span_s"],
            "OK" if l["ok"] else "KO") for l in s["legs"]) or NA
        L.append("- **Fenêtre** : %s — %s" % (
            "exploitable" if s["fenetre_ok"] else "NON exploitable", legs))
        if forge_mode and isinstance(s.get("forge"), dict):
            f = s["forge"]
            L.append("- **Runs forge** : %s ; verdicts forge : %s" % (
                ", ".join("%s %s" % (r, "présent" if f["runs_present"].get(r)
                                    else "MANQUANT") for r in ("A1", "B1", "B2", "A2")),
                ", ".join("%s=%s" % (r, s["run_verdicts"].get(r) or "n/a")
                          for r in ("A1", "B1", "B2", "A2"))))
        L.append("- **n/bras** : brut A=%s B=%s ; apparié A=%s B=%s" % (
            fi(s["n_brut"].get("A")), fi(s["n_brut"].get("B")),
            fi(s["n_app"].get("A")), fi(s["n_app"].get("B"))))
        L.append("- **%% ≥3 vb** : brut A %s → B %s ; **apparié ±10 %%** A %s → B %s "
                 "(Δ IC95 %s) ; candidat %s %s vs cible %s %%" % (
            fr1(s["pct_ge3_brut"].get("A")), fr1(s["pct_ge3_brut"].get("B")),
            fr1(s["pct_ge3_app"].get("A")), fr1(s["pct_ge3_app"].get("B")),
            fic(s["diff_ge3_app"]), cand, fr1(s["pct_ge3_app"].get(cand)), tgt))
        L.append("- **%% ≥4 vb** : brut A %s → B %s ; apparié ±10 %% A %s → B %s "
                 "(Δ IC95 %s) ; sources A=%s (exact=%s), B=%s (exact=%s)" % (
            fr1(s["pct_ge4_brut"].get("A")), fr1(s["pct_ge4_brut"].get("B")),
            fr1(s["pct_ge4_app"].get("A")), fr1(s["pct_ge4_app"].get("B")),
            fic(s["diff_ge4_app"]),
            s["source"].get("A") or NA, s["exact"].get("A"),
            s["source"].get("B") or NA, s["exact"].get("B")))
        if s["delta_gap_app"] is not None:
            L.append("- **Δgap apparié** (B−A) : %s ms IC95 %s ; **Δdraw** "
                     "apparié %s ms (brut gap %s, draw %s) — verdict "
                     "gap-verdict : %s" % (
                fsgn(s["delta_gap_app"]), fic(s["delta_gap_ci"]), fsgn(s["delta_draw_app"]),
                fsgn(s["delta_gap_brut"]), fsgn(s["delta_draw_brut"]),
                s["gap_verdict"] or NA))
        else:
            L.append("- **Δgap apparié** : n/a (gap-verdict refusé) — brut "
                     "gap %s ms, draw %s ms" % (fsgn(s["delta_gap_brut"]),
                                                 fsgn(s["delta_draw_brut"])))
        L.append("- **DEVICE_LOST** : %s ; **restauration** : %s" % (
            fi(s["device_lost"]) if s["device_lost"] is not None else NA,
            s["restauration"] or "non prouvée"))
        L.append("- **Verdict session %d : %s** (cible ≤ %s %%)" % (
            i, verdict_session(s), tgt))
        for r in s["raisons"]:
            L.append("  - %s" % r)
        L.append("")
    any_invalid = any(not s["valide"] for s in sess)
    both_conf = all(verdict_session(s) == "conforme" for s in sess)
    one_conf = any(verdict_session(s) == "conforme" for s in sess)
    if any_invalid:
        overall, code = "INVALIDE", 2
    elif both_conf:
        overall, code = "JALON ATTEINT", 0
    elif one_conf:
        overall, code = "À CONFIRMER", 1
    else:
        overall, code = "NON ATTEINT", 1
    L.append("- **Verdict global : %s** (exit %d)" % (overall, code))
    return "\n".join(L), overall, code


def lab(p, dft):
    return os.path.basename(os.path.normpath(p)) or dft


sess = [eval_session(lab(s1p, "S1"), s1p, lj(os.path.join(tmpd, "w1.json")),
                      lj(os.path.join(tmpd, "v1.json")),
                      lj(os.path.join(tmpd, "g1.json")), *rcs[0:3]),
        eval_session(lab(s2p, "S2"), s2p, lj(os.path.join(tmpd, "w2.json")),
                      lj(os.path.join(tmpd, "v2.json")),
                      lj(os.path.join(tmpd, "g2.json")), *rcs[3:6])]
if forge_mode:
    for i, s in enumerate(sess):
        if isinstance(s.get("forge"), dict):
            s["forge"]["tag"] = forge_tags[i] or s["forge"].get("tag")
md, overall, code = trap(lambda: render(sess, target))
if json_out:
    print(json.dumps({"tool": "xbox-closure-report", "verdict": overall,
                      "code_retour": code,
                      "params": {"target_pct_ge3": target, "match_pct": 10,
                                 "candidat": "B", "reference": "A",
                                 "forge": forge_mode,
                                 "forge_tags": forge_tags},
                      "sessions": sess, "markdown": md},
                     ensure_ascii=False, indent=2))
else:
    print(md)
sys.exit(code)
PY
exit $?
