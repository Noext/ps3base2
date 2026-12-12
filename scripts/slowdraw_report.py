#!/usr/bin/env python3
"""Rapport slowdraw — draws lents journalisés par la sonde slowdraw-2324.

Usage : slowdraw_report.py LOG [--json] [--top N] [--slow-ms MS]

Lit un ps3base.log, extrait les lignes `slowdraw:` :
  résumé  slowdraw: p50/p95/p99/max us a/b/c/d (n=… frames=…)
  draw    slowdraw: t=… us=… units=… verts=… pipe=0x… draw=… chunk=… idx=…
Produit (markdown, ou JSON avec --json) :
  (a) top des draws par durée ;
  (b) corrélation durée <-> units / verts / idx / chunk (Pearson +
      Spearman) et stats par pipeline (pipe = paire vp_hash^fp_hash) ;
  (c) durée cumulée par pipeline et par chunk ;
  (d) draws > 26,5 ms et > 50 ms ;
  (e) conclusion « les draws lents sont majoritairement ceux avec … ».
Tolérant : champs/lignes manquants -> n/a, jamais de traceback.
Stdlib uniquement. Biais assumé : seuls les top-10 par fenêtre
(60 frames ou 1 s) sont journalisés ; (d) est un plancher observé,
pas le total réel.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
import sys
from collections import Counter

NA = "n/a"
TH26_US = 26500          # falaise F3 agrégée par trame, appliquée ici par draw
TH50_US = 50000
GROUP_CAP = 15

RE_SUM = re.compile(
    r"slowdraw:\s*p50/p95/p99/max\s+us\s+(\d+)/(\d+)/(\d+)/(\d+)"
    r"\s*\(n=(\d+)\s*frames=(\d+)\)")
RE_FIELD = {
    "t": re.compile(r"\bt=(\d+)"),
    "us": re.compile(r"\bus=(\d+)"),
    "units": re.compile(r"\bunits=(\d+)"),
    "verts": re.compile(r"\bverts=(\d+)"),
    "draw": re.compile(r"\bdraw=(\d+)"),
    "chunk": re.compile(r"\bchunk=(\d+)"),
    "idx": re.compile(r"\bidx=(\d+)"),
}
RE_PIPE = re.compile(r"\bpipe=(0x[0-9a-fA-F]+|\d+)")


def median(vals):
    v = sorted(vals)
    n = len(v)
    if not n:
        return None
    return v[n // 2] if n % 2 else 0.5 * (v[n // 2 - 1] + v[n // 2])


def fmt_num(v, nd=0):
    if v is None:
        return NA
    return ("%.*f" % (nd, float(v))) if nd else str(int(round(float(v))))


def r3(v):
    return None if v is None else round(float(v), 3)


def pearson(xs, ys):
    pairs = [(float(x), float(y)) for x, y in zip(xs, ys)
             if x is not None and y is not None]
    n = len(pairs)
    if n < 3:
        return None
    mx = sum(p[0] for p in pairs) / n
    my = sum(p[1] for p in pairs) / n
    sxx = sum((p[0] - mx) ** 2 for p in pairs)
    syy = sum((p[1] - my) ** 2 for p in pairs)
    if sxx <= 0 or syy <= 0:
        return None
    sxy = sum((p[0] - mx) * (p[1] - my) for p in pairs)
    return sxy / math.sqrt(sxx * syy)


def ranks(vals):
    order = sorted(range(len(vals)), key=lambda i: vals[i])
    out = [0.0] * len(vals)
    i = 0
    while i < len(order):
        j = i
        while j + 1 < len(order) and vals[order[j + 1]] == vals[order[i]]:
            j += 1
        avg = (i + j) / 2.0 + 1.0
        for k in range(i, j + 1):
            out[order[k]] = avg
        i = j + 1
    return out


def spearman(xs, ys):
    pairs = [(x, y) for x, y in zip(xs, ys) if x is not None and y is not None]
    if len(pairs) < 3:
        return None
    return pearson(ranks([p[0] for p in pairs]), ranks([p[1] for p in pairs]))


def parse_log(path):
    """Mono-passe tolérante ; fichier absent -> listes vides, exists=False."""
    r = {"exists": False, "lines_total": 0, "draws": [], "summaries": [],
         "malformed": 0}
    if not path or not os.path.isfile(path):
        return r
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return r
    r["exists"] = True
    with fh:
        for line in fh:
            r["lines_total"] += 1
            if "slowdraw:" not in line:
                continue
            m = RE_SUM.search(line)
            if m:
                r["summaries"].append({
                    "p50_us": int(m.group(1)), "p95_us": int(m.group(2)),
                    "p99_us": int(m.group(3)), "max_us": int(m.group(4)),
                    "n": int(m.group(5)), "frames": int(m.group(6))})
                continue
            mus = RE_FIELD["us"].search(line)
            if not mus:
                r["malformed"] += 1
                continue
            d = {"us": int(mus.group(1))}
            for key in ("t", "units", "verts", "draw", "chunk", "idx"):
                mm = RE_FIELD[key].search(line)
                d[key] = int(mm.group(1)) if mm else None
            mp = RE_PIPE.search(line)
            if mp:
                try:
                    d["pipe"] = int(mp.group(1), 0)
                except Exception:
                    d["pipe"] = None
            else:
                d["pipe"] = None
            d["pipe_str"] = ("0x%08x" % d["pipe"]) if d["pipe"] is not None else NA
            r["draws"].append(d)
    return r


def slow_cohort(draws, slow_ms):
    """Draws >= seuil ; si <3, repli top-quartile observé (explicite)."""
    thr = int(round(max(0.0, slow_ms) * 1000.0))
    cohort = [d for d in draws if d["us"] >= thr]
    basis = "us >= %d (%.3g ms)" % (thr, thr / 1000.0)
    if len(cohort) < 3 and draws:
        k = max(3, int(math.ceil(0.25 * len(draws))))
        cohort = sorted(draws, key=lambda d: d["us"], reverse=True)[:k]
        basis = "top quartile observé (%d/%d, peu de draws >= %.3g ms)" % (
            len(cohort), len(draws), thr / 1000.0)
    ids = {id(d) for d in cohort}
    for d in draws:
        d["_slow"] = id(d) in ids
    return cohort, basis, thr


def group_stats(draws, keyfn, total_us):
    groups = {}
    for d in draws:
        groups.setdefault(keyfn(d), []).append(d)
    out = []
    for key, ds in groups.items():
        us = [d["us"] for d in ds]
        cum = sum(us)
        out.append({
            "key": key, "n": len(ds), "cum_us": cum,
            "cum_ms": r3(cum / 1000.0), "mean_us": r3(cum / len(us)),
            "median_us": median(us), "max_us": max(us),
            "share_cum_pct": r3(100.0 * cum / total_us) if total_us else None,
            "n_slow": sum(1 for d in ds if d.get("_slow")),
        })
    out.sort(key=lambda g: g["cum_us"], reverse=True)
    return out


def verts_bucket(v):
    if v is None:
        return NA
    if v < 1000:
        return "<1k"
    if v < 10000:
        return "1k-10k"
    if v < 50000:
        return "10k-50k"
    return "50k+"


def corr_block(draws, field, slow, rest):
    xs = [d[field] for d in draws]
    us = [d["us"] for d in draws]
    return {"pearson": r3(pearson(xs, us)), "spearman": r3(spearman(xs, us)),
            "n": sum(1 for x in xs if x is not None),
            "median_slow": median([d[field] for d in slow
                                   if d[field] is not None]),
            "median_rest": median([d[field] for d in rest
                                   if d[field] is not None])}


def build_conclusion(slow, rest, basis):
    if not slow:
        return "n/a (aucun draw slowdraw journalisé)", []
    factors = []

    def med(ds, f):
        return median([d[f] for d in ds if d[f] is not None])

    mu_s, mu_r = med(slow, "units"), med(rest, "units")
    mv_s, mv_r = med(slow, "verts"), med(rest, "verts")
    if rest:
        if mu_s is not None and mu_r is not None and mu_s > mu_r:
            factors.append("%s unités en médiane (vs %s pour les autres)"
                           % (fmt_num(mu_s), fmt_num(mu_r)))
        if mv_s is not None and mv_r is not None and \
                (mv_r == 0 or mv_s > 1.5 * mv_r):
            factors.append("%s vertices en médiane (vs %s pour les autres)"
                           % (fmt_num(mv_s), fmt_num(mv_r)))
    for field, label in (("pipe_str", "pipeline"), ("chunk", "chunk")):
        top, cnt = Counter(d[field] for d in slow).most_common(1)[0]
        share = 100.0 * cnt / len(slow)
        rshare = (100.0 * sum(1 for d in rest if d[field] == top)
                  / len(rest)) if rest else 0.0
        need = 30.0 if field == "pipe_str" else 50.0
        if share >= need and (not rest or rshare == 0
                              or share >= 2.0 * rshare):
            factors.append("%s %s (%s %% des lents)" % (label, top,
                                                        fmt_num(share)))
    total = len(slow) + len(rest)
    if not rest:
        txt = ("Tous les draws journalisés dépassent le seuil (cohorte "
               "lente = cohorte observée, pas de groupe rapide à comparer) : "
               "médiane %s unités, %s vertices ; "
               % (fmt_num(mu_s), fmt_num(mv_s))
               + ("facteurs dominants : " + " ; ".join(factors) + ". "
                  if factors else "")
               + "voir cumuls par pipeline/chunk (cohorte lente : %s, "
                 "n=%d/%d)." % (basis, len(slow), total))
        return txt, factors
    if factors:
        txt = ("Les draws lents sont majoritairement ceux avec "
               + " ; ".join(factors)
               + " (cohorte lente : %s, n=%d/%d draws journalisés)."
               % (basis, len(slow), total))
    else:
        txt = ("Aucun facteur dominant net (units/verts/pipe/chunk) pour la "
               "cohorte lente (%s, n=%d/%d) ; voir les cumuls par pipeline "
               "et par chunk." % (basis, len(slow), total))
    return txt, factors


def analyze(path, top_n, slow_ms):
    p = parse_log(path)
    draws = p["draws"]
    total_us = sum(d["us"] for d in draws)
    slow, basis, thr_us = slow_cohort(draws, slow_ms)
    rest = [d for d in draws if not d["_slow"]]
    conclusion, factors = build_conclusion(slow, rest, basis)

    def over(thr):
        c = sum(1 for d in draws if d["us"] > thr)
        return {"us": thr, "count": c,
                "pct_observed": r3(100.0 * c / len(draws)) if draws else None}

    def public(d):
        return {k: d[k] for k in ("t", "us", "units", "verts", "pipe",
                                  "pipe_str", "draw", "chunk", "idx")}

    by_pipe = group_stats(draws, lambda d: d["pipe_str"], total_us)
    by_chunk = group_stats(
        draws, lambda d: d["chunk"] if d["chunk"] is not None else NA,
        total_us)
    by_units = group_stats(
        draws, lambda d: d["units"] if d["units"] is not None else NA,
        total_us)
    def units_sort(g):
        try:
            return (0, float(g["key"]), "")
        except Exception:
            return (1, 0.0, str(g["key"]))
    by_units.sort(key=units_sort)
    by_verts = group_stats(draws, lambda d: verts_bucket(d["verts"]),
                           total_us)
    order = {"<1k": 0, "1k-10k": 1, "10k-50k": 2, "50k+": 3}
    by_verts.sort(key=lambda g: order.get(str(g["key"]), 99))

    corrs = {f: corr_block(draws, f, slow, rest)
             for f in ("units", "verts", "idx", "chunk")}
    if by_pipe:
        corrs["pipe"] = {"kind": "categorical",
                         "n_pipes": len(by_pipe),
                         "top_pipe": by_pipe[0]["key"],
                         "top_share_cum_pct": by_pipe[0]["share_cum_pct"]}
    else:
        corrs["pipe"] = {"kind": "categorical", "n_pipes": 0,
                         "top_pipe": None, "top_share_cum_pct": None}

    sums = p["summaries"]
    windows = {
        "n_summaries": len(sums),
        "n_draws_parsed": len(draws),
        "malformed_slowdraw_lines": p["malformed"],
        "total_draws_all_windows": sum(s["n"] for s in sums) if sums else None,
        "median_p50_us": median([s["p50_us"] for s in sums]),
        "median_p95_us": median([s["p95_us"] for s in sums]),
        "median_p99_us": median([s["p99_us"] for s in sums]),
        "max_us": max([s["max_us"] for s in sums]) if sums else None,
        "summaries": sums,
    }
    result = {
        "source": os.path.basename(os.path.abspath(path)) if path else NA,
        "exists": p["exists"], "lines_total": p["lines_total"],
        "windows": windows,
        "thresholds": {"gt_26_5ms": over(TH26_US), "gt_50ms": over(TH50_US)},
        "gt_26_5ms_count": over(TH26_US)["count"],
        "gt_50ms_count": over(TH50_US)["count"],
        "top_draws": [public(d) for d in
                      sorted(draws, key=lambda d: d["us"],
                             reverse=True)[:max(0, top_n)]],
        "correlations": corrs,
        "by_pipe": by_pipe, "by_chunk": by_chunk,
        "by_units": by_units, "by_verts_bucket": by_verts,
        "slow": {"basis": basis, "threshold_us": thr_us,
                 "n_slow": len(slow), "n_rest": len(rest)},
        "conclusion": conclusion, "conclusion_factors": factors,
    }
    return result


def group_md(title, groups, key_label):
    lines = ["## %s" % title, ""]
    if not groups:
        lines.append("- n/a")
        return lines
    lines.append("| %s | n | cumul (ms) | part %% | médiane (µs) | max (µs) | lents |"
                 % key_label)
    lines.append("|---|---:|---:|---:|---:|---:|---:|")
    for g in groups[:GROUP_CAP]:
        lines.append("| %s | %d | %s | %s | %s | %s | %d |" % (
            g["key"], g["n"], fmt_num(g["cum_ms"], 3),
            fmt_num(g["share_cum_pct"], 1), fmt_num(g["median_us"]),
            fmt_num(g["max_us"]), g["n_slow"]))
    return lines


def to_markdown(r):
    w = r["windows"]
    lines = ["# Rapport slowdraw — `%s`" % r["source"], ""]
    lines.append("- log : %s (%s lignes) ; fenêtres résumées : %s ; "
                 "draws journalisés (top-10/fenêtre) : %s ; "
                 "lignes slowdraw illisibles : %s"
                 % ("oui" if r["exists"] else "absent/n/a",
                    fmt_num(r["lines_total"]), fmt_num(w["n_summaries"]),
                    fmt_num(w["n_draws_parsed"]),
                    fmt_num(w["malformed_slowdraw_lines"])))
    lines.append("- draws totalisés par les résumés (toutes fenêtres) : %s ; "
                 "p50 médian des fenêtres : %s µs ; p95 médian : %s µs ; "
                 "p99 médian : %s µs ; max observé : %s µs"
                 % (fmt_num(w["total_draws_all_windows"]),
                    fmt_num(w["median_p50_us"]), fmt_num(w["median_p95_us"]),
                    fmt_num(w["median_p99_us"]), fmt_num(w["max_us"])))
    t26, t50 = r["thresholds"]["gt_26_5ms"], r["thresholds"]["gt_50ms"]
    lines.append("- draws > 26,5 ms : **%d** (%s %% des journalisés) ; "
                 "> 50 ms : **%d** (%s %%) — plancher top-10, pas le total réel"
                 % (t26["count"], fmt_num(t26["pct_observed"], 1),
                    t50["count"], fmt_num(t50["pct_observed"], 1)))
    lines.append("")
    lines.append("## Top des draws par durée")
    lines.append("")
    if r["top_draws"]:
        lines.append("| # | us | ms | t | units | verts | pipe | draw | chunk | idx |")
        lines.append("|---:|---:|---:|---:|---:|---:|---|---:|---:|---:|")
        for i, d in enumerate(r["top_draws"], 1):
            lines.append("| %d | %s | %s | %s | %s | %s | %s | %s | %s | %s |" % (
                i, fmt_num(d["us"]), fmt_num(d["us"] / 1000.0, 3),
                fmt_num(d["t"]), fmt_num(d["units"]), fmt_num(d["verts"]),
                d["pipe_str"], fmt_num(d["draw"]), fmt_num(d["chunk"]),
                fmt_num(d["idx"])))
    else:
        lines.append("- n/a")
    lines.append("")
    lines.append("## Corrélation durée (µs) <-> champ")
    lines.append("")
    lines.append("| champ | Pearson | Spearman | n | médiane lents | médiane autres |")
    lines.append("|---|---:|---:|---:|---:|---:|")
    for f in ("units", "verts", "idx", "chunk"):
        c = r["correlations"][f]
        lines.append("| %s | %s | %s | %s | %s | %s |" % (
            f, fmt_num(c["pearson"], 3), fmt_num(c["spearman"], 3),
            fmt_num(c["n"]), fmt_num(c["median_slow"]),
            fmt_num(c["median_rest"])))
    cp = r["correlations"]["pipe"]
    lines.append("- pipe (catégoriel) : %s pipelines ; top %s = %s %% du cumul"
                 % (fmt_num(cp["n_pipes"]), cp["top_pipe"] or NA,
                    fmt_num(cp["top_share_cum_pct"], 1)))
    lines.append("")
    lines.extend(group_md("Durée cumulée par pipeline", r["by_pipe"], "pipe"))
    lines.append("")
    lines.extend(group_md("Durée cumulée par chunk (trame)", r["by_chunk"],
                          "chunk"))
    lines.append("")
    lines.extend(group_md("Par unités texture", r["by_units"], "units"))
    lines.append("")
    lines.extend(group_md("Par vertices", r["by_verts_bucket"], "verts"))
    lines.append("")
    lines.append("## Conclusion")
    lines.append("")
    lines.append("- %s" % r["conclusion"])
    lines.append("- Cohorte lente : %s (n=%d). Seuil par défaut --slow-ms 1 ; "
                 "26,5 ms = falaise agrégée par trame F3, pas par draw."
                 % (r["slow"]["basis"], r["slow"]["n_slow"]))
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Rapport slowdraw (lecture seule, tolérant).")
    ap.add_argument("log", help="ps3base.log de la session slowdraw-2324")
    ap.add_argument("--json", action="store_true",
                    help="sortie JSON au lieu du markdown")
    ap.add_argument("--top", type=int, default=20,
                    help="nombre de draws dans le top (défaut 20)")
    ap.add_argument("--slow-ms", type=float, default=1.0,
                    help="seuil µs->ms de la cohorte lente (défaut 1 ms)")
    args = ap.parse_args(argv)
    result = analyze(args.log, args.top, args.slow_ms)
    if args.json:
        print(json.dumps(result, indent=2, ensure_ascii=False))
    else:
        print(to_markdown(result))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # jamais de traceback sur logs absents/corrompus
        print("n/a (%s)" % exc)
        sys.exit(0)
