#!/usr/bin/env python3
"""Simulation drawsaving sur données réelles (frames.bin GFRM1).

Pour un gain k ms/image, recalcule gap-k et compte : images <=33,4 ms,
images >=50 ms, max, p99.9, pour k = 0..10 ms par pas de 0,5.
Variante proportionnelle : gain_i = k * draws_i / draws_ref, où
draws_ref = draws/image médian de la fenêtre (donc k = gain à draws
médians, comparable à la variante uniforme).

Usage :
  xbox-drawsaving-sim.py DIR [--json] [--md]
  xbox-drawsaving-sim.py frames.bin [--json] [--md]
  xbox-drawsaving-sim.py DIR1 DIR2 [--json] [--md]

DIR = manche mesurée (frames.bin GFRM1 + log avec injection ly-).
Fenêtre : même convention que xbox-objective-gate.py (marche ly-,
+at+5,0..+at+for) ; sans ly-, repli [t_min, t_max] de la manche annoté.

k requis (interpolation linéaire entre pas) : (a) 0 image >=50 ms,
(b) 100 % <=33,4 ms, (c) p99.9 < 50 ms. Si k > 10 ms, valeur exacte
(max-50, max-33,4, p99.9-50) donnée à part. Stdlib uniquement.
Lecture seule.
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
LIMITE_MS = 33.4
SEUIL_50_MS = 50.0
K_MAX = 10.0
K_STEP = 0.5
LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")
GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")   # t, gap, draw, ..., draws@13, ... (80 o)
GVBS_REC = struct.Struct("<4q3q2Q2I")  # appariement éventuel (80 o)
REC_SIZE = 80

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_VPAD = re.compile(
    r"vpad file:\s*(\S+)\s+at\s+([0-9]+(?:\.[0-9]+)?)s\s+for\s+([0-9]+(?:\.[0-9]+)?)s")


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


# ------------------------------------------------------------------- sources

def parse_frames_bin(path):
    """GFRM1 (+GVBS1 apparié cohérent) → (gaps, draws, draws_ms, t, info).

    Même logique d'appariement GVBS1 que xbox-objective-gate.py.
    records=None si en-tête absent/illisible ; listes vides si tronqué.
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
        return ([], [], [], []), info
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

    ts, gaps, draws_ms, draws, bad = [], [], [], [], 0
    for blk in g_blocks:
        row = GFRM_REC.unpack(blk)
        t, gap, draw_ms, dr = float(row[0]), float(row[1]), float(row[2]), int(row[13])
        if not (math.isfinite(t) and math.isfinite(gap) and math.isfinite(draw_ms)) \
                or gap < 0 or draw_ms < 0:
            bad += 1
            continue
        ts.append(t)
        gaps.append(gap)
        draws_ms.append(draw_ms)
        draws.append(dr)
    info["bad"] = bad
    if bad:
        info["notes"].append("%d enregistrement(s) non finis/négatifs exclus" % bad)
    return (ts, gaps, draws_ms, draws), info


def scan_ly_window(legdir):
    """Fenêtre marche ly- depuis les logs ; None si aucune injection ly-."""
    injections = []
    for name in LOG_CANDIDATES:
        path = os.path.join(legdir, name)
        if not os.path.isfile(path):
            continue
        try:
            fh = open(path, encoding="utf-8", errors="replace")
        except Exception:
            continue
        with fh:
            for line in fh:
                m = RE_TS.match(line)
                if not m:
                    continue
                mv = RE_VPAD.search(line)
                if mv:
                    injections.append((float(m.group(1)), mv.group(1),
                                       float(mv.group(2)), float(mv.group(3))))
    cand = [v for v in injections if v[1] == "ly-"]
    if not cand:
        return None, None
    t_line, _name, at_s, for_s = cand[-1]
    win = (round(t_line + at_s + 5.0, 6), round(t_line + at_s + for_s, 6))
    src = "ly- t=%.3f at=%.2fs for=%.2fs (+5,0 guard)" % (t_line, at_s, for_s)
    return win, src


def load_session(path):
    """Charge une manche, applique la fenêtre ly-, retourne le dict session."""
    is_frames_file = os.path.isfile(path) and os.path.basename(path) == "frames.bin"
    legdir = os.path.dirname(os.path.abspath(path)) if is_frames_file \
        else os.path.abspath(path)
    label = os.path.basename(legdir) or "session"
    d = {"label": label, "path": legdir, "present": os.path.isdir(legdir),
         "frames_info": None, "window": None, "window_source": None,
         "n_records": 0, "notes": []}
    if not d["present"]:
        d["notes"].append("dossier de manche absent : %s" % path)
        return d
    fpath = path if is_frames_file else os.path.join(legdir, "frames.bin")
    if not os.path.isfile(fpath):
        d["notes"].append("frames.bin absent : %s" % fpath)
        return d
    parsed, finfo = parse_frames_bin(fpath)
    d["frames_info"] = finfo
    d["notes"].extend(finfo["notes"])
    if parsed is None:
        return d
    ts, gaps, draws_ms, draws = parsed
    d["n_records"] = len(gaps)
    if not gaps:
        return d
    win, src = scan_ly_window(legdir)
    if win is None:
        win = (min(ts), max(ts))
        src = "repli : [t_min, t_max] de frames.bin (aucune injection ly-)"
    d["window"] = win
    d["window_source"] = src
    lo, hi = win
    sel = [(g, dm, dr) for t, g, dm, dr in zip(ts, gaps, draws_ms, draws)
           if lo <= t <= hi]
    d["gaps"] = [s[0] for s in sel]
    d["draws_ms"] = [s[1] for s in sel]
    d["draws"] = [s[2] for s in sel]
    return d


# ---------------------------------------------------------------- simulation

def stats_at(gaps_adj):
    """(n_le33, n_ge50, max, p99.9) sur la distribution ajustée."""
    s = sorted(gaps_adj)
    n = len(s)
    return {
        "n_le_33_4": sum(1 for g in s if g <= LIMITE_MS),
        "n_ge_50": sum(1 for g in s if g >= SEUIL_50_MS),
        "max_ms": rnd(s[-1]) if s else None,
        "p99_9_ms": rnd(quantile(s, 0.999)) if s else None,
        "pct_le_33_4": rnd(100.0 * sum(1 for g in s if g <= LIMITE_MS) / n, 2) if n else None,
    }


def interp_k(curve, ok_fn):
    """Plus petit k (interpolé linéairement entre pas) où ok_fn ligne vraie.

    curve : lignes (k, métriques). None si jamais atteint dans la grille.
    """
    prev = None
    for row in curve:
        if ok_fn(row):
            if prev is None:
                return row["k"]
            pk, ck = prev["k"], row["k"]
            pv, cv = prev["_v"], row["_v"]
            if cv == pv:
                return ck
            return round(pk + (ck - pk) * (0.0 - pv) / (cv - pv), 3)
        prev = row
    return None


def simulate(d):
    """Courbes uniforme + proportionnelle, k requis exacts, draws stats."""
    gaps, draws = d.get("gaps") or [], d.get("draws") or []
    n = len(gaps)
    srt = sorted(draws)
    draws_med = quantile(srt, 0.5) if srt else None
    draws_mean = (sum(draws) / n) if n else None
    ks = [round(i * K_STEP, 2) for i in range(int(K_MAX / K_STEP) + 1)]

    def curve(prop):
        rows = []
        for k in ks:
            if prop and draws_med:
                adj = [g - k * dr / draws_med for g, dr in zip(gaps, draws)]
            else:
                adj = [g - k for g in gaps]
            st = stats_at(adj)
            st["k"] = k
            rows.append(st)
        return rows

    uni = curve(False)
    pro = curve(True) if draws_med else []

    def tag(rows, key_a, key_b, key_c):
        for r in rows:
            r["_v"] = (0.0 if r["n_ge_50"] == 0 else float(r["n_ge_50"]))
        # (a) 0 image >= 50 ms
        ka = None
        prev = None
        for r in rows:
            if r["n_ge_50"] == 0:
                if prev is None:
                    ka = r["k"]
                elif prev["n_ge_50"] == r["n_ge_50"]:
                    ka = r["k"]
                else:
                    ka = round(prev["k"] + (r["k"] - prev["k"])
                               * prev["n_ge_50"] / (prev["n_ge_50"] - r["n_ge_50"]), 3)
                break
            prev = r
        # (b) 100 % <= 33,4 ms
        kb = None
        prev = None
        for r in rows:
            if r["pct_le_33_4"] >= 100.0:
                if prev is None:
                    kb = r["k"]
                else:
                    span = r["pct_le_33_4"] - prev["pct_le_33_4"]
                    if span == 0:
                        kb = r["k"]
                    else:
                        kb = round(prev["k"] + (r["k"] - prev["k"])
                                   * (100.0 - prev["pct_le_33_4"]) / span, 3)
                break
            prev = r
        # (c) p99.9 < 50
        kc = None
        prev = None
        for r in rows:
            if r["p99_9_ms"] is not None and r["p99_9_ms"] < SEUIL_50_MS:
                if prev is None:
                    kc = r["k"]
                else:
                    span = prev["p99_9_ms"] - r["p99_9_ms"]
                    if span == 0:
                        kc = r["k"]
                    else:
                        kc = round(prev["k"] + (r["k"] - prev["k"])
                                   * (prev["p99_9_ms"] - SEUIL_50_MS) / span, 3)
                break
            prev = r
        return {"a_zero_ge50_interp": ka, "b_all_le33_interp": kb,
                "c_p999_lt50_interp": kc}

    sg = sorted(gaps)
    exact = {
        "unif_a_zero_ge50": rnd(sg[-1] - SEUIL_50_MS) if sg else None,
        "unif_b_all_le33": rnd(sg[-1] - LIMITE_MS) if sg else None,
        "unif_c_p999_lt50": None,
        "prop_a_zero_ge50": None,
        "prop_b_all_le33": None,
        "prop_c_p999_lt50": None,
    }
    if sg:
        p999 = quantile(sg, 0.999)
        exact["unif_c_p999_lt50"] = rnd(p999 - SEUIL_50_MS)
    if draws_med:
        ex_a = ex_b = None
        for g, dr in zip(gaps, draws):
            if dr > 0:
                ka = (g - SEUIL_50_MS) * draws_med / dr
                kb = (g - LIMITE_MS) * draws_med / dr
                ex_a = ka if ex_a is None else max(ex_a, ka)
                ex_b = kb if ex_b is None else max(ex_b, kb)
        exact["prop_a_zero_ge50"] = rnd(ex_a)
        exact["prop_b_all_le33"] = rnd(ex_b)
        # p99.9 proportionnel : recherche dichotomique monotone
        def p999_prop(k):
            adj = sorted(g - k * dr / draws_med for g, dr in zip(gaps, draws))
            return quantile(adj, 0.999)
        if p999_prop(0.0) >= SEUIL_50_MS:
            lo_k, hi_k = 0.0, 1.0
            while p999_prop(hi_k) >= SEUIL_50_MS and hi_k < 100000.0:
                lo_k, hi_k = hi_k, hi_k * 2.0
            for _ in range(60):
                mid = 0.5 * (lo_k + hi_k)
                if p999_prop(mid) < SEUIL_50_MS:
                    hi_k = mid
                else:
                    lo_k = mid
            exact["prop_c_p999_lt50"] = rnd(hi_k, 3)
        else:
            exact["prop_c_p999_lt50"] = 0.0

    d["draws_med"] = rnd(draws_med, 1) if draws_med is not None else None
    d["draws_mean"] = rnd(draws_mean, 1) if draws_mean is not None else None
    d["n_window"] = n
    d["curve_unif"] = uni
    d["curve_prop"] = pro
    d["interp_unif"] = tag(uni, None, None, None)
    d["interp_prop"] = tag(pro, None, None, None) if pro else {}
    d["exact_k"] = exact
    d["base"] = stats_at(gaps) if n else {}
    return d


# ------------------------------------------------------------------- levier

# Bornes hautes SPIKE-MARGIN.md (µs/draw), sans constmemo (chevauche unifone).
LEVIERS_US_PER_DRAW = [
    ("finishgate", 6.66),
    ("unifone", 2.30),
    ("texmemo2", 1.18),
    ("bindmemo", 0.36),
]


def lever_table(d):
    """Gain ms/img par levier = borne µs/draw × draws/image (moyen+médian)."""
    rows = []
    dm, dmed = d.get("draws_mean"), d.get("draws_med")
    cum_us = sum(us for _n, us in LEVIERS_US_PER_DRAW)
    for name, us in LEVIERS_US_PER_DRAW:
        rows.append({
            "levier": name, "us_per_draw": us,
            "ms_img_mean_draws": rnd(us * dm / 1000.0, 2) if dm else None,
            "ms_img_med_draws": rnd(us * dmed / 1000.0, 2) if dmed else None,
        })
    rows.append({
        "levier": "CUMUL (finishgate+unifone+texmemo2+bindmemo)",
        "us_per_draw": rnd(cum_us, 2),
        "ms_img_mean_draws": rnd(cum_us * dm / 1000.0, 2) if dm else None,
        "ms_img_med_draws": rnd(cum_us * dmed / 1000.0, 2) if dmed else None,
    })
    return rows


def lever_verdict(d, levers):
    """Effet exact de chaque levier, recalculé sur les images (k quelconque).

    Le cumul (k > K_MAX) ne peut pas être lu sur la grille 0..10 ms :
    recalcul direct gap-k et gap-k*draws/draws_med.
    """
    gaps, draws = d.get("gaps") or [], d.get("draws") or []
    dmed = d.get("draws_med")
    out = []
    for lv in levers:
        k = lv["ms_img_mean_draws"]
        if k is None or not gaps:
            out.append({"levier": lv["levier"], "k_ms": k,
                        "uni_pct_le33": None, "uni_n_ge50": None,
                        "uni_p999": None, "prop_pct_le33": None,
                        "prop_n_ge50": None, "prop_p999": None})
            continue
        ru = stats_at([g - k for g in gaps])
        rp = stats_at([g - k * dr / dmed for g, dr in zip(gaps, draws)]) \
            if dmed else {"pct_le_33_4": None, "n_ge_50": None, "p99_9_ms": None}
        out.append({
            "levier": lv["levier"], "k_ms": k,
            "uni_pct_le33": ru["pct_le_33_4"], "uni_n_ge50": ru["n_ge_50"],
            "uni_p999": ru["p99_9_ms"],
            "prop_pct_le33": rp["pct_le_33_4"], "prop_n_ge50": rp["n_ge_50"],
            "prop_p999": rp["p99_9_ms"],
        })
    return out


# ------------------------------------------------------------------- sortie

def print_text(d):
    print("== %s (%s)" % (d["label"], d["path"]))
    if not d.get("gaps"):
        for nt in d["notes"]:
            print("  ! %s" % nt)
        print("  aucune image exploitable")
        return
    b = d["base"]
    print("  fenêtre : %s [%s]" % (d["window_source"],
                                  ", ".join("%.1f" % v for v in d["window"])))
    print("  n=%d  draws/img moy=%.1f méd=%.1f  | k=0 : ≤33,4=%s (%.1f%%) "
          "≥50=%s max=%s p99.9=%s" % (
              d["n_window"], d["draws_mean"] or 0, d["draws_med"] or 0,
              b.get("n_le_33_4"), b.get("pct_le_33_4") or 0, b.get("n_ge_50"),
              fmt(b.get("max_ms")), fmt(b.get("p99_9_ms"))))
    print("  k requis uniforme (interp. grille / exact) : "
          "a)0≥50=%s/%s  b)100%%≤33,4=%s/%s  c)p99.9<50=%s/%s" % (
              fmt(d["interp_unif"].get("a_zero_ge50_interp")),
              fmt(d["exact_k"].get("unif_a_zero_ge50")),
              fmt(d["interp_unif"].get("b_all_le33_interp")),
              fmt(d["exact_k"].get("unif_b_all_le33")),
              fmt(d["interp_unif"].get("c_p999_lt50_interp")),
              fmt(d["exact_k"].get("unif_c_p999_lt50"))))
    if d.get("curve_prop"):
        print("  k requis proportionnel (interp. grille / exact) : "
              "a)=%s/%s  b)=%s/%s  c)=%s/%s" % (
                  fmt(d["interp_prop"].get("a_zero_ge50_interp")),
                  fmt(d["exact_k"].get("prop_a_zero_ge50")),
                  fmt(d["interp_prop"].get("b_all_le33_interp")),
                  fmt(d["exact_k"].get("prop_b_all_le33")),
                  fmt(d["interp_prop"].get("c_p999_lt50_interp")),
                  fmt(d["exact_k"].get("prop_c_p999_lt50"))))
    print("   k    | ≤33,4 (u/p)      | ≥50 (u/p)   | max (u)  | p99.9 (u/p)")
    for ru, rp in zip(d["curve_unif"], d["curve_prop"] + [None] * 99):
        pp = ("≤%s" % rp["pct_le_33_4"]) if rp else "—"
        print("  %4.1f | %s%%/%s%% | %s/%s | %s | %s/%s" % (
            ru["k"], fmt(ru["pct_le_33_4"], 1), fmt(rp["pct_le_33_4"], 1) if rp else "—",
            ru["n_ge_50"], rp["n_ge_50"] if rp else "—",
            fmt(ru["max_ms"], 1), fmt(ru["p99_9_ms"], 1),
            fmt(rp["p99_9_ms"], 1) if rp else "—"))
    levers = lever_table(d)
    verdict = lever_verdict(d, levers)
    print("  leviers (µs/draw × draws moy) → effet lu sur les courbes :")
    for v in verdict:
        print("    %-42s k=%s ms : uni ≤33,4=%s%% ≥50=%s p99.9=%s | prop ≤33,4=%s%% ≥50=%s p99.9=%s" % (
            v["levier"], fmt(v["k_ms"]), fmt(v["uni_pct_le33"], 1), v["uni_n_ge50"],
            fmt(v["uni_p999"], 1), fmt(v["prop_pct_le33"], 1), v["prop_n_ge50"],
            fmt(v["prop_p999"], 1)))


def md_table(d):
    lines = []
    lines.append("### %s — n=%s, draws/img moy %s méd %s" % (
        d["label"], d["n_window"], fmt(d.get("draws_mean"), 0), fmt(d.get("draws_med"), 0)))
    lines.append("")
    lines.append("| k ms | ≤33,4 % (uni/prop) | ≥50 (uni/prop) | max uni | p99.9 uni/prop |")
    lines.append("|---:|---:|---:|---:|---:|")
    for ru, rp in zip(d["curve_unif"], d["curve_prop"] + [None] * 99):
        lines.append("| %.1f | %s / %s | %s / %s | %s | %s / %s |" % (
            ru["k"],
            fmt(ru["pct_le_33_4"], 1), fmt(rp["pct_le_33_4"], 1) if rp else "—",
            ru["n_ge_50"], rp["n_ge_50"] if rp else "—",
            fmt(ru["max_ms"], 1), fmt(ru["p99_9_ms"], 1),
            fmt(rp["p99_9_ms"], 1) if rp else "—"))
    lines.append("")
    e = d["exact_k"]
    lines.append("- k requis exacts (uni/prop) : (a) 0 ≥50 ms : %s / %s ms ; "
                 "(b) 100 %% ≤33,4 ms : %s / %s ms ; (c) p99.9<50 ms : %s / %s ms." % (
                     fmt(e.get("unif_a_zero_ge50")), fmt(e.get("prop_a_zero_ge50")),
                     fmt(e.get("unif_b_all_le33")), fmt(e.get("prop_b_all_le33")),
                     fmt(e.get("unif_c_p999_lt50")), fmt(e.get("prop_c_p999_lt50"))))
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Simulation drawsaving sur frames.bin GFRM1 (gain k ms/image).")
    ap.add_argument("paths", nargs="+", help="dossiers de manche ou frames.bin")
    ap.add_argument("--json", action="store_true", help="sortie JSON")
    ap.add_argument("--md", action="store_true",
                    help="tableaux markdown (courbes + k requis)")
    args = ap.parse_args(argv)

    sessions = []
    for p in args.paths:
        d = load_session(p)
        if d.get("gaps"):
            simulate(d)
        d["curve_unif"] = d.get("curve_unif", [])
        d["curve_prop"] = d.get("curve_prop", [])
        d["interp_unif"] = d.get("interp_unif", {})
        d["interp_prop"] = d.get("interp_prop", {})
        d["exact_k"] = d.get("exact_k", {})
        d["base"] = d.get("base", {})
        d["levers"] = lever_table(d) if d.get("gaps") else []
        d["lever_verdicts"] = lever_verdict(d, d["levers"]) if d.get("gaps") else []
        sessions.append(d)

    if args.json:
        out = []
        for d in sessions:
            o = {k: d.get(k) for k in (
                "label", "path", "window", "window_source", "n_records",
                "n_window", "draws_mean", "draws_med", "base", "curve_unif",
                "curve_prop", "interp_unif", "interp_prop", "exact_k",
                "levers", "lever_verdicts", "notes")}
            out.append(o)
        print(json.dumps(out, indent=1, ensure_ascii=False))
    elif args.md:
        for d in sessions:
            if not d.get("gaps"):
                print("### %s — aucune image exploitable (%s)" % (
                    d["label"], "; ".join(d["notes"])))
                continue
            print(md_table(d))
            print()
    else:
        for d in sessions:
            print_text(d)
            print()
    ok = all(d.get("gaps") for d in sessions)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
