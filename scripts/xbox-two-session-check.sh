#!/usr/bin/env bash
# xbox-two-session-check.sh — preuve « 2 sessions de suite » (meme build, 100 % <=33,4 ms).
#
# USAGE
#   scripts/xbox-two-session-check.sh S1 S2 [--json [PATH]] [--markdown [PATH]]
#       [--out-dir DIR] [--top N] [--tol-pct P] [--threshold MS]
# S1 et S2 sont deux dossiers de session du MEME build candidat, chacun avec
# A/ et B/ (ou ref/ + cand/). Le candidat est B/ (repli cand/, sinon la racine) :
# il doit contenir frames.bin et ps3base.log ; vpad.txt/share-md5.txt y sont
# lus s'ils existent (repli racine/session.log, voir Limites). session.log est
# lu a la racine de chaque session.
# Sorties par defaut : two-session-check.json + two-session-check.md dans
# --out-dir (defaut : repertoire courant) ; le Markdown est aussi imprime.
# Code retour : 0 les deux sessions passent ; 1 echec (identite, DEVICE LOST,
#   restauration non prouvee, histogramme) ; 2 entrees invalides (dossier ou
#   artefact requis absent/illisible, usage, sortie inecrivable).
#
# CONTROLES
#   Identite S1 vs S2 : meme build-id candidat (premier « build: id X » du
#     ps3base.log candidat), meme md5 candidat si disponible des deux cotes
#     (share-md5.txt du candidat, repli ligne « manche B ... md5= » de
#     session.log), meme duree de fenetre a +-tol-pct pres (defaut 10 %,
#     ecart relatif a la moyenne), meme vpad (vpad.txt candidat, repli
#     « vpad.txt depose et relu = » de session.log).
#   Chaque session : aucun « DEVICE LOST » dans le ps3base.log candidat ;
#     restauration prouvee dans session.log (restore=ok, « partage final ...
#     prouvee », « fin manche ... (restauree et prouvee) », « restauree:
#     md5=... » ou « restauree et prouvee »).
#   Histogrammes frames.bin du candidat seul, agreges sur les deux sessions :
#     buckets <=33,4 / (33,4,50) / >=50 ms (convention tools/frames_report.py),
#     max frame (gap) et draw p99 (recouvrements reset_boundary exclus du draw,
#     comme frames_report.py). Fenetre = marche du log candidat : derniere
#     injection « vpad file: ly- at A for F » -> [t_inj+A+5, t_inj+A+F]
#     (convention xbox-session-verdict.sh) ; sans ly-, tout frames.bin est
#     utilise (avertissement). Exigence : 100 % <=33,4 ms ET 0 image >=50 ms
#     sur CHAQUE session (donc aussi sur l'agregat). Les images fautives
#     (gap > seuil) sont listees avec session, t, gap, draw, bucket et poste
#     dominant (plus gros de draw/gpu/fence/present >= gap/3, sinon « autre »).
#
# FORMAT frames.bin (verifie dans le code, pas de memoire) : magic GFRM1 +
# enregistrements '<d12f6I' de 80 o — runtime/src/gpu/rsx_renderer.cpp
# (struct rec de present(), frames_out) et tools/frames_report.py. Outil
# autonome : Python 3 seul, aucun outil externe requis.
#
# LIMITES : la fenetre ly- suppose une seule injection de marche par log
#   candidat (la derniere fait foi) ; un frames.bin ne couvrant pas la fenetre
#   est analyse en entier (avertissement) plutot que rejete. Les durees de
#   fenetre comparees sont celles de la fenetre de marche theorique (57 s pour
#   le protocole ly-@0.20:62), pas la couverture effective du fichier.
set -u

usage() {
    awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"
}

S1="" S2="" OUTDIR="" JSON_OUT="" MD_OUT="" TOP="50" TOL_PCT="10" THRESHOLD="33.4"
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --json)
            if [ $# -ge 2 ] && [ "${2#-}" = "$2" ]; then JSON_OUT="$2"; shift 2; else JSON_OUT="DEFAULT"; shift; fi ;;
        --markdown|--md)
            if [ $# -ge 2 ] && [ "${2#-}" = "$2" ]; then MD_OUT="$2"; shift 2; else MD_OUT="DEFAULT"; shift; fi ;;
        --out-dir) [ $# -ge 2 ] || { echo "--out-dir requiert un dossier" >&2; exit 2; }; OUTDIR="$2"; shift 2 ;;
        --top) [ $# -ge 2 ] || { echo "--top requiert un entier" >&2; exit 2; }; TOP="$2"; shift 2 ;;
        --tol-pct) [ $# -ge 2 ] || { echo "--tol-pct requiert un nombre" >&2; exit 2; }; TOL_PCT="$2"; shift 2 ;;
        --threshold) [ $# -ge 2 ] || { echo "--threshold requiert un nombre" >&2; exit 2; }; THRESHOLD="$2"; shift 2 ;;
        --) shift
            while [ $# -gt 0 ]; do
                if [ -z "$S1" ]; then S1="$1";
                elif [ -z "$S2" ]; then S2="$1";
                else echo "session en trop : $1" >&2; exit 2; fi
                shift
            done ;;
        -*) echo "option inconnue : $1 (voir --help)" >&2; exit 2 ;;
        *) if [ -z "$S1" ]; then S1="$1";
           elif [ -z "$S2" ]; then S2="$1";
           else echo "session en trop : $1" >&2; exit 2; fi
           shift ;;
    esac
done
[ -n "$S1" ] && [ -n "$S2" ] || { usage >&2; echo "deux dossiers de session requis (S1 S2)" >&2; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 requis" >&2; exit 2; }
[ -z "$OUTDIR" ] && OUTDIR="."
[ "$JSON_OUT" = "DEFAULT" ] && JSON_OUT="$OUTDIR/two-session-check.json"
[ "$MD_OUT" = "DEFAULT" ] && MD_OUT="$OUTDIR/two-session-check.md"
[ -z "$JSON_OUT" ] && JSON_OUT="$OUTDIR/two-session-check.json"
[ -z "$MD_OUT" ] && MD_OUT="$OUTDIR/two-session-check.md"

python3 - "$S1" "$S2" "$JSON_OUT" "$MD_OUT" "$TOP" "$TOL_PCT" "$THRESHOLD" <<'PYEOF'
import json, math, os, re, struct, sys
from datetime import datetime, timezone

s1_path, s2_path, json_out, md_out = sys.argv[1:5]
try:
    top_n = max(0, int(sys.argv[5])); tol_pct = float(sys.argv[6]); threshold = float(sys.argv[7])
except ValueError:
    print("parametres --top/--tol-pct/--threshold invalides", file=sys.stderr); sys.exit(2)
if not (math.isfinite(tol_pct) and tol_pct >= 0 and math.isfinite(threshold) and threshold > 0):
    print("parametres --top/--tol-pct/--threshold invalides", file=sys.stderr); sys.exit(2)

MAGIC = b"GFRM1\x00\x00\x00"
REC = struct.Struct("<d12f6I")  # 80 o : t, gap, draw, tex, vertices, indices, bind, record, copy, complete, present, fence, gpu, draws, skipped, uploads, upload_kb, pipelines, copies
HUGE_MS, HUGE_COUNT = 1e6, 2 ** 31
RE_TS = re.compile(r"^\S\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_BUILD = re.compile(r"\bbuild:\s*id\s+(\S+)")
RE_LY = re.compile(r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s", re.I)
RE_MD5_ANY = re.compile(r"\b([0-9a-fA-F]{32})\b")
RE_MD5_KV = re.compile(r"md5=([0-9a-fA-F]{32})")
RE_VPAD_LOG = re.compile(r"vpad\.txt\s+d[ée]pos[ée]\s+et\s+relu\s*=\s*(.+)$")
RESTORE_PATTERNS = [
    re.compile(r"restore=ok"),
    re.compile(r"partage final:.*prouv", re.I),
    re.compile(r"fin manche .*\(restaur[ée]e et prouv[ée]e\)"),
    re.compile(r"restaur[ée]e:\s*md5=[0-9a-fA-F]{32}"),
    re.compile(r"restaur[ée]e et prouv[ée]e"),
]
FAIL, INVALID, WARN = [], [], []

def read_lines(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return [ln.rstrip("\r\n") for ln in f]

def first_md5_in(text):
    m = RE_MD5_ANY.search(text or "")
    return m.group(1).lower() if m else None

def percentile(sorted_vals, p):
    if not sorted_vals: return None
    if len(sorted_vals) == 1: return sorted_vals[0]
    rank = p / 100.0 * (len(sorted_vals) - 1); lo = int(math.floor(rank))
    hi = min(lo + 1, len(sorted_vals) - 1); frac = rank - lo
    return sorted_vals[lo] + frac * (sorted_vals[hi] - sorted_vals[lo])

def stats_p99(vals):
    vals = sorted(vals)
    if not vals: return None
    return round(percentile(vals, 99), 4)

def dominant(rec):
    cands = [(rec[k], k) for k in ("draw", "gpu", "fence", "present")
             if not (rec["reset_boundary"] and (k == "draw" or rec[k] > HUGE_MS))]
    if not cands: return "autre"
    value, label = max(cands)
    return label if value >= rec["gap"] / 3.0 else "autre"

def bucket_of(gap):
    if gap <= threshold: return "le_33_4"
    if gap < 50.0: return "33_4_to_50"
    return "ge_50"

BUCKET_LABEL = {"le_33_4": "<=%.1f" % threshold if threshold == 33.4 else "<=%g" % threshold,
                "33_4_to_50": "%.1f–50" % threshold if threshold == 33.4 else "%g–50" % threshold,
                "ge_50": ">=50"}

def resolve_cand(session_dir):
    for sub in ("B", "cand"):
        p = os.path.join(session_dir, sub)
        if os.path.isdir(p): return p, sub
    return session_dir, "."

def find_file(cand_dir, session_dir, name):
    for base in (cand_dir, session_dir):
        p = os.path.join(base, name)
        if os.path.isfile(p): return p
    return None

def analyse_session(label, session_dir):
    info = {"label": label, "dir": os.path.abspath(session_dir), "cand_dir": None,
            "cand_sub": None, "build_id": None, "md5": None, "md5_source": None,
            "vpad": None, "vpad_source": None, "window": None, "window_source": None,
            "window_duration_s": None, "device_lost": None, "restore_proven": False,
            "restore_evidence": None, "frames_file": None, "n_records": 0,
            "n_used": 0, "partial_tail_bytes": 0, "reset_boundary_records": 0,
            "histogram": None, "max_gap": None, "max_gap_frame": None,
            "draw_p99_ms": None, "draw_p50_ms": None, "faulty": [],
            "_gaps": [], "_draws_clean": [], "errors": []}
    if not os.path.isdir(session_dir):
        INVALID.append("%s: dossier de session introuvable : %s" % (label, session_dir))
        info["errors"].append("dossier introuvable"); return info
    cand_dir, sub = resolve_cand(session_dir)
    info["cand_dir"] = os.path.abspath(cand_dir); info["cand_sub"] = sub
    if sub == ".":
        WARN.append("%s: aucun sous-dossier B/ ni cand/ — candidat = racine de la session" % label)
    elif not any(os.path.isdir(os.path.join(session_dir, s)) for s in ("A", "ref")):
        WARN.append("%s: pas de sous-dossier A/ ni ref/ (bras reference absent)" % label)

    # --- session.log : restauration prouvee (+ replis md5/vpad) ---
    slog = os.path.join(session_dir, "session.log"); slog_lines = []
    if os.path.isfile(slog):
        try: slog_lines = read_lines(slog)
        except OSError as e: INVALID.append("%s: session.log illisible : %s" % (label, e))
        for ln in slog_lines:
            if any(p.search(ln) for p in RESTORE_PATTERNS):
                info["restore_proven"] = True
                if info["restore_evidence"] is None: info["restore_evidence"] = ln.strip()[:200]
                break
        if not info["restore_proven"]:
            FAIL.append("%s: restauration non prouvee dans session.log" % label)
    else:
        INVALID.append("%s: session.log absent — restauration invérifiable" % label)

    # --- ps3base.log candidat : build-id, fenetre ly-, DEVICE LOST ---
    log_path = find_file(cand_dir, session_dir, "ps3base.log")
    win = None
    if log_path is None:
        INVALID.append("%s: ps3base.log candidat absent" % label)
    else:
        info["log_file"] = os.path.abspath(log_path)
        try:
            lines = read_lines(log_path)
        except OSError as e:
            INVALID.append("%s: ps3base.log illisible : %s" % (label, e)); lines = []
        lost = 0
        for ln in lines:
            if info["build_id"] is None:
                m = RE_BUILD.search(ln)
                if m: info["build_id"] = m.group(1).rstrip(",;")
            if "device lost" in ln.lower(): lost += 1
            if "vpad file:" in ln and "ly-" in ln.lower():
                tm = RE_TS.match(ln)
                if tm:
                    t_inj = float(tm.group(1)); m = RE_LY.search(ln)
                    at, dur = (float(m.group(1)), float(m.group(2))) if m else (0.20, 62.00)
                    win = [round(t_inj + at + 5.0, 4), round(t_inj + at + dur, 4)]
        info["device_lost"] = lost
        if lost:
            FAIL.append("%s: DEVICE LOST present (%d ligne(s) dans le log candidat)" % (label, lost))
        if info["build_id"] is None:
            INVALID.append("%s: build-id candidat absent du ps3base.log" % label)
        if win is not None:
            info["window"] = win; info["window_source"] = "ps3base.log: derniere injection ly- (+at+5 .. +at+for)"
            if not any("cross" in _l.lower() or "lx-" in _l.lower() for _l in lines):
                WARN.append("%s: phase conduite (cross/lx-) absente du log candidat — "
                            "seule la fenetre marche ly- est verifiee (objectif = marche 60 s + conduite 60 s)" % label)

    # --- vpad ---
    vpad_path = find_file(cand_dir, session_dir, "vpad.txt")
    if vpad_path is not None:
        try:
            txt = open(vpad_path, encoding="utf-8", errors="replace").read().strip()
            if txt: info["vpad"] = " ".join(txt.split()); info["vpad_source"] = os.path.abspath(vpad_path)
        except OSError as e:
            INVALID.append("%s: vpad.txt illisible : %s" % (label, e))
    if info["vpad"] is None and slog_lines:
        for ln in reversed(slog_lines):
            m = RE_VPAD_LOG.search(ln)
            if m: info["vpad"] = " ".join(m.group(1).split()); info["vpad_source"] = "session.log"; break
    if info["vpad"] is None:
        INVALID.append("%s: vpad candidat absent (vpad.txt ni session.log)" % label)

    # --- md5 candidat (si dispo) ---
    md5_path = find_file(cand_dir, session_dir, "share-md5.txt")
    if md5_path is not None:
        try:
            md5 = first_md5_in(open(md5_path, encoding="utf-8", errors="replace").read())
            if md5: info["md5"] = md5; info["md5_source"] = os.path.abspath(md5_path)
        except OSError: pass
    if info["md5"] is None and slog_lines:
        for ln in slog_lines:
            if "manche b" in ln.lower() or "b source=" in ln.lower():
                m = RE_MD5_KV.search(ln)
                if m: info["md5"] = m.group(1).lower(); info["md5_source"] = "session.log"; break

    # --- frames.bin candidat ---
    fb_path = find_file(cand_dir, session_dir, "frames.bin")
    records = []
    if fb_path is None:
        INVALID.append("%s: frames.bin candidat absent" % label)
    else:
        info["frames_file"] = os.path.abspath(fb_path)
        try:
            with open(fb_path, "rb") as f: data = f.read()
        except OSError as e:
            INVALID.append("%s: frames.bin illisible : %s" % (label, e)); data = b""
        if data:
            if len(data) < 8 or data[:8] != MAGIC:
                INVALID.append("%s: frames.bin sans magic GFRM1 (%s)" % (label, fb_path))
            else:
                body = data[8:]; info["partial_tail_bytes"] = len(body) % REC.size
                for idx, vals in enumerate(REC.iter_unpack(body[:len(body) - len(body) % REC.size])):
                    rec = {"idx": idx, "t": round(float(vals[0]), 4), "gap": round(float(vals[1]), 4),
                           "draw": round(float(vals[2]), 4), "tex": round(float(vals[3]), 4),
                           "present": round(float(vals[10]), 4), "fence": round(float(vals[11]), 4),
                           "gpu": round(float(vals[12]), 4), "draws": int(vals[13]),
                           "uploads": int(vals[15]), "pipelines": int(vals[17]), "copies": int(vals[18])}
                    rec["reset_boundary"] = (any(rec[k] > HUGE_MS for k in ("draw", "tex", "present", "fence", "gpu"))
                                             or any(rec[k] > HUGE_COUNT for k in ("uploads", "copies")))
                    rec["dominant"] = dominant(rec)
                    records.append(rec)
                info["n_records"] = len(records)
                if not records:
                    INVALID.append("%s: frames.bin sans aucun enregistrement" % label)
    info["reset_boundary_records"] = sum(1 for r in records if r["reset_boundary"])

    used = records; used_window = False
    if win is not None and records:
        in_win = [r for r in records if win[0] - 1e-9 <= r["t"] <= win[1] + 1e-9]
        if in_win:
            used = in_win; used_window = True
        else:
            WARN.append("%s: aucune image frames.bin dans la fenetre ly- — fichier entier analyse" % label)
    elif records and win is None:
        WARN.append("%s: aucune injection ly- dans le log candidat — fenetre = frames.bin entier" % label)
    info["n_used"] = len(used)
    if used_window:
        info["window_duration_s"] = round(win[1] - win[0], 4)
    elif used:
        info["window_duration_s"] = round(used[-1]["t"] - used[0]["t"], 4)
        info["window_source"] = (info["window_source"] or "frames.bin: t_last - t_first des images retenues")
    if win is not None and records:
        _cov = round(records[-1]["t"] - records[0]["t"], 4)
        _need = round(win[1] - win[0], 4)
        if _cov < 0.9 * _need:
            WARN.append("%s: couverture frames.bin %.2f s < fenetre ly- %.2f s (%.0f %%) — "
                        "images hors fichier non verifiees" % (label, _cov, _need, 100.0 * _cov / _need if _need else 0))
    if used and (info["window_duration_s"] is None or info["window_duration_s"] <= 0):
        INVALID.append("%s: duree de fenetre nulle/non mesurable" % label)
    if used:
        gaps = [r["gap"] for r in used]
        counts = {"le_33_4": 0, "33_4_to_50": 0, "ge_50": 0}
        for g in gaps: counts[bucket_of(g)] += 1
        n = len(gaps)
        info["histogram"] = {k: {"count": v, "pct": round(100.0 * v / n, 2) if n else 0.0} for k, v in counts.items()}
        info["histogram"]["total"] = n
        mx = max(used, key=lambda r: r["gap"])
        info["max_gap"] = mx["gap"]; info["max_gap_frame"] = {"idx": mx["idx"], "t": mx["t"]}
        clean_draws = [r["draw"] for r in used if not r["reset_boundary"]]
        info["draw_p99_ms"] = stats_p99(clean_draws)
        info["draw_p50_ms"] = (round(percentile(sorted(clean_draws), 50), 4) if clean_draws else None)
        info["_gaps"] = gaps; info["_draws_clean"] = clean_draws
        faulty = [r for r in used if r["gap"] > threshold]
        info["faulty"] = [{"session": label, "idx": r["idx"], "t": r["t"], "gap": r["gap"],
                           "draw": r["draw"], "class": bucket_of(r["gap"]),
                           "class_label": BUCKET_LABEL[bucket_of(r["gap"])], "dominant": r["dominant"],
                           "tex": r["tex"], "present": r["present"], "fence": r["fence"], "gpu": r["gpu"],
                           "draws": r["draws"], "uploads": r["uploads"], "pipelines": r["pipelines"],
                           "copies": r["copies"], "reset_boundary": r["reset_boundary"]} for r in faulty]
        if counts["33_4_to_50"] or counts["ge_50"]:
            FAIL.append("%s: histogramme KO — %d/%d images > %.1f ms (%d entre %.1f et 50, %d >=50)"
                        % (label, counts["33_4_to_50"] + counts["ge_50"], n, threshold,
                           counts["33_4_to_50"], threshold, counts["ge_50"]))
    return info

def public(info):
    return {k: v for k, v in info.items() if not k.startswith("_")}

def fmt(v, nd=2):
    return "n/a" if v is None else ("%%.%df" % nd) % float(v)

def main():
    s1 = analyse_session("S1", s1_path); s2 = analyse_session("S2", s2_path)
    if os.path.abspath(s1_path) == os.path.abspath(s2_path):
        INVALID.append("S1 et S2 designent le meme dossier — deux sessions distinctes requises")
    identity = {"build_id_match": None, "md5_match": None, "window_duration_match": None, "vpad_match": None,
                "build_id_s1": s1["build_id"], "build_id_s2": s2["build_id"],
                "md5_s1": s1["md5"], "md5_s2": s2["md5"],
                "window_duration_s1": s1["window_duration_s"], "window_duration_s2": s2["window_duration_s"],
                "window_duration_rel_diff_pct": None,
                "vpad_s1": s1["vpad"], "vpad_s2": s2["vpad"],
                "tol_pct": tol_pct}
    if s1["build_id"] is not None and s2["build_id"] is not None:
        identity["build_id_match"] = (s1["build_id"] == s2["build_id"])
        if not identity["build_id_match"]:
            FAIL.append("build-id candidat differents : S1=%s S2=%s" % (s1["build_id"], s2["build_id"]))
        elif s1["build_id"] == "unversioned":
            WARN.append("build-id candidat 'unversioned' des deux cotes — meme build non versionne, preuve faible")
    if s1["md5"] is not None and s2["md5"] is not None:
        identity["md5_match"] = (s1["md5"] == s2["md5"])
        if not identity["md5_match"]:
            FAIL.append("md5 candidat differents : S1=%s S2=%s" % (s1["md5"], s2["md5"]))
    else:
        WARN.append("md5 candidat absent d'un cote au moins — comparaison md5 non effectuee")
    d1, d2 = s1["window_duration_s"], s2["window_duration_s"]
    if d1 and d2:
        rel = abs(d1 - d2) / ((d1 + d2) / 2.0) * 100.0
        identity["window_duration_rel_diff_pct"] = round(rel, 3)
        identity["window_duration_match"] = (rel <= tol_pct)
        if not identity["window_duration_match"]:
            FAIL.append("durees de fenetre incompatibles (ecart %.2f %% > %.1f %%) : S1=%s s S2=%s s"
                        % (rel, tol_pct, d1, d2))
    if s1["vpad"] is not None and s2["vpad"] is not None:
        identity["vpad_match"] = (s1["vpad"] == s2["vpad"])
        if not identity["vpad_match"]:
            FAIL.append("vpad differents : S1=%r S2=%r" % (s1["vpad"], s2["vpad"]))

    pooled_gaps = s1["_gaps"] + s2["_gaps"]; pooled_draws = s1["_draws_clean"] + s2["_draws_clean"]
    counts = {"le_33_4": 0, "33_4_to_50": 0, "ge_50": 0}
    for g in pooled_gaps: counts[bucket_of(g)] += 1
    n_pool = len(pooled_gaps)
    aggregate = {"histogram": {k: {"count": v, "pct": round(100.0 * v / n_pool, 2) if n_pool else 0.0}
                                for k, v in counts.items()},
                 "total": n_pool,
                 "max_gap": (max(pooled_gaps) if pooled_gaps else None),
                 "draw_p99_ms": stats_p99(pooled_draws),
                 "draw_p50_ms": (round(percentile(sorted(pooled_draws), 50), 4) if pooled_draws else None)}
    aggregate["histogram"]["total"] = n_pool
    if n_pool and (counts["33_4_to_50"] or counts["ge_50"]):
        FAIL.append("agregat KO — %d/%d images > %.1f ms (%d entre %.1f et 50, %d >=50)"
                    % (counts["33_4_to_50"] + counts["ge_50"], n_pool, threshold,
                       counts["33_4_to_50"], threshold, counts["ge_50"]))
    faulty_all = sorted(s1["faulty"] + s2["faulty"], key=lambda r: (-r["gap"], r["session"], r["t"]))
    if INVALID: verdict, code = "invalide", 2
    elif FAIL: verdict, code = "echec", 1
    else: verdict, code = "valide", 0
    report = {"tool": "xbox-two-session-check.sh", "verdict": verdict, "exit_code": code,
              "generated_at": datetime.now(timezone.utc).isoformat(),
              "thresholds": {"slow_ms": threshold, "ge50_ms": 50.0, "window_tol_pct": tol_pct,
                             "bucket_definition": "<=%g / (%g,50) / >=50 ms" % (threshold, threshold),
                             "required": "100%% <=%g ms et 0 image >=50 ms sur chaque session" % threshold},
              "sessions": {"S1": public(s1), "S2": public(s2)}, "identity": identity,
              "aggregate": aggregate, "faulty_frames": faulty_all,
              "faulty_count": len(faulty_all),
              "reasons": FAIL, "invalid_reasons": INVALID, "warnings": WARN}

    L = []
    L.append("# Deux sessions de suite — verdict : **%s** (exit %d)" % (verdict.upper(), code))
    L.append("")
    L.append("- Seuil : 100 %% <= %.1f ms et 0 image >=50 ms sur chaque session ; agregat ci-dessous." % threshold)
    L.append("- Identite : build-id %s / md5 %s / fenetre %s / vpad %s"
             % ("OK" if identity["build_id_match"] else ("KO" if identity["build_id_match"] is False else "n/a"),
                "OK" if identity["md5_match"] else ("KO" if identity["md5_match"] is False else "n/a (absent)"),
                "OK" if identity["window_duration_match"] else ("KO" if identity["window_duration_match"] is False else "n/a"),
                "OK" if identity["vpad_match"] else ("KO" if identity["vpad_match"] is False else "n/a")))
    L.append("")
    L.append("## Sessions")
    L.append("")
    L.append("| session | candidat | build-id | fenetre (s) | images retenues | <=%.1f | %.1f–50 | >=50 | max gap | draw p99 | DEVICE LOST | restauration |" % (threshold, threshold))
    L.append("|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---|")
    for s in (s1, s2):
        h = s["histogram"] or {}
        def hc(k): return (h.get(k) or {}).get("count", "n/a")
        L.append("| %s | %s | %s | %s | %d/%d | %s | %s | %s | %s | %s | %s | %s |"
                 % (s["label"], s["cand_sub"] or "n/a", s["build_id"] or "n/a",
                    fmt(s["window_duration_s"], 2), s["n_used"], s["n_records"],
                    hc("le_33_4"), hc("33_4_to_50"), hc("ge_50"),
                    fmt(s["max_gap"], 2), fmt(s["draw_p99_ms"], 2),
                    fmt(s["device_lost"], 0) if s["device_lost"] is not None else "n/a",
                    "prouvee" if s["restore_proven"] else "NON prouvee"))
    L.append("| AGREGAT | B/cand des deux sessions | — | — | %d | %s | %s | %s | %s | %s | — | — |"
             % (n_pool, counts["le_33_4"], counts["33_4_to_50"], counts["ge_50"],
                fmt(aggregate["max_gap"], 2), fmt(aggregate["draw_p99_ms"], 2)))
    L.append("")
    L.append("- Durees de fenetre : S1=%s s, S2=%s s (ecart %s %%, tolerance %.1f %%) ; sources : %s / %s"
             % (fmt(d1, 3), fmt(d2, 3), fmt(identity["window_duration_rel_diff_pct"], 2), tol_pct,
                s1["window_source"] or "n/a", s2["window_source"] or "n/a"))
    L.append("- vpad : S1=%r (%s) ; S2=%r (%s)" % (s1["vpad"], s1["vpad_source"] or "absent", s2["vpad"], s2["vpad_source"] or "absent"))
    L.append("- md5 candidat : S1=%s (%s) ; S2=%s (%s)"
             % (s1["md5"] or "absent", s1["md5_source"] or "-", s2["md5"] or "absent", s2["md5_source"] or "-"))
    for s in (s1, s2):
        if s["restore_evidence"]:
            L.append("- %s restauration (%s) : `%s`" % (s["label"], "session.log", s["restore_evidence"]))
        if s["partial_tail_bytes"]:
            L.append("- %s : queue partielle frames.bin de %d o ignoree" % (s["label"], s["partial_tail_bytes"]))
        if s["reset_boundary_records"]:
            L.append("- %s : %d enregistrement(s) reset_boundary (draw exclus des stats draw)" % (s["label"], s["reset_boundary_records"]))
    L.append("")
    L.append("## Images fautives (> %.1f ms) : %d" % (threshold, len(faulty_all)))
    L.append("")
    if faulty_all:
        L.append("| session | idx | t (s) | gap | draw | classe | seuil franchi | dominant |")
        L.append("|---|---:|---:|---:|---:|---|---|---|")
        for r in faulty_all[:top_n]:
            L.append("| %s | %d | %.4f | %.2f | %.2f | %s | >%.1f ms%s | %s%s |"
                     % (r["session"], r["idx"], r["t"], r["gap"], r["draw"], r["class_label"],
                        threshold, " et >=50 ms" if r["gap"] >= 50.0 else "",
                        r["dominant"],
                        " (reset_boundary)" if r["reset_boundary"] else ""))
        if len(faulty_all) > top_n:
            L.append("")
            L.append("(%d images fautives au total, %d affichees triees par gap decroissant ; liste complete en JSON.)" % (len(faulty_all), top_n))
    else:
        L.append("Aucune image > %.1f ms dans les fenetres retenues." % threshold)
    if INVALID:
        L.append(""); L.append("## Entrees invalides (exit 2)"); L.append("")
        for x in INVALID: L.append("- %s" % x)
    if FAIL:
        L.append(""); L.append("## Raisons d'echec (exit 1)"); L.append("")
        for x in FAIL: L.append("- %s" % x)
    if WARN:
        L.append(""); L.append("## Avertissements"); L.append("")
        for x in WARN: L.append("- %s" % x)
    md = "\n".join(L) + "\n"
    try:
        parent = os.path.dirname(os.path.abspath(json_out)); os.makedirs(parent, exist_ok=True)
        with open(json_out, "w", encoding="utf-8") as f:
            json.dump(report, f, indent=1, ensure_ascii=False); f.write("\n")
    except OSError as e:
        print("sortie JSON inecrivable : %s" % e, file=sys.stderr); print(md, end=""); return 2
    try:
        parent = os.path.dirname(os.path.abspath(md_out)); os.makedirs(parent, exist_ok=True)
        with open(md_out, "w", encoding="utf-8") as f: f.write(md)
    except OSError as e:
        print("sortie Markdown inecrivable : %s" % e, file=sys.stderr); print(md, end=""); return 2
    print(md, end="")
    return code

try:
    sys.exit(main())
except Exception as e:
    print("xbox-two-session-check: erreur inattendue : %s" % e, file=sys.stderr)
    sys.exit(2)
PYEOF
