#!/usr/bin/env bash
# xbox-session-verdict.sh — verdict d'une session Xbox en UNE commande.
#
# Usage : xbox-session-verdict.sh SESSION [--json] [--reference-load N]
# Enchaîne DANS L'ORDRE, lecture seule, aucun run, aucune console :
#   (a) xbox-window-check.py --fix-suggest --json
#       Fenêtre non exploitable ? Dit, MAIS continue avec la fenêtre
#       maximale suggérée (commune A/B, borne = manche la plus courte).
#   (b) xbox-vb-dist.py --source gap --match-draws 10 --json
#   (c) xbox-load-adjusted.py --reference-load 1000 --json
#   (d) xbox-us-per-draw.py --json (avg / drawprof2 mirror — JAMAIS p50)
#       + taux post-init fenêtré recalculé ici (voir interdits).
#   (e) xbox-record-delta.py --json si des manches A et B existent.
# Sortie : UN bloc markdown concis (% ≥3 vb et % ≥4 vb bruts ET appariés,
# Δ coût µs/draw et ms/draw, avertissements fenêtre/charge/source estimée,
# verdict mécanisme gain/neutre/perte SÉPARÉ du verdict vb).
# --json : même contenu structuré. Exit 0 = fenêtre exploitable,
# 2 = fenêtre non exploitable (ou usage).
#
# Interdits explicites (garde-fous du rendu) :
#   - conclure sur p50 (médiane d'anneau de 64) : signalé quand présent,
#     JAMAIS utilisé — seul l'avg/drawprof2 mirror fenêtré compte ;
#   - conclure sur un cumul d'avg NON fenêtré (init contaminée : l'erreur
#     « mirror-lite neutre ») : taux = Δ(cumul×draws)/Δdraws post-init
#     (ancre = 1re ligne ≥ 50 000 draws par manche, poolé par bras) ;
#   - conclure sans dire la fenêtre et le n par bras : toujours affichés
#     en tête, avant tout chiffre.
# Copies durables : ps3base2/scripts/ + xbox-proof/scripts/ (même fichier).
set -uo pipefail
export LC_ALL=C

usage() {
    awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"
}

SESSION=""; JSON_OUT=0; REF_LOAD=1000
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --json) JSON_OUT=1 ;;
        --reference-load) REF_LOAD="${2:?--reference-load attend un nombre}"; shift ;;
        --reference-load=*) REF_LOAD="${1#--reference-load=}" ;;
        --*) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
        *) [ -z "$SESSION" ] && SESSION="$1" || { echo "une seule session attendue" >&2; exit 2; } ;;
    esac
    shift
done
[ -n "$SESSION" ] || { echo "session requise (voir --help)" >&2; exit 2; }
case "$REF_LOAD" in ''|*[!0-9.]*) echo "reference-load invalide: $REF_LOAD" >&2; exit 2 ;; esac
[ -d "$SESSION" ] || { echo "session introuvable: $SESSION" >&2; exit 2; }
SESSION=$(cd "$SESSION" && pwd)

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
pick() { # $1=nom -> chemin résolu (même dossier, ps3base2, moteur, xbox-proof)
    local f="$1" p
    for p in "$SCRIPT_DIR/$f" \
             "$SCRIPT_DIR/../ps3base2/scripts/$f" \
             "/root/Dev/ps3/moteur/scripts/$f" \
             "/root/Dev/ps3/moteur/ps3base2/scripts/$f" \
             "/root/Dev/ps3/xbox-proof/scripts/$f"; do
        [ -f "$p" ] && { printf '%s' "$p"; return 0; }
    done
    return 1
}
PY=$(command -v python3 || true)
TOOL_WIN=$(pick xbox-window-check.py || true)
TOOL_VB=$(pick xbox-vb-dist.py || true)
TOOL_LOAD=$(pick xbox-load-adjusted.py || true)
TOOL_US=$(pick xbox-us-per-draw.py || true)
TOOL_RD=$(pick xbox-record-delta.py || true)
[ -n "$PY" ] || { echo "python3 introuvable" >&2; exit 2; }

TMPD=$(mktemp -d "${TMPDIR:-/tmp/opencode}/xbox-session-verdict.XXXXXX" 2>/dev/null \
    || mktemp -d /tmp/xbox-session-verdict.XXXXXX) || { echo "mktemp impossible" >&2; exit 2; }
trap 'rm -rf "$TMPD"' EXIT

run_tool() { # $1=outil $2=json-sortie $3.. args ; rc conserve, jamais d'échec propagé
    local tool="$1" out="$2"; shift 2
    if [ -z "$tool" ]; then : > "$out"; return 127; fi
    timeout 600 "$PY" "$tool" "$@" > "$out" 2>"$out.log"
    return $?
}

legs_present() { # écho "A1 B1 ..." des manches présentes (ABBA sinon AB)
    local out="" x
    for x in A1 B1 B2 A2; do [ -d "$SESSION/$x" ] && out="$out $x"; done
    [ -n "$out" ] && { printf '%s' "${out# }"; return; }
    for x in A B; do [ -d "$SESSION/$x" ] && out="$out $x"; done
    printf '%s' "${out# }"
}

# (a) fenêtre
run_tool "$TOOL_WIN" "$TMPD/win.json" "$SESSION" --fix-suggest --json; RC_WIN=$?
# (b) vb gap apparié ±10 %
run_tool "$TOOL_VB" "$TMPD/vb.json" "$SESSION" --source gap --match-draws 10 --json; RC_VB=$?
# (c) charge ajustée @référence
run_tool "$TOOL_LOAD" "$TMPD/load.json" "$SESSION" --reference-load "$REF_LOAD" --json; RC_LOAD=$?
# (d) µs/draw (avg/drawprof2 mirror ; p50 refusé par l'outil source)
run_tool "$TOOL_US" "$TMPD/us.json" "$SESSION" --json; RC_US=$?
# (e) Δ draw record si bras A et B présents
LEGS=$(legs_present)
HAS_RD=0
case " $LEGS " in *" A "*|*" A1 "*|*" A2 "*) case " $LEGS " in *" B "*|*" B1 "*|*" B2 "*) HAS_RD=1 ;; esac ;; esac
if [ "$HAS_RD" = 1 ]; then
    run_tool "$TOOL_RD" "$TMPD/rd.json" "$SESSION" --json; RC_RD=$?
else
    : > "$TMPD/rd.json"; RC_RD=0
fi

# Rendu (markdown ou --json) + calcul µs/draw post-init fenêtré.
"$PY" - "$SESSION" "$TMPD" "$JSON_OUT" "$REF_LOAD" "$LEGS" "$HAS_RD" <<'PY'
import json, os, re, sys

session, tmpd = sys.argv[1], sys.argv[2]
json_out = sys.argv[3] == "1"
ref_load = float(sys.argv[4])
legs = sys.argv[5].split() if sys.argv[5] else []
has_rd = sys.argv[6] == "1"
NA = "n/a"
ANCHOR_DRAWS = 50000  # post-init : 1re ligne cumulée >= 50k draws (MIRROR-LITE-FINAL)

def load_json(name):
    try:
        d = json.load(open(os.path.join(tmpd, name), encoding="utf-8-sig"))
        return d if isinstance(d, dict) else {}
    except Exception:
        return {}

win, vb, load, us, rd = (load_json(n) for n in
                         ("win.json", "vb.json", "load.json", "us.json", "rd.json"))

def fr(v, nd=1):
    """float -> '26,0' (virgule fr) ; None -> n/a."""
    if v is None:
        return NA
    s = ("%.*f" % (nd, float(v))).replace(".", ",").replace("-", "−")
    return s

def sgn(v, nd=1):
    if v is None:
        return NA
    s = ("%+.*f" % (nd, float(v))).replace(".", ",").replace("-", "−")
    return s

def pct1(fr_obj):
    return NA if not fr_obj or fr_obj.get("pct") is None else "%s%% (%s/%s)" % (
        fr(fr_obj["pct"], 1), fr_obj.get("k"), fr_obj.get("n"))

def ci_txt(ci, nd=1):
    if not ci or len(ci) != 2 or ci[0] is None or ci[1] is None:
        return NA
    return "[%s ; %s]" % (fr(ci[0], nd), fr(ci[1], nd))

warnings = []

# ---------------------------------------------------------- (a) fenêtre
exploitable = bool(win.get("exploitable"))
win_legs = win.get("legs") or []
fix = win.get("fix_suggest") or {}
commune = fix.get("commune") or {}
fix_rel = commune.get("rel_s")
if not exploitable:
    warnings.append("fenêtre demandée non exploitable (%s) — fenêtre "
                    "maximale commune utilisée ci-dessous"
                    % (win.get("verdict") or "KO"))
    if fix_rel is not None:
        warnings.append("fenêtre max : [t_inj+5,20 ; t_inj+5,20+%s s] "
                        "(borne %s, manche la plus courte)"
                        % (fr(fix_rel, 2), commune.get("borne_par") or "?"))
if any((l.get("source") or "").startswith("log") for l in win_legs):
    warnings.append("source fenêtre = log `game clear` sur ≥1 manche "
                    "(comptages étiquetés, jamais mélangés à frames.bin)")

# ---------------------------------------------------------- (b) vb gap
bras_vb = vb.get("bras") or {}
app = vb.get("appariement_draws") or {}
comp_vb = vb.get("comparaison") or {}
srcs = {a: (p.get("source_id") if p else None) for a, p in bras_vb.items()}
if any((bras_vb.get(a) or {}).get("exact") is False for a in ("A", "B")) or \
   (srcs.get("A") == "gap" or srcs.get("B") == "gap"):
    warnings.append("source vb ESTIMÉE (`gap` = round(gap/16,6667 ms)) — "
                    "jamais présenté comme exact")
verdict_vb_brut = comp_vb.get("verdict") or vb.get("verdict") or "indéterminée"
verdict_vb_app = app.get("verdict")
verdict_vb = verdict_vb_app or verdict_vb_brut

def arm_vb(arm):
    d = ((bras_vb.get(arm) or {}).get("dist") or {})
    return {"ge3": d.get("ge3vb"), "ge4": d.get("ge4vb"), "n": d.get("n")}

def arm_app(arm):
    a = (app.get("arms") or {}).get(arm) or {}
    d = a.get("dist") or {}
    return {"ge3": d.get("ge3vb"), "ge4": d.get("ge4vb"), "n": d.get("n"),
            "kept": a.get("kept"), "total": a.get("total"),
            "coverage_pct": a.get("coverage_pct")}

vbA, vbB, apA, apB = arm_vb("A"), arm_vb("B"), arm_app("A"), arm_app("B")
nA, nB = vbA["n"] or 0, vbB["n"] or 0

# ---------------------------------------------------------- (c) charge
bras_ld = load.get("bras") or {}
comp_ld = load.get("comparaison") or {}
adj_ok = all((bras_ld.get(a) or {}).get("adj_ge3") is not None for a in ("A", "B")) \
    and bool(comp_ld.get("comparable"))
if not adj_ok:
    w = "charge ajustée@%s refusée (%s) — appariement ±10 %% fait foi" % (
        ("%g" % ref_load), comp_ld.get("raison") or (load.get("verdict") or "n/a"))
    warnings.append(w)

# ------------------------------------------------- (d) µs/draw post-init
RE_KV = re.compile(r"([A-Za-z_][A-Za-z0-9_]*)\s*[=:]\s*([0-9]+(?:\.[0-9]+)?)")
RE_DP2 = re.compile(r"before mirror\s+([0-9]+(?:\.[0-9]+)?)\s*us,\s*mirror\s+"
                    r"([0-9]+(?:\.[0-9]+)?)\s*us\s*\(per draw,\s*(\d+)\s*draws\)")
LOG_CANDIDATES = ("ps3base.log", "ps3base-session.log", "nav.log")

def leg_cumul_series(legdir):
    """[(draws, cumul)] mirrorlite avg sinon drawprof2 mirror, 1 log/leg."""
    best = []
    for name in LOG_CANDIDATES:
        p = os.path.join(legdir, name)
        if not os.path.isfile(p):
            continue
        ml, dp = [], []
        try:
            lines = open(p, encoding="utf-8", errors="replace").readlines()
        except Exception:
            continue
        for line in lines:
            if "mirrorlite:" in line:
                kv = dict(RE_KV.findall(line.split("mirrorlite:", 1)[1]))
                if "avg" in kv and "draws" in kv:
                    ml.append((int(float(kv["draws"])), float(kv["avg"])))
            elif "drawprof2" in line:
                m = RE_DP2.search(line)
                if m:
                    dp.append((int(m.group(3)), float(m.group(2))))
        cand = ml if len(ml) >= 2 else dp
        if len(cand) > len(best):
            best = cand
    seen, out = set(), []
    for n_draws, cumul in sorted(best):
        if n_draws in seen:
            continue
        seen.add(n_draws)
        out.append((n_draws, cumul))
    return out

def leg_rate(series):
    """Taux post-init Δ(cumul×draws)/Δdraws, ancre >= 50k draws. (rate, quantif)."""
    if len(series) < 2:
        return None, None
    anchor = next((r for r in series if r[0] >= ANCHOR_DRAWS), series[0])
    n0, c0 = anchor
    n1, c1 = series[-1]
    if n1 <= n0:
        return None, None
    rate = (c1 * n1 - c0 * n0) / float(n1 - n0)
    quant = 0.5 * (n0 + n1) / float(n1 - n0)  # cumuls entiers ±0,5 µs
    return rate, quant

rates = {"A": [], "B": []}   # [(leg, rate, quant, ddraws)]
p50_seen = False
for leg in legs:
    series = leg_cumul_series(os.path.join(session, leg))
    rate, quant = leg_rate(series)
    arm = "A" if leg.startswith("A") else "B"
    if rate is not None:
        ddraws = series[-1][0] - next(r[0] for r in series if r[0] >= ANCHOR_DRAWS)
        rates[arm].append((leg, rate, quant, ddraws))
    # Présence de p50 (info seule — jamais utilisé, jamais conclu dessus).
    for name in LOG_CANDIDATES:
        p = os.path.join(session, leg, name)
        if os.path.isfile(p):
            try:
                if "mirrorlite:" in open(p, encoding="utf-8", errors="replace").read():
                    p50_seen = True
            except Exception:
                pass
            break

def pool_rate(rows):
    if not rows:
        return None, None
    num = sum(r[1] * r[3] for r in rows)
    den = sum(r[3] for r in rows)
    quant = sum(r[2] * r[3] for r in rows) / den if den else None
    vals = [r[1] for r in rows]
    half_range = (max(vals) - min(vals)) / 2.0 if len(vals) > 1 else 0.0
    return (num / den if den else None), (half_range + (quant or 0.0))

rateA, uncA = pool_rate(rates["A"])
rateB, uncB = pool_rate(rates["B"])
delta_us = (rateB - rateA) if (rateA is not None and rateB is not None) else None
spread = ((uncA or 0.0) + (uncB or 0.0)) if delta_us is not None else None
if delta_us is None:
    verdict_meca = "indéterminé"
    warnings.append("µs/draw post-init n/a (séries avg/drawprof2 mirror "
                    "absentes ou <2 lignes/bras) — verdict mécanisme refusé")
elif abs(delta_us) > spread:
    verdict_meca = "gain" if delta_us < 0 else "perte"
else:
    verdict_meca = "neutre"
tool_prim = us.get("serie_primaire")
tool_delta = ((us.get("delta_par_serie") or {}).get(tool_prim or "") or {}).get("delta_us")
tool_ic = ((us.get("delta_par_serie") or {}).get(tool_prim or "") or {}).get("ic95")
if p50_seen:
    warnings.append("p50 présent dans les logs : JAMAIS utilisé (médiane "
                    "d'anneau de 64) — mécanisme lu sur avg/drawprof2 mirror fenêtré")

# ------------------------------------------------- (e) Δ draw ms/image
delta_ms = ci_ms = None
if has_rd and rd.get("deltas"):
    dd = (rd["deltas"] or {}).get("draw") or {}
    delta_ms, ci_ms = dd.get("delta_mean"), dd.get("ci95_mean")

# ------------------------------------------------------------- fenêtre txt
if exploitable:
    win_txt = "exploitable [t_inj+5,20 ; t_inj+25,20] (20 s demandées)"
elif fix_rel is not None:
    win_txt = ("non exploitable → max commune [t_inj+5,20 ; +%s s] "
               "(borne %s)" % (fr(fix_rel, 2), commune.get("borne_par") or "?"))
else:
    win_txt = "non exploitable, aucune fenêtre max suggérée"
legs_txt = ", ".join("%s n=%s/n_tardif=%s span=%s s %s" % (
    l.get("leg"), l.get("n"), l.get("n_tardif"), fr(l.get("span_s"), 2),
    "OK" if l.get("ok") else "KO") for l in win_legs) or NA

def delta_pts(a, b):
    if not a or not b or a.get("pct") is None or b.get("pct") is None:
        return None
    return b["pct"] - a["pct"]

band = app.get("bande") or [None, None]
lines = []
lines.append("## Verdict session — %s" % os.path.basename(session.rstrip("/")))
lines.append("- Fenêtre : **%s** ; n vb par bras : **A=%d, B=%d** "
             "(apparié A=%s, B=%s) — manches : %s"
             % (win_txt, nA, nB,
                apA["kept"] if apA["kept"] is not None else NA,
                apB["kept"] if apB["kept"] is not None else NA, legs_txt))
for w in warnings:
    lines.append("- ⚠ %s" % w)
lines.append("- ≥3 vb brut A %s → B %s (Δ %s pts) ; apparié ±%s %% [%s–%s] "
             "A %s → B %s (Δ %s pts, couverture A %s %%, B %s %%)"
             % (pct1(vbA["ge3"]), pct1(vbB["ge3"]), sgn(delta_pts(vbA["ge3"], vbB["ge3"]), 1),
                fr(app.get("pct"), 0), fr(band[0], 0), fr(band[1], 0),
                pct1(apA["ge3"]), pct1(apB["ge3"]),
                sgn(delta_pts(apA["ge3"], apB["ge3"]), 1),
                fr(apA["coverage_pct"], 1), fr(apB["coverage_pct"], 1)))
lines.append("- ≥4 vb brut A %s → B %s (Δ %s pts) ; apparié A %s → B %s (Δ %s pts)"
             % (pct1(vbA["ge4"]), pct1(vbB["ge4"]), sgn(delta_pts(vbA["ge4"], vbB["ge4"]), 1),
                pct1(apA["ge4"]), pct1(apB["ge4"]), sgn(delta_pts(apA["ge4"], apB["ge4"]), 1)))
if adj_ok:
    lines.append("- Charge ajustée@%g : ≥3 vb A %s%% → B %s%% ; ≥4 vb A %s%% → B %s%% "
                 "(charges tardives A %s, B %s draws/img)"
                 % (ref_load, fr((bras_ld["A"]).get("adj_ge3"), 1),
                    fr((bras_ld["B"]).get("adj_ge3"), 1),
                    fr((bras_ld["A"]).get("adj_ge4"), 1),
                    fr((bras_ld["B"]).get("adj_ge4"), 1),
                    fr((bras_ld["A"]).get("load_late"), 0),
                    fr((bras_ld["B"]).get("load_late"), 0)))
else:
    lines.append("- Charge ajustée@%g : refusée (voir ⚠) — seul l'appariement "
                 "±10 %% contrôle la composition" % ref_load)
lines.append("- Coût mécanisme : Δ µs/draw post-init (≥%d draws, avg/drawprof2 "
             "mirror fenêtré) = **%s µs/draw** (A %s → B %s%s) ; Δ draw "
             "(record-delta) = %s ms/img IC95 %s (xbox-us-per-draw tous "
             "incréments %s : %s µs, IC95 %s)"
             % (ANCHOR_DRAWS, sgn(delta_us, 1), fr(rateA, 2), fr(rateB, 2),
                (" ±%s" % fr(spread, 1)) if spread is not None else "",
                sgn(delta_ms, 2), ci_txt(ci_ms, 2),
                tool_prim or NA, sgn(tool_delta, 1), ci_txt(tool_ic, 1)))
lines.append("- **Verdict mécanisme : %s** (séparé) — **verdict vb : %s** "
             "(apparié ; brut : %s%s) ; fenêtre %s, exit %d"
             % (verdict_meca, verdict_vb, verdict_vb_brut,
                (" ; apparié : %s" % verdict_vb_app) if verdict_vb_app else "",
                "exploitable" if exploitable else "non exploitable",
                0 if exploitable else 2))
markdown = "\n".join(lines)

if json_out:
    payload = {
        "tool": "xbox-session-verdict", "session": session,
        "exploitable": exploitable,
        "window": {"verdict": win.get("verdict"), "legs": [
            {"leg": l.get("leg"), "n": l.get("n"), "n_tardif": l.get("n_tardif"),
             "span_s": l.get("span_s"), "ok": l.get("ok")} for l in win_legs],
            "fix_window_rel_s": fix_rel, "fix_borne_par": commune.get("borne_par"),
            "delta_span_pct": win.get("delta_span_pct"),
            "delta_n_pct": win.get("delta_n_pct")},
        "vb": {"source": srcs, "A": {"ge3": vbA["ge3"], "ge4": vbA["ge4"], "n": vbA["n"]},
               "B": {"ge3": vbB["ge3"], "ge4": vbB["ge4"], "n": vbB["n"]},
               "matched": {"A": apA, "B": apB, "bande": band,
                           "pct": app.get("pct"),
                           "couverture_min_pct": app.get("couverture_min_pct")},
               "verdict_brut": verdict_vb_brut, "verdict_apparie": verdict_vb_app},
        "load_adjusted": {"verdict": load.get("verdict"), "reference_load": ref_load,
                          "A": {k: (bras_ld.get("A") or {}).get(k) for k in
                                ("load_late", "adj_ge3", "adj_ge4", "adj_ge3_ic95", "adj_ge4_ic95")},
                          "B": {k: (bras_ld.get("B") or {}).get(k) for k in
                                ("load_late", "adj_ge3", "adj_ge4", "adj_ge3_ic95", "adj_ge4_ic95")},
                          "raison": comp_ld.get("raison")},
        "us_per_draw": {"post_init": {"anchor_draws": ANCHOR_DRAWS,
                                      "A": rateA, "B": rateB,
                                      "delta_us_per_draw": delta_us,
                                      "spread_us": spread,
                                      "legs": [{"leg": r[0], "rate": r[1]}
                                               for rows in rates.values() for r in rows]},
                        "tool_primary": {"serie": tool_prim,
                                         "delta_us": tool_delta, "ic95": tool_ic},
                        "p50": "jamais utilisé (refus explicite)"},
        "record_delta": ({"delta_ms_per_image": delta_ms, "ci95_ms": ci_ms}
                         if has_rd else None),
        "verdict_mecanisme": verdict_meca, "verdict_vb": verdict_vb,
        "warnings": warnings, "markdown": markdown}
    print(json.dumps(payload, ensure_ascii=False, indent=2))
else:
    print(markdown)
sys.exit(0 if exploitable else 2)
PY
RC=$?
exit $RC
