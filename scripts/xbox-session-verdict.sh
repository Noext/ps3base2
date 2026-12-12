#!/usr/bin/env bash
# xbox-session-verdict.sh — verdict A/B d'une session Xbox en <2 min (lecture seule).
#
# USAGE
#   scripts/xbox-session-verdict.sh SESSION [--ref DIR] [--cand DIR] [--tag TAG]
#       [--json [PATH]] [--markdown [PATH]] [--out-dir DIR]
# où SESSION contient A/ et B/ (ou ref/), chaque manche avec frametimeline.csv,
# frames.bin et ps3base.log (ceux présents sont utilisés ; voir Limites).
# Défauts : --ref SESSION/ref|SESSION/A, --cand SESSION/B ; --json/--markdown
# sans chemin_valeur écrivent verdict.json/verdict.md dans le dossier de sortie.
# Code retour : 0 si un verdict a été produit, 2 usage/outil absent.
#
# ÉTAPES (outils cherchés : $XV_TOOLS, ./tools, ../tools, worktree perf-final,
# /root/Dev/ps3/artifacts/perf-draws-tools, xbox-proof/scripts) :
#   a) frametimeline_report.py <dir>/frametimeline.csv --check --residual-max-ms 5
#      --json/--markdown par manche (résidu ≤5 ms, frames manquantes = refus) ;
#   b) frames_report.py <dir>/frames.bin --json/--markdown par manche
#      (histogramme ≤33,4 / 33,4–50 / ≥50 ms, draw p50/p99/max) ;
#   c) xbox_ab_crosscheck.py --paired REF/log CAND/log --match-draws $XV_MATCH_DRAWS
#      (défaut 10 % ; sous-fenêtres 5 s appariées sur draws/flip, verdict et
#      seuils fps sur les paires retenues ; 0 paire = invalide bloquant) ;
#   d) croisements en Python embarqué : médianes flip_wait/overlap/
#      serialisation (CSV), SLOWCREATE/shader dumped comptés dans la fenêtre
#      de marche (dernière injection ly-, +at+5 s .. +at+for s), série
#      `pipelines N (created C)` (plate en fenêtre ?), DEVICE LOST.
#
# VERDICT
#   invalide : build-id identiques, résidu >5 ms, frames manquantes, --check KO,
#              CSV illisible, log absent d'un côté, fps indéterminable,
#              aucune paire appariée draws/flip ≤ XV_MATCH_DRAWS (défaut 10 %).
#   rejete   : DEVICE LOST/erreurs en fenêtre, fps dégradé (≤-2 %), régression
#              3 vb (>+10 pts), shader_dumped/SLOWCREATE en marche,
#              pipelines(created) non plat en marche, aucun progrès ≥50 ms.
#   adopte   : 0 image ≥50 ms (candidat), 100 % ≤33,4 ms (objectif), draw
#              p99 <27 ms, fps non dégradé.
#   partiel  : ≥50 ms supprimés par rapport à la référence mais histogramme
#              insuffisant (ge50>0, ou <100 % ≤33,4, ou draw p99 ≥27 ms).
#
# LIMITES : sans frametimeline.csv, pas de résidu vérifié ni de médianes
#   flip_wait/overlap/serialisation ; l'histogramme vient alors de frames.bin
#   seul. Sans frames.bin non plus, adopte est impossible (histogramme absent).
set -u

usage() {
    awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"
}

SESSION="" REF="" CAND="" TAG="" OUTDIR="" TOOLS_DIR="" JSON_OUT="" MD_OUT=""
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --ref) [ $# -ge 2 ] || { echo "--ref requiert un dossier" >&2; exit 2; }; REF="$2"; shift 2 ;;
        --cand) [ $# -ge 2 ] || { echo "--cand requiert un dossier" >&2; exit 2; }; CAND="$2"; shift 2 ;;
        --tag) [ $# -ge 2 ] || { echo "--tag requiert une valeur" >&2; exit 2; }; TAG="$2"; shift 2 ;;
        --out-dir) [ $# -ge 2 ] || { echo "--out-dir requiert un dossier" >&2; exit 2; }; OUTDIR="$2"; shift 2 ;;
        --tools) [ $# -ge 2 ] || { echo "--tools requiert un dossier" >&2; exit 2; }; TOOLS_DIR="$2"; shift 2 ;;
        --json)
            if [ $# -ge 2 ] && [ "${2#-}" = "$2" ]; then JSON_OUT="$2"; shift 2; else JSON_OUT="DEFAULT"; shift; fi ;;
        --markdown|--md)
            if [ $# -ge 2 ] && [ "${2#-}" = "$2" ]; then MD_OUT="$2"; shift 2; else MD_OUT="DEFAULT"; shift; fi ;;
        --) shift; [ $# -ge 1 ] && [ -z "$SESSION" ] && SESSION="$1" && shift ;;
        -*) echo "option inconnue : $1 (voir --help)" >&2; exit 2 ;;
        *) [ -z "$SESSION" ] && SESSION="$1" || { echo "session en double : $1" >&2; exit 2; }; shift ;;
    esac
done
[ -n "$SESSION" ] || { usage >&2; exit 2; }
[ -d "$SESSION" ] || { echo "session introuvable : $SESSION" >&2; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 requis" >&2; exit 2; }

# --- résolution ref/cand ------------------------------------------------------
if [ -z "$REF" ]; then
    for cand_dir in "$SESSION/ref" "$SESSION/A" "$SESSION"; do
        if [ -d "$cand_dir" ]; then REF="$cand_dir"; break; fi
    done
fi
if [ -z "$CAND" ]; then
    if [ -d "$SESSION/B" ]; then CAND="$SESSION/B";
    elif [ -d "$SESSION/cand" ]; then CAND="$SESSION/cand";
    else CAND="$SESSION"; fi
fi
[ -n "$TAG" ] || TAG="$(basename "$SESSION")"
[ -n "$OUTDIR" ] || OUTDIR="$(mktemp -d /tmp/opencode/xv-verdict-XXXXXX)" || OUTDIR="/tmp/opencode/xv-verdict-$$"
mkdir -p "$OUTDIR" || { echo "dossier de sortie illisible/incréable : $OUTDIR" >&2; exit 2; }
[ "$JSON_OUT" = "DEFAULT" ] && JSON_OUT="$OUTDIR/verdict.json"
[ "$MD_OUT" = "DEFAULT" ] && MD_OUT="$OUTDIR/verdict.md"
[ -z "$JSON_OUT" ] && JSON_OUT="$OUTDIR/verdict.json"
[ -z "$MD_OUT" ] && MD_OUT="$OUTDIR/verdict.md"

# --- découverte des outils ------------------------------------------------------
SCRIPT_DIR="$(cd "$(dirname "$0")" 2>/dev/null && pwd || pwd)"
find_tool() { # $1=nom de fichier -> chemin ou vide
    local name="$1" d
    for d in ${TOOLS_DIR:+"$TOOLS_DIR"} ${XV_TOOLS:+"$XV_TOOLS"} \
             "$PWD/tools" "$SCRIPT_DIR/../tools" "$SCRIPT_DIR/tools" \
             "$PWD/../tools" \
             "/root/Dev/ps3/moteur/ps3base2/.agents/worktrees/perf-final/tools" \
             "/root/Dev/ps3/artifacts/perf-draws-tools" \
             "/root/Dev/ps3/xbox-proof/scripts"; do
        [ -n "$d" ] && [ -f "$d/$name" ] && { printf '%s' "$d/$name"; return 0; }
    done
    return 1
}
FT_TOOL="$(find_tool frametimeline_report.py || true)"
FR_TOOL="$(find_tool frames_report.py || true)"
CC_TOOL="$(find_tool xbox_ab_crosscheck.py || true)"
MISSING_TOOLS=""
[ -n "$FT_TOOL" ] || MISSING_TOOLS="$MISSING_TOOLS frametimeline_report.py"
[ -n "$FR_TOOL" ] || MISSING_TOOLS="$MISSING_TOOLS frames_report.py"
[ -n "$CC_TOOL" ] || MISSING_TOOLS="$MISSING_TOOLS xbox_ab_crosscheck.py"
if [ -n "$MISSING_TOOLS" ]; then
    echo "outil(s) introuvable(s) :$MISSING_TOOLS (poser --tools DIR ou XV_TOOLS)" >&2
    exit 2
fi
BOOT_N="${XV_BOOTSTRAP:-1000}"

# --- a/b) rapports par manche + c) crosscheck apparié ---------------------------
FT_RC_ref=2; FT_RC_cand=2; FR_RC_ref=2; FR_RC_cand=2
run_side() { # $1=label(ref|cand) $2=dossier $3=prefixe sortie
    local lab="$1" dir="$2" pfx="$OUTDIR/$3"
    if [ -s "$dir/frametimeline.csv" ]; then
        python3 "$FT_TOOL" "$dir/frametimeline.csv" --check --residual-max-ms 5 \
            --json "$pfx-frametimeline.json" --markdown "$pfx-frametimeline.md" \
            >"$pfx-frametimeline.stdout.md" 2>"$pfx-frametimeline.err"
        _rc=$?
        if [ "$lab" = ref ]; then FT_RC_ref="$_rc"; else FT_RC_cand="$_rc"; fi
    elif [ -e "$dir/frametimeline.csv" ]; then
        echo "frametimeline.csv vide dans $dir" >"$pfx-frametimeline.err"
        if [ "$lab" = ref ]; then FT_RC_ref=2; else FT_RC_cand=2; fi
    fi
    if [ -s "$dir/frames.bin" ]; then
        python3 "$FR_TOOL" "$dir/frames.bin" \
            --json "$pfx-frames.json" --markdown "$pfx-frames.md" \
            >"$pfx-frames.stdout.md" 2>"$pfx-frames.err"
        _rc=$?
        if [ "$lab" = ref ]; then FR_RC_ref="$_rc"; else FR_RC_cand="$_rc"; fi
    fi
}
run_side ref "$REF" ref
run_side cand "$CAND" cand

CC_RC=2
MATCH_DRAWS="${XV_MATCH_DRAWS:-10}"
if [ -s "$REF/ps3base.log" ] && [ -s "$CAND/ps3base.log" ]; then
    python3 "$CC_TOOL" --paired "$REF/ps3base.log" "$CAND/ps3base.log" \
        --bootstrap "$BOOT_N" --match-draws "$MATCH_DRAWS" \
        --out "$OUTDIR/crosscheck.json" --json \
        >"$OUTDIR/crosscheck.stdout.json" 2>"$OUTDIR/crosscheck.err"
    CC_RC=$?
fi

# --- d) croisements + verdict (Python embarqué, lecture seule) ------------------
python3 - "$REF" "$CAND" "$TAG" "$OUTDIR" "$JSON_OUT" "$MD_OUT" \
    "$FT_TOOL" "$FR_TOOL" "$CC_TOOL" "$FT_RC_ref" "$FT_RC_cand" \
    "$FR_RC_ref" "$FR_RC_cand" "$CC_RC" <<'PYEOF'
import json, os, re, sys

ref_dir, cand_dir, tag, outdir = sys.argv[1:5]
json_out, md_out = sys.argv[5], sys.argv[6]
ft_tool, fr_tool, cc_tool = sys.argv[7], sys.argv[8], sys.argv[9]
rc = {k: int(v) for k, v in zip(
    ("ft_ref", "ft_cand", "fr_ref", "fr_cand", "cc"),
    sys.argv[10:15])}
REASONS, WARNINGS = [], []
INVALID, REJECTED = [], []

def load_json(path):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except Exception:
        return None

def fmt(v, nd=2):
    return "n/a" if v is None else ("%%.%df" % nd) % float(v)

def med_of(report):
    """Médianes (ms) flip_wait / overlap / serialisation depuis frametimeline."""
    out = {"flip_wait_median_ms": None, "overlap_median_ms": None,
           "serialisation_median_ms": None}
    if not report:
        return out
    st = report.get("stats_ms") or {}
    for dst, src in (("flip_wait_median_ms", "flip_wait_ms"),
                     ("overlap_median_ms", "overlap_ms"),
                     ("serialisation_median_ms", "serialisation_ms")):
        s = st.get(src) or {}
        out[dst] = s.get("median")
    return out

def hist_from_frames(fr):
    if not fr:
        return None
    b = fr.get("buckets") or {}
    def c(k):
        return (b.get(k) or {}).get("count")
    def p(k):
        return (b.get(k) or {}).get("pct")
    lt0, lt1 = c("lt_16_7"), c("16_7_to_33_4")
    lt = (lt0 or 0) + (lt1 or 0) if lt0 is not None else c("le_33_4")
    ge50 = ((c("50_to_66_7") or 0) + (c("ge_66_7") or 0)
            if c("50_to_66_7") is not None else c("ge_50"))
    ltp = p("lt_33_4")
    if ltp is None and p("lt_16_7") is not None and p("16_7_to_33_4") is not None:
        ltp = round(p("lt_16_7") + p("16_7_to_33_4"), 2)
    gep = p("ge_50")
    if gep is None and p("50_to_66_7") is not None and p("ge_66_7") is not None:
        gep = round(p("50_to_66_7") + p("ge_66_7"), 2)
    return {"lt_16_7": {"count": lt0, "pct": p("lt_16_7")},
            "16_7_to_33_4": {"count": lt1, "pct": p("16_7_to_33_4")},
            "lt_33_4": {"count": lt, "pct": ltp},
            "33_4_to_50": {"count": c("33_4_to_50"), "pct": p("33_4_to_50")},
            "50_to_66_7": {"count": c("50_to_66_7"), "pct": p("50_to_66_7")},
            "ge_66_7": {"count": c("ge_66_7"), "pct": p("ge_66_7")},
            "ge_50": {"count": ge50, "pct": gep}}

def hist_from_ft(ft):
    if not ft:
        return None
    return ft.get("histogram_frame_gap_ms")

def draw_stats(fr):
    if not fr:
        return {"p50": None, "p99": None, "max": None, "n": 0}
    d = fr.get("draw_stats") or {}
    return {"p50": d.get("median"), "p99": d.get("p99"),
            "max": d.get("max"), "n": d.get("n", 0)}

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[\s*[0-9]+\s*\]")
RE_BUILD = re.compile(r"\bbuild:\s*id\s+(\S+)")
RE_LY = re.compile(r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_CREATED = re.compile(r"pipelines\s+\d+\s*\(created\s+(\d+)\)", re.I)

def t_of(line):
    m = RE_TS.match(line)
    return float(m.group(1)) if m else None

def scan_log(path):
    """Fenêtre de marche = dernière injection ly- (+at+5 .. +at+for)."""
    info = {"path": path, "build_id": None, "t_inj": None, "window": None,
            "slowcreate_shader_walk": 0, "slowcreate_pipeline_walk": 0,
            "shader_dumped_walk": 0, "device_lost_walk": 0, "device_lost_all": 0,
            "pipelines_walk_first": None, "pipelines_walk_last": None,
            "pipelines_walk_n": 0, "errors_walk": 0}
    if not path or not os.path.isfile(path):
        return info
    rows = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            rows.append((t_of(line), line))
    for t, line in rows:
        if info["build_id"] is None:
            m = RE_BUILD.search(line)
            if m:
                info["build_id"] = m.group(1)
        if "vpad file:" in line and "ly-" in line and t is not None:
            m = RE_LY.search(line)
            at, dur = (float(m.group(1)), float(m.group(2))) if m else (0.20, 62.00)
            info["t_inj"] = t
            info["window"] = [t + at + 5.0, t + at + dur]
    win = info["window"]
    def inwin(t):
        return bool(win) and t is not None and win[0] - 1e-9 <= t <= win[1] + 1e-9
    created = []
    for t, line in rows:
        low = line.lower()
        walk = inwin(t)
        if "device lost" in low:
            info["device_lost_all"] += 1
            if walk:
                info["device_lost_walk"] += 1
        if walk:
            if "slowcreate shader" in low or "slowcreate: shader" in low:
                info["slowcreate_shader_walk"] += 1
            if "slowcreate pipeline" in low or "slowcreate: pipeline" in low:
                info["slowcreate_pipeline_walk"] += 1
            if "shader dumped" in low:
                info["shader_dumped_walk"] += 1
            if ("segfault" in low or "segmentation fault" in low
                    or "sigsegv" in low or "sigabrt" in low):
                info["errors_walk"] += 1
        m = RE_CREATED.search(line)
        if m:
            created.append((t, int(m.group(1))))
    cwin = [(t, c) for t, c in created if inwin(t)]
    info["pipelines_walk_n"] = len(cwin)
    if cwin:
        info["pipelines_walk_first"] = cwin[0][1]
        info["pipelines_walk_last"] = cwin[-1][1]
    return info

def per_side(label, d):
    ft = load_json(os.path.join(outdir, "%s-frametimeline.json" % label))
    fr = load_json(os.path.join(outdir, "%s-frames.json" % label))
    has_csv = os.path.isfile(os.path.join(d, "frametimeline.csv")) \
        and os.path.getsize(os.path.join(d, "frametimeline.csv")) > 0
    coh = (ft or {}).get("coherence") or {}
    side = {
        "dir": d, "frametimeline_present": has_csv,
        "frametimeline_rc": rc["ft_%s" % label],
        "frames_present": os.path.isfile(os.path.join(d, "frames.bin")),
        "frames_rc": rc["fr_%s" % label],
        "log": scan_log(os.path.join(d, "ps3base.log")) if d else None,
        "medians": med_of(ft),
        "residual_ms_max_abs": None,
        "missing_frames_n": len(coh.get("missing_frames") or [])
        if coh else None,
        "coherence_ok": coh.get("ok") if coh else None,
        "coherence_errors": coh.get("errors") or [],
        "histogram": hist_from_ft(ft) or hist_from_frames(fr),
        "histogram_source": "frametimeline" if ft else
                            ("frames.bin" if fr else None),
        "draw": draw_stats(fr),
        "gap_stats": (fr or {}).get("gap_stats"),
        "slow_frames": (fr or {}).get("slow_frames") or [],
    }
    if ft and ft.get("residual_ms"):
        mx = ft["residual_ms"].get("max")
        mn = ft["residual_ms"].get("min")
        vals = [v for v in (mx, mn) if v is not None]
        side["residual_ms_max_abs"] = max((abs(v) for v in vals), default=None)
    return side

ref = per_side("ref", ref_dir)
cand = per_side("cand", cand_dir)
cc = load_json(os.path.join(outdir, "crosscheck.json")) or {}

# --- invalidité -----------------------------------------------------------------
for lab, s in (("ref", ref), ("cand", cand)):
    lg = s["log"] or {}
    if not lg.get("path") or not os.path.isfile(lg.get("path") or ""):
        INVALID.append("%s: ps3base.log absent (%s)"
                       % (lab, os.path.join(s["dir"], "ps3base.log")))
    if s["frametimeline_present"] and s["frametimeline_rc"] not in (0, 1, 2):
        INVALID.append("%s: frametimeline_report rc=%d" % (lab, s["frametimeline_rc"]))
    if s["frametimeline_present"] and s["coherence_ok"] is False:
        INVALID.append("%s: --check KO (residu >5 ms, frames manquantes ou incoherence?)"
                       % lab)
        for e in (s["coherence_errors"] or [])[:5]:
            INVALID.append("%s: %s" % (lab, e))
    if s["missing_frames_n"]:
        INVALID.append("%s: %d frame(s) manquante(s) dans frametimeline.csv"
                       % (lab, s["missing_frames_n"]))
    if s["residual_ms_max_abs"] is not None and s["residual_ms_max_abs"] > 5.0:
        INVALID.append("%s: |residual_ms| max %.3f > 5 ms"
                       % (lab, s["residual_ms_max_abs"]))
    if s["frametimeline_present"] and s["histogram"] is None:
        INVALID.append("%s: frametimeline.csv illisible (aucun rapport)" % lab)
    if not s["frametimeline_present"]:
        WARNINGS.append("%s: frametimeline.csv absent — residu/mediane flip_wait/"
                        "overlap/serialisation indisponibles" % lab)
bid_r = (ref["log"] or {}).get("build_id")
bid_c = (cand["log"] or {}).get("build_id")
if bid_r and bid_c and bid_r == bid_c:
    INVALID.append("build-id identiques (%s) — meme binaire des deux cotes" % bid_r)
elif not bid_r or not bid_c:
    WARNINGS.append("build-id absent d'un cote — A/B a confirmer manuellement")

fps_r = ((cc.get("a") or {}).get("fps") or {}).get("weighted")
fps_c = ((cc.get("b") or {}).get("fps") or {}).get("weighted")
fps_pct = ((cc.get("delta") or {}).get("fps_weighted_pct"))
_m = cc.get("match_draws") or {}
if _m.get("enabled"):
    fps_r, fps_c, fps_pct = _m.get("fps_a"), _m.get("fps_b"), _m.get("fps_pct")
if _m.get("enabled") and (_m.get("pairs_n") or 0) == 0:
    INVALID.append("aucune paire appariee draws/flip <= %s %% — invalide "
                   "(%s x %s sous-fenetres)"
                   % (_m.get("pct"), _m.get("a_chunks_n"), _m.get("chunk_s")))
pct3_r = ((cc.get("a") or {}).get("vblanks") or {}).get("pct_3vb")
pct3_c = ((cc.get("b") or {}).get("vblanks") or {}).get("pct_3vb")
if rc["cc"] not in (0,) and fps_r is None and fps_c is None:
    if os.path.isfile(os.path.join(ref_dir, "ps3base.log")):
        INVALID.append("crosscheck fps indisponible (rc=%d)" % rc["cc"])
if not INVALID and (fps_r is None or fps_c is None):
    INVALID.append("fps pondere indisponible d'un cote — verdict impossible")

def hist_counts(side):
    h = side["histogram"] or {}
    def val(k, field):
        return (h.get(k) or {}).get(field)
    return {"lt_c": val("lt_33_4", "count"), "lt_p": val("lt_33_4", "pct"),
            "mid_c": val("33_4_to_50", "count"), "mid_p": val("33_4_to_50", "pct"),
            "ge_c": val("ge_50", "count"), "ge_p": val("ge_50", "pct")}

hc, hr = hist_counts(cand), hist_counts(ref)
draw_p99 = cand["draw"]["p99"]

# --- rejet ----------------------------------------------------------------------
lg_c = cand["log"] or {}
if (lg_c.get("device_lost_walk") or 0) > 0 or (lg_c.get("device_lost_all") or 0) > 0:
    REJECTED.append("DEVICE LOST detecte (marche %d, total %d) — rejet"
                    % (lg_c.get("device_lost_walk", 0), lg_c.get("device_lost_all", 0)))
errs_walk = ((cc.get("b") or {}).get("errors") or {}).get("n") or 0
if errs_walk:
    REJECTED.append("%d erreur(s)/crash en fenetre de marche (crosscheck)" % errs_walk)
if (lg_c.get("errors_walk") or 0) > 0:
    REJECTED.append("%d segfault/crash(s) en fenetre de marche" % lg_c["errors_walk"])
if fps_pct is not None and fps_pct <= -2.0:
    REJECTED.append("fps degenere : %+.2f %% (seuil -2 %%)" % fps_pct)
if pct3_r is not None and pct3_c is not None and (pct3_c - pct3_r) > 10.0:
    REJECTED.append("regression 3 vb : %.1f %% -> %.1f %% (+%.1f pts)"
                    % (pct3_r, pct3_c, pct3_c - pct3_r))
if (lg_c.get("shader_dumped_walk") or 0) > 0:
    REJECTED.append("shader_dumped en marche = %d (!= 0)" % lg_c["shader_dumped_walk"])
if (lg_c.get("slowcreate_shader_walk") or 0) > 0 or (lg_c.get("slowcreate_pipeline_walk") or 0) > 0:
    REJECTED.append("SLOWCREATE en marche : shader=%d pipeline=%d (!= 0)"
                    % (lg_c.get("slowcreate_shader_walk", 0),
                       lg_c.get("slowcreate_pipeline_walk", 0)))
pf, pl = lg_c.get("pipelines_walk_first"), lg_c.get("pipelines_walk_last")
if pf is not None and pl is not None and pf != pl:
    REJECTED.append("pipelines(created) marche %s->%s non plat" % (pf, pl))

# --- verdict --------------------------------------------------------------------
ge_cand = hc["ge_c"] if hc["ge_c"] is not None else None
ge_ref = hr["ge_c"] if hr["ge_c"] is not None else None
lt_pct = hc["lt_p"]
# Image fautive candidate la plus lente (frames_report --threshold 33,4) :
# le verdict partiel doit la nommer, pas seulement compter les >=50 ms.
_cand_slow = cand.get("slow_frames") or []
_worst = max(_cand_slow, key=lambda f: f.get("gap") or 0) if _cand_slow else None
if _worst:
    WARNINGS.append("candidat: image la plus lente idx %s (t=%s s, gap %s ms, "
                    "seuil 33,4 ms franchi ; classe %s)"
                    % (_worst.get("idx"), fmt(_worst.get("t"), 2),
                       fmt(_worst.get("gap"), 2),
                       ">=50" if (_worst.get("gap") or 0) >= 50 else "33,4-50"))
if ge_cand is not None and ge_ref is not None and ge_cand >= ge_ref \
        and (ge_cand > 0 or (lt_pct is not None and lt_pct < 100.0)):
    pass  # pas de progres >=50 : evalue ci-dessous
suppressed = (ge_ref is not None and ge_cand is not None and ge_cand < ge_ref)

if INVALID:
    verdict = "invalide"
    REASONS = INVALID + REASONS
elif REJECTED:
    verdict = "rejete"
    REASONS = REJECTED + REASONS
elif (ge_cand == 0 and lt_pct is not None and lt_pct >= 100.0
        and draw_p99 is not None and draw_p99 < 27.0
        and fps_pct is not None and fps_pct > -2.0):
    verdict = "adopte"
    REASONS.append("0 image >=50 ms, %.1f %% <=33,4 ms, draw p99 %.2f ms <27 ms, "
                   "fps %+.2f %%" % (lt_pct, draw_p99, fps_pct))
elif suppressed:
    verdict = "partiel"
    _w = ("image fautive idx %s (t=%s s, gap %s ms >=50)"
          % (_worst.get("idx"), fmt(_worst.get("t"), 2), fmt(_worst.get("gap"), 2))
          if _worst and (_worst.get("gap") or 0) >= 50 else
          "aucune image >=50 ms nommee" if ge_cand == 0 else "image(s) >=50 ms non nommee(s)")
    REASONS.append("images >=50 ms supprimees (%s -> %s) mais histogramme "
                   "insuffisant (ge50=%s, <=33,4=%s %%, draw p99=%s ms) : %s"
                   % (ge_ref, ge_cand, ge_cand, fmt(lt_pct, 1),
                      fmt(draw_p99, 2) if draw_p99 is not None else "n/a", _w))
else:
    verdict = "rejete"
    REASONS.append("aucun progres >=50 ms (ref ge50=%s, cand ge50=%s)"
                   % (ge_ref, ge_cand))

out = {
    "tag": tag, "verdict": verdict, "reasons": REASONS, "warnings": WARNINGS,
    "ref_dir": ref_dir, "cand_dir": cand_dir,
    "ref": {"histogram": ref["histogram"], "histogram_source": ref["histogram_source"],
            "draw": ref["draw"], "medians": ref["medians"],
            "build_id": bid_r, "log": ref["log"]},
    "cand": {"histogram": cand["histogram"], "histogram_source": cand["histogram_source"],
             "draw": cand["draw"], "medians": cand["medians"],
             "build_id": bid_c, "log": cand["log"],
             "worst_frame": _worst},
    "crosscheck": {"fps_ref": fps_r, "fps_cand": fps_c, "fps_pct": fps_pct,
                   "pct_3vb_ref": pct3_r, "pct_3vb_cand": pct3_c,
                   "verdict_crosscheck": cc.get("verdict_crosscheck"),
                   "verdict_raw": cc.get("verdict_raw"),
                   "match_draws": {"enabled": bool(_m.get("enabled")),
                                    "pct": _m.get("pct"), "chunk_s": _m.get("chunk_s"),
                                    "pairs_n": _m.get("pairs_n"),
                                    "a_chunks_n": _m.get("a_chunks_n"),
                                    "b_chunks_n": _m.get("b_chunks_n"),
                                    "coverage_pct": _m.get("coverage_pct"),
                                    "fps_a": _m.get("fps_a"), "fps_b": _m.get("fps_b"),
                                    "fps_pct": _m.get("fps_pct"),
                                    "verdict_matched": _m.get("verdict_matched"),
                                    "pairs": _m.get("pairs")}},
    "tools": {"frametimeline_report": ft_tool, "frames_report": fr_tool,
              "xbox_ab_crosscheck": cc_tool},
    "rc": rc,
}
with open(json_out, "w", encoding="utf-8") as f:
    json.dump(out, f, indent=1, ensure_ascii=False)
    f.write("\n")

def _g(v):
    return "n/a" if v is None else str(v)

def hist_line(side):
    h = side["histogram"] or {}
    def g(k, fld):
        return _g((h.get(k) or {}).get(fld))
    return ("%s / %s / %s (<=33,4 / 33,4-50 / >=50 ms)"
            % (g("lt_33_4", "count"), g("33_4_to_50", "count"), g("ge_50", "count")))

lines = ["# Verdict %s : **%s**" % (tag, verdict), ""]
for r in REASONS:
    lines.append("- %s" % r)
lines += ["", "## Histogrammes (images)", "",
          "| manche | <=33,4 / 33,4-50 / >=50 ms | source |",
          "|---|---|---|",
          "| ref | %s | %s |" % (hist_line(ref), ref["histogram_source"] or "n/a"),
          "| cand | %s | %s |" % (hist_line(cand), cand["histogram_source"] or "n/a"),
          "", "Histogramme : %s" % ("absent (ni frametimeline.csv ni frames.bin exploitable)"
                                     if cand["histogram"] is None else "disponible"),
          "", "## Draw (frames.bin)", "",
          "| manche | p50 (ms) | p99 (ms) | max (ms) | n |",
          "|---|---:|---:|---:|---:|",
          "| ref | %s | %s | %s | %s |" % (fmt(ref["draw"]["p50"]), fmt(ref["draw"]["p99"]),
                                           fmt(ref["draw"]["max"]), ref["draw"]["n"]),
          "| cand | %s | %s | %s | %s |" % (fmt(cand["draw"]["p50"]), fmt(cand["draw"]["p99"]),
                                            fmt(cand["draw"]["max"]), cand["draw"]["n"]),
          "", "## Medianes frametimeline (ms)", "",
          "| manche | flip_wait | overlap | serialisation |",
          "|---|---:|---:|---:|",
          "| ref | %s | %s | %s |" % (fmt(ref["medians"]["flip_wait_median_ms"]),
                                       fmt(ref["medians"]["overlap_median_ms"]),
                                       fmt(ref["medians"]["serialisation_median_ms"])),
          "| cand | %s | %s | %s |" % (fmt(cand["medians"]["flip_wait_median_ms"]),
                                        fmt(cand["medians"]["overlap_median_ms"]),
                                        fmt(cand["medians"]["serialisation_median_ms"])),
          "", "## Crosscheck log (fps / vblanks)", "",
          "- fps ref=%s cand=%s delta=%s %% (apparié draws/flip <= %s %%, %s paires, "
          "couverture %s %% / %s %%)"
          % (fmt(fps_r, 3), fmt(fps_c, 3), fmt(fps_pct, 2),
             _m.get("pct") if _m.get("pct") is not None else "n/a",
             _m.get("pairs_n") if _m.get("pairs_n") is not None else "n/a",
             fmt((_m.get("coverage_pct") or {}).get("a"), 1),
             fmt((_m.get("coverage_pct") or {}).get("b"), 1)),
          "- %% 3 vb ref=%s cand=%s" % (fmt(pct3_r, 1), fmt(pct3_c, 1)),
          "- build-id ref=%s cand=%s" % (bid_r or "n/a", bid_c or "n/a"),
          "", "## Croisements log (fenetre de marche)", ""]
for lab, s in (("ref", ref), ("cand", cand)):
    lg = s["log"] or {}
    lines.append("- %s: SLOWCREATE sh=%s pipe=%s shader_dumped=%s DEVICE_LOST=%s "
                 "pipelines(created)=%s->%s (n=%s)"
                 % (lab, lg.get("slowcreate_shader_walk"), lg.get("slowcreate_pipeline_walk"),
                    lg.get("shader_dumped_walk"), lg.get("device_lost_walk"),
                    lg.get("pipelines_walk_first"), lg.get("pipelines_walk_last"),
                    lg.get("pipelines_walk_n")))
if WARNINGS:
    lines += ["", "## Avertissements", ""] + ["- %s" % w for w in WARNINGS]
lines.append("")
md_text = "\n".join(lines)
with open(md_out, "w", encoding="utf-8") as f:
    f.write(md_text)
print(md_text, end="" if md_text.endswith("\n") else "\n")
sys.exit(0)
PYEOF
XV_RC=$?
echo "verdict -> $JSON_OUT / $MD_OUT (intermediaires : $OUTDIR)" >&2
exit "$XV_RC"
