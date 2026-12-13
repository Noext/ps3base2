#!/usr/bin/env python3
"""Gate objectif strict, par image, depuis frames.bin (GFRM1).

Usage :
  xbox-objective-gate.py DIR [--report] [--json]
  xbox-objective-gate.py DIR1 DIR2 [--two-sessions] [--report] [--json]

DIR est une manche mesurée (frames.bin GFRM1 + ps3base.log/nav.log) ou un
chemin frames.bin. Aucun repli : sans frames.bin exploitable, FAIL.

Fenêtres (ancrées sur la dernière injection `vpad file:` du log) :
  marche   : ly- → [t+at+5,0 ; t+at+for]  (+5,2→+62,2 s au standard)
  conduite : r2  → [t+at+5,2 ; t+at+for]  si une injection r2 est détectée
             (DRIVE-PROTOCOL : r2@1.20 → +6,40..+63,20)

PASS (strict) : ≥300 images par fenêtre mesurée ET toute image < 33,4 ms
(une image à ≥33,4 ms fait échouer ; ≥50 ms comptée à part). Sinon FAIL
avec comptes exacts (>33,4, ≥33,4, ≥50, >50, max, p99.9) et index des
images fautives (index fenêtre + index absolu dans frames.bin).

--two-sessions : PASS seulement si les deux sessions passent et si la
dérive p99 entre elles ≤ 10 % (par fenêtre commune aux deux sessions).

Avertissements (ne bloquent pas le PASS objectif) : frametimeline non
armée (ni « sessionframes armed » ni frametimeline.csv exploitable),
conduite non détectée, draws/flip divergent > 12 % (entre sessions, ou
marche vs conduite d'une même manche).

--report : tableau par session/fenêtre (images, %≤33,4, ≥50, p99, p99.9,
max) pour la déclaration finale. Exit : 0 = PASS, 1 = FAIL, 2 = usage.
Stdlib uniquement. Lecture seule.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
import struct
import sys

NA = "n/a"
LIMITE_MS = 33.4           # seuil objectif strict : PASS ssi toute image < 33,4
SEUIL_50_MS = 50.0
MIN_IMAGES = 300           # fenêtre incomplète en dessous
WALK_GUARD_S = 5.0         # ly- : +at+5,0 (standard at=0,20 → +5,2)
DRIVE_GUARD_S = 5.2        # r2 : +at+5,2 (DRIVE-PROTOCOL)
DRAWS_FLIP_DIVERGENCE_PCT = 12.0
P99_DERIVE_MAX_PCT = 10.0
LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")
GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")   # t, gap, draw, ..., draws@13, ... (80 o)
GVBS_REC = struct.Struct("<4q3q2Q2I")  # appariement éventuel (80 o)
REC_SIZE = 80

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_VPAD = re.compile(
    r"vpad file:\s*(\S+)\s+at\s+([0-9]+(?:\.[0-9]+)?)s\s+for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_ARMED = re.compile(r"sessionframes armed")


def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def quantile(sorted_vals, q):
    """Interpolation linéaire sur le rang q*(n-1) (convention des outils)."""
    if not sorted_vals:
        return None
    if len(sorted_vals) == 1:
        return sorted_vals[0]
    pos = q * (len(sorted_vals) - 1)
    lo = int(pos)
    hi = min(lo + 1, len(sorted_vals) - 1)
    frac = pos - lo
    return sorted_vals[lo] * (1.0 - frac) + sorted_vals[hi] * frac


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


def drift_pct(a, b):
    """|a−b| en % de la moyenne des deux ; None si inconnu, 0 si a+b==0."""
    if a is None or b is None:
        return None
    if a + b == 0:
        return 0.0
    return round(100.0 * abs(a - b) / ((a + b) / 2.0), 4)


# ------------------------------------------------------------------- sources

def parse_frames_bin(path):
    """GFRM1 (+GVBS1 apparié cohérent) → records par image.

    Même logique d'appariement GVBS1 que xbox-spike-verdict.py. Retourne
    (records, info) ; records=None si en-tête absent/illisible, liste vide
    si tronqué. Chaque record : {abs_idx, t, gap, draws} — abs_idx = index
    parmi les enregistrements GFRM (avant exclusion des mauvais).
    """
    info = {"paired": False, "partial_bytes": 0, "bad": 0, "notes": []}
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except Exception as exc:
        info["notes"].append("frames.bin illisible (%s)" % exc)
        return None, info
    if len(data) < 8 or data[:8] != GFRM_MAGIC:
        info["notes"].append("frames.bin sans en-tête GFRM1 (lu %r)" % data[:8])
        return None, info
    body = data[8:]
    nblocks = len(body) // REC_SIZE
    info["partial_bytes"] = len(body) % REC_SIZE
    if info["partial_bytes"]:
        info["notes"].append("queue partielle de %d o ignorée" % info["partial_bytes"])
    if nblocks < 2:
        info["notes"].append("frames.bin tronqué (%d enregistrement(s))" % nblocks)
        return [], info
    blocks = [body[i * REC_SIZE:(i + 1) * REC_SIZE] for i in range(nblocks)]

    paired = False
    if nblocks >= 2:
        ok, cand = True, []
        for i in range(0, nblocks - 1, 2):
            v = GVBS_REC.unpack(blocks[i + 1])
            t_now, t_flip, nb_vb, vb_seq = v[0], v[3], v[7], v[8]
            if t_now <= 0 or (t_flip != -1 and t_flip < t_now) or nb_vb > 10000:
                ok = False
                break
            cand.append(vb_seq)
        if ok and cand and all(cand[i] <= cand[i + 1] for i in range(len(cand) - 1)):
            paired = True
    info["paired"] = paired
    info["notes"].append("frames.bin GFRM1%s" % ("+GVBS1" if paired else ""))
    g_blocks = blocks[0::2] if paired else blocks

    records, bad = [], 0
    for abs_idx, blk in enumerate(g_blocks):
        row = GFRM_REC.unpack(blk)
        t, gap, draws = float(row[0]), float(row[1]), int(row[13])
        if not (math.isfinite(t) and math.isfinite(gap)) or gap < 0:
            bad += 1
            continue
        records.append({"abs_idx": abs_idx, "t": t, "gap": gap, "draws": draws})
    info["bad"] = bad
    if bad:
        info["notes"].append("%d enregistrement(s) non finis/négatifs exclus" % bad)
    return records, info


def scan_log(path):
    """Injections vpad (t, nom, at, for) + preuve d'armement frametimeline."""
    s = {"vpads": [], "armed": False}
    if not path or not os.path.isfile(path):
        return s
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return s
    with fh:
        for line in fh:
            if RE_ARMED.search(line):
                s["armed"] = True
            m = RE_TS.match(line)
            if not m:
                continue
            mv = RE_VPAD.search(line)
            if mv:
                s["vpads"].append((float(m.group(1)), mv.group(1),
                                   float(mv.group(2)), float(mv.group(3))))
    return s


def frametimeline_csv_rows(path):
    """(lignes de données, header_seul) d'un frametimeline.csv ; (0, False) si absent."""
    if not os.path.isfile(path):
        return 0, False
    rows = 0
    try:
        with open(path, encoding="utf-8", errors="replace") as fh:
            for line in fh:
                if line.strip():
                    rows += 1
    except Exception:
        return 0, False
    return max(0, rows - 1), rows <= 1


def leg_window(injections, name, guard_s, label):
    """Fenêtre depuis la dernière injection `name` ; None si aucune."""
    cand = [v for v in injections if v[1] == name]
    if not cand:
        return None
    t_line, _name, at_s, for_s = cand[-1]
    return {"kind": label,
            "lo": round(t_line + at_s + guard_s, 6),
            "hi": round(t_line + at_s + for_s, 6),
            "source": "%s t=%.3f at=%.2fs for=%.2fs" % (name, t_line, at_s, for_s)}


def window_metrics(records, window):
    """Comptes exacts + fautives (gap ≥33,4) d'une fenêtre, dans l'ordre du fichier."""
    rows = [(r["abs_idx"], r["t"], r["gap"], r["draws"])
            for r in records if window["lo"] <= r["t"] <= window["hi"]]
    gaps = sorted(g for _a, _t, g, _d in rows)
    n = len(rows)
    faulty = [{"fenetre_index": widx, "abs_index": a, "t": rnd(t, 6),
               "gap_ms": rnd(g, 4)}
              for widx, (a, t, g, _d) in enumerate(rows) if g >= LIMITE_MS]
    n_le = sum(1 for g in gaps if g <= LIMITE_MS)
    return {
        "window": window, "n_images": n,
        "pct_le_33_4": rnd(100.0 * n_le / n, 4) if n else None,
        "n_gt_33_4": sum(1 for g in gaps if g > LIMITE_MS),
        "n_ge_33_4": sum(1 for g in gaps if g >= LIMITE_MS),
        "n_ge_50": sum(1 for g in gaps if g >= SEUIL_50_MS),
        "n_gt_50": sum(1 for g in gaps if g > SEUIL_50_MS),
        "max_ms": rnd(gaps[-1]) if gaps else None,
        "p99_ms": rnd(quantile(gaps, 0.99)) if gaps else None,
        "p99_9_ms": rnd(quantile(gaps, 0.999)) if gaps else None,
        "draws_per_flip": rnd(sum(d for _a, _t, _g, d in rows) / n, 4) if n else None,
        "faulty": faulty,
    }


# ------------------------------------------------------------------ session

def load_session(path):
    """Charge une manche et applique le gate objectif strict."""
    is_frames_file = os.path.isfile(path) and os.path.basename(path) == "frames.bin"
    legdir = os.path.dirname(os.path.abspath(path)) if is_frames_file \
        else os.path.abspath(path)
    label = os.path.basename(legdir) or "session"
    d = {"label": label, "path": legdir, "present": os.path.isdir(legdir),
         "frames_info": None, "frametimeline_armed": False,
         "windows": {}, "notes": [], "warnings": [], "fail_reasons": [],
         "pass": False, "records_n": 0}
    if not d["present"]:
        d["fail_reasons"].append("dossier de manche absent : %s" % path)
        return d

    injections, log_armed = [], False
    for name in LOG_CANDIDATES:
        s = scan_log(os.path.join(legdir, name))
        injections.extend(s["vpads"])
        log_armed = log_armed or s["armed"]
    seen, uniq = set(), []
    for v in sorted(injections):
        if v not in seen:
            seen.add(v)
            uniq.append(v)
    injections = uniq

    data_rows, header_only = frametimeline_csv_rows(
        os.path.join(legdir, "frametimeline.csv"))
    d["frametimeline_armed"] = bool(log_armed or data_rows >= 1)
    if header_only and not log_armed:
        d["warnings"].append(
            "frametimeline.csv sans ligne de données (sonde ouverte, aucun hook)")

    fpath = os.path.join(legdir, "frames.bin")
    records, finfo = None, None
    if os.path.isfile(fpath):
        records, finfo = parse_frames_bin(fpath)
        d["frames_info"] = {"paired": finfo["paired"],
                            "partial_bytes": finfo["partial_bytes"],
                            "bad": finfo["bad"], "notes": finfo["notes"]}
        d["notes"].extend(finfo["notes"])
    else:
        d["fail_reasons"].append("frames.bin absent : %s" % fpath)
    if records is None and os.path.isfile(fpath):
        d["fail_reasons"].append("frames.bin illisible/sans en-tête GFRM1")
        records = []
    if records is not None:
        d["records_n"] = len(records)
        if finfo and finfo["bad"]:
            d["fail_reasons"].append(
                "%d enregistrement(s) non finis exclus : images non mesurables"
                % finfo["bad"])

    wins = {"marche": leg_window(injections, "ly-", WALK_GUARD_S, "marche"),
            "conduite": leg_window(injections, "r2", DRIVE_GUARD_S, "conduite")}
    if wins["marche"] is None:
        d["fail_reasons"].append(
            "fenêtre marche indéterminée (aucune injection ly- exploitable)")
    if wins["conduite"] is None:
        d["warnings"].append(
            "fenêtre conduite non détectée (aucune injection r2) : gate marche seule")
    for kind in ("marche", "conduite"):
        w = wins[kind]
        if w is None or records is None:
            continue
        m = window_metrics(records, w)
        d["windows"][kind] = m
        if m["n_images"] < MIN_IMAGES:
            d["fail_reasons"].append(
                "fenêtre %s incomplète : %d images < %d"
                % (kind, m["n_images"], MIN_IMAGES))
        if m["n_ge_33_4"]:
            d["fail_reasons"].append(
                "%s : %d image(s) ≥33,4 ms (max %s ms, ≥50 ms : %d)"
                % (kind, m["n_ge_33_4"], fmt(m["max_ms"]), m["n_ge_50"]))

    if not d["frametimeline_armed"]:
        d["warnings"].append(
            "frametimeline non armée (ni « sessionframes armed » ni "
            "frametimeline.csv exploitable) : PASS sur frames.bin seul, "
            "sans recoupement frametimeline")
    # draws/flip marche vs conduite (même manche) : avertissement seul
    wm, wc = d["windows"].get("marche"), d["windows"].get("conduite")
    if wm and wc:
        dr = drift_pct(wm["draws_per_flip"], wc["draws_per_flip"])
        if dr is not None and dr > DRAWS_FLIP_DIVERGENCE_PCT:
            d["warnings"].append(
                "draws/flip divergent marche vs conduite de %.1f %% "
                "(%.1f vs %.1f, >12 %%) : avertissement, PASS objectif inchangé"
                % (dr, wm["draws_per_flip"] or 0, wc["draws_per_flip"] or 0))
    d["pass"] = not d["fail_reasons"]
    return d


def compatibility(s1, s2):
    """Dérive p99 entre deux sessions, par fenêtre commune. None si incalculable."""
    out = {}
    for kind in ("marche", "conduite"):
        m1, m2 = s1["windows"].get(kind), s2["windows"].get(kind)
        if m1 and m2:
            out[kind] = {"p99_a": m1["p99_ms"], "p99_b": m2["p99_ms"],
                         "drift_pct": drift_pct(m1["p99_ms"], m2["p99_ms"])}
    return out or None


def gate(sessions, two):
    """Verdict global + raisons/avertissements inter-sessions."""
    reasons, warnings = [], []
    verdict_pass = all(s["pass"] for s in sessions) and bool(sessions)
    comp = None
    if two and len(sessions) == 2:
        s1, s2 = sessions
        for s in (s1, s2):
            if not s["pass"]:
                reasons.append("%s : FAIL (%s)" % (s["label"], "; ".join(s["fail_reasons"])))
        comp = compatibility(s1, s2)
        if comp:
            for kind, c in comp.items():
                dr = c["drift_pct"]
                if dr is not None and dr > P99_DERIVE_MAX_PCT:
                    verdict_pass = False
                    reasons.append(
                        "dérive p99 %s > %.0f %% entre %s et %s : %.2f vs %.2f ms (%.1f %%)"
                        % (kind, P99_DERIVE_MAX_PCT, s1["label"], s2["label"],
                           c["p99_a"] or 0, c["p99_b"] or 0, dr))
                dpf1 = s1["windows"].get(kind, {}).get("draws_per_flip")
                dpf2 = s2["windows"].get(kind, {}).get("draws_per_flip")
                dd = drift_pct(dpf1, dpf2)
                if dd is not None and dd > DRAWS_FLIP_DIVERGENCE_PCT:
                    warnings.append(
                        "draws/flip divergent (%s) entre %s et %s de %.1f %% "
                        "(%.1f vs %.1f, >12 %%) : avertissement, PASS objectif inchangé"
                        % (kind, s1["label"], s2["label"], dd, dpf1 or 0, dpf2 or 0))
        has_drive = [bool(s["windows"].get("conduite")) for s in (s1, s2)]
        if has_drive[0] != has_drive[1]:
            warnings.append(
                "fenêtre conduite mesurée d'un seul côté (%s vs %s)"
                % (s1["label"] if has_drive[0] else s2["label"],
                   s2["label"] if has_drive[0] else s1["label"]))
    elif not verdict_pass:
        for s in sessions:
            if not s["pass"]:
                reasons.append("%s : FAIL (%s)" % (s["label"], "; ".join(s["fail_reasons"])))
    return verdict_pass, comp, reasons, warnings


# ------------------------------------------------------------------- rendu

def faulty_text(m, kind):
    f = m["faulty"]
    shown = f[:20]
    parts = ["#%d (abs %d, t=%.3f s, %s ms)"
             % (x["fenetre_index"], x["abs_index"], x["t"], fmt(x["gap_ms"]))
             for x in shown]
    extra = " … (+%d autres)" % (len(f) - len(shown)) if len(f) > len(shown) else ""
    return "images fautives (%s) : %s%s" % (kind, ", ".join(parts), extra)


def render_text(sessions, verdict_pass, comp, reasons, warnings, two):
    lines = ["xbox-objective-gate : %s" % ("PASS" if verdict_pass else "FAIL")]
    for s in sessions:
        lines.append("session %s (%s)" % (s["label"], s["path"]))
        if not s["present"]:
            lines.append("  ABSENTE")
            continue
        for kind in ("marche", "conduite"):
            m = s["windows"].get(kind)
            if m is None:
                continue
            w = m["window"]
            lines.append(
                "  %s [%s..%s] (%s) : %d images, %-33s %-24s max %s ms, p99 %s ms, p99.9 %s ms"
                % (kind, fmt(w["lo"]), fmt(w["hi"]), w["source"], m["n_images"],
                   ">33,4: %d ≥33,4: %d" % (m["n_gt_33_4"], m["n_ge_33_4"]),
                   "≥50: %d >50: %d" % (m["n_ge_50"], m["n_gt_50"]),
                   fmt(m["max_ms"]), fmt(m["p99_ms"]), fmt(m["p99_9_ms"])))
            if m["faulty"]:
                lines.append("    " + faulty_text(m, kind))
        lines.append("  verdict session %s : %s"
                     % (s["label"], "PASS" if s["pass"] else "FAIL"))
        for r in s["fail_reasons"]:
            lines.append("    FAIL : " + r)
        for wtext in s["warnings"]:
            lines.append("    avertissement : " + wtext)
        for note in s["notes"]:
            lines.append("    note : " + note)
    if two and comp:
        for kind, c in comp.items():
            lines.append(
                "dérive p99 (%s) : %s vs %s ms = %s %% (seuil %.0f %%)"
                % (kind, fmt(c["p99_a"]), fmt(c["p99_b"]), fmt(c["drift_pct"], 1),
                   P99_DERIVE_MAX_PCT))
    for wtext in warnings:
        lines.append("avertissement : " + wtext)
    for r in reasons:
        lines.append("FAIL : " + r)
    lines.append("verdict global : %s" % ("PASS" if verdict_pass else "FAIL"))
    return "\n".join(lines)


def render_report(sessions):
    lines = ["| Session | Fenêtre | Images | % ≤33,4 | fautives ≥33,4 | ≥50 ms | "
             "p99 (ms) | p99.9 (ms) | max (ms) |",
             "|---|---|---:|---:|---:|---:|---:|---:|---:|"]
    for s in sessions:
        for kind in ("marche", "conduite"):
            m = s["windows"].get(kind)
            if m is None:
                continue
            lines.append("| %s | %s | %d | %s | %d | %d | %s | %s | %s |"
                         % (s["label"], kind, m["n_images"], fmt(m["pct_le_33_4"]),
                            m["n_ge_33_4"], m["n_ge_50"], fmt(m["p99_ms"]),
                            fmt(m["p99_9_ms"]), fmt(m["max_ms"])))
    return "\n".join(lines)


def session_json(s):
    return {"label": s["label"], "path": s["path"], "present": s["present"],
            "pass": s["pass"], "fail_reasons": s["fail_reasons"],
            "warnings": s["warnings"], "notes": s["notes"],
            "frames_info": s["frames_info"], "records_n": s["records_n"],
            "frametimeline_armed": s["frametimeline_armed"],
            "windows": s["windows"]}


# --------------------------------------------------------------------- main

def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Gate objectif strict par image depuis frames.bin (GFRM1) : "
                    "PASS ssi toute image mesurée < 33,4 ms.")
    ap.add_argument("dirs", nargs="*", metavar="DIR",
                    help="une manche mesurée, ou deux avec --two-sessions")
    ap.add_argument("--two-sessions", action="store_true",
                    help="PASS seulement si les deux sessions passent et si "
                         "la dérive p99 entre elles ≤ 10 %")
    ap.add_argument("--report", action="store_true",
                    help="tableau par session (images, %≤33,4, ≥50, p99, p99.9, max)")
    ap.add_argument("--json", action="store_true", help="sortie JSON")
    args = ap.parse_args(argv)

    if not args.dirs or len(args.dirs) > 2:
        ap.error("il faut une ou deux manches : DIR [DIR2 --two-sessions]")
    two = args.two_sessions or len(args.dirs) == 2
    if args.two_sessions and len(args.dirs) != 2:
        ap.error("--two-sessions exige exactement deux manches")

    try:
        sessions = [load_session(p) for p in args.dirs]
        verdict_pass, comp, reasons, warnings = gate(sessions, two)
    except Exception as exc:  # tolérant : FAIL, jamais de traceback
        sessions = [{"label": NA, "path": NA, "present": False, "pass": False,
                     "fail_reasons": ["erreur interne: %s" % exc], "warnings": [],
                     "notes": [], "frames_info": None, "records_n": 0,
                     "frametimeline_armed": False, "windows": {}}]
        verdict_pass, comp, reasons, warnings = False, None, \
            ["erreur interne: %s" % exc], []
        two = len(args.dirs) == 2

    if args.json:
        payload = {"tool": "xbox-objective-gate",
                   "verdict": "PASS" if verdict_pass else "FAIL",
                   "pass": verdict_pass, "two_sessions": two,
                   "sessions": [session_json(s) for s in sessions],
                   "compatibility": comp, "fail_reasons": reasons,
                   "warnings": warnings,
                   "report": render_report(sessions).splitlines()}
        print(json.dumps(payload, indent=2, ensure_ascii=False))
    else:
        print(render_text(sessions, verdict_pass, comp, reasons, warnings, two))
        if args.report:
            print("")
            print(render_report(sessions))
    return 0 if verdict_pass else 1


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # filet ultime : FAIL, jamais de traceback
        print("xbox-objective-gate : FAIL (erreur interne: %s)" % exc)
        sys.exit(1)
