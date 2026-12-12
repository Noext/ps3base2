#!/usr/bin/env python3
"""Agrege les runs de perf_draws_ab.sh.

Entrees (dans --out, ecrites par le shell) :
  manifest.tsv   une ligne par invocation : label, cycle, binaire, csv, log, rc...
  bins.tsv       label -> chemin, realpath, sha256, taille
  runs/*.csv     CSV du rejeu (une ligne par repetition interne)

Sorties :
  ab_reps.csv    chaque repetition chaude, une ligne
  ab_summary.csv une ligne par binaire etiquete
  noise.csv      ratios appariees entre binaires de meme sha256 (bruit A/A)
  ab.md          tableau Markdown (aussi affiche sur stdout)

La rep 0 de chaque invocation est froide : elle est jetee. Chaque statistique
est la mediane des repetitions chaudes (toutes invocations confondues).
"""

import argparse
import csv
import os
import random
import re
import statistics
import sys

STAGES = [
    ("stage_draw_us", "draw"),
    ("stage_pre_us", "pre"),
    ("stage_bind_us", "bind"),
    ("stage_uniform_us", "uniform"),
    ("stage_units_us", "units"),
    ("stage_upload_us", "upload"),
    ("stage_key_us", "key"),
    ("stage_set_us", "set"),
    ("stage_present_us", "present"),
]

CREATED_RE = re.compile(r"pipelines \d+ \(created (\d+)\)")
CACHED_RE = re.compile(r"pipeline created and cached \(total (\d+)\)")
CREATE_LINE_RE = re.compile(r"wgpu: pipeline create ->")
APM_RE = re.compile(r"appels/trame:[^\n]*\bwtex=(\d+)[^\n]*?\bbgcrea=(\d+)")
ERR_RES = [
    re.compile(r"\((\d+) errors so far\)"),
    re.compile(r"skipped \d+ errors (\d+)"),
    re.compile(r"\berrors (\d+)\s*$", re.M),
]
FIRST_ERR_RE = re.compile(r"^.*first error:.*$", re.M)
DRAWS_RE = re.compile(r"replay: \d+ frames, (\d+) draws")


def read_manifest(path):
    rows = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if not line.strip() or line.startswith("#"):
                continue
            p = line.rstrip("\n").split("\t")
            if len(p) < 9:
                continue
            rows.append({
                "label": p[0], "cycle": int(p[1]), "bin": p[2],
                "csv": p[3], "log": p[4], "exit": int(p[5]),
                "start": int(p[6]), "end": int(p[7]), "load": p[8],
                "sclk": p[9] if len(p) > 9 else "",
            })
    return rows


def read_meta(path):
    out = {}
    if not os.path.exists(path):
        return out
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            p = line.rstrip("\n").split("\t")
            if len(p) >= 2 and p[0] != "key":
                out[p[0]] = p[1]
    return out


def read_bins(path):
    out = {}
    if not os.path.exists(path):
        return out
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            p = line.rstrip("\n").split("\t")
            if len(p) < 5 or p[0] == "label":
                continue
            out[p[0]] = {"path": p[1], "realpath": p[2], "sha256": p[3], "size": p[4]}
    return out


def fnum(row, key, default=0.0):
    try:
        return float(row.get(key) or default)
    except ValueError:
        return default


def parse_csv(path):
    rows = []
    with open(path, newline="", encoding="utf-8", errors="replace") as f:
        for d in csv.DictReader(f):
            try:
                rep = int(d["rep"])
                draws = int(d["draws"])
            except (KeyError, ValueError):
                continue
            if draws <= 0:
                continue
            r = {"rep": rep, "frames": int(d.get("frames") or 0), "draws": draws,
                 "p50": fnum(d, "us_per_draw_p50"),
                 "p95": fnum(d, "us_per_draw_p95"),
                 "total": fnum(d, "draw_us_total") / draws}
            for key, _ in STAGES:
                r[key] = fnum(d, key)
            rows.append(r)
    return rows


def parse_sclk(path):
    """Echantillons d'horloge GPU (MHz) d'une invocation."""
    vals = []
    if not path or not os.path.exists(path):
        return vals
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            p = line.split()
            if len(p) >= 2 and p[1].isdigit() and int(p[1]) > 0:
                vals.append(int(p[1]))
    return vals


def parse_log(path):
    out = {"pipelines": None, "bgcrea": None, "wtex": None,
           "errors": 0, "first_error": 0, "draws": None}
    if not os.path.exists(path):
        return out
    with open(path, encoding="utf-8", errors="replace") as f:
        text = f.read()
    pipes = [int(x) for x in CREATED_RE.findall(text)]
    pipes += [int(x) for x in CACHED_RE.findall(text)]
    if pipes:
        out["pipelines"] = max(pipes)
    else:
        n = len(CREATE_LINE_RE.findall(text))
        out["pipelines"] = n if n else None
    wt, bg = [], []
    for m in APM_RE.finditer(text):
        wt.append(int(m.group(1)))
        bg.append(int(m.group(2)))
    if wt:
        out["wtex"] = max(wt)
    if bg:
        out["bgcrea"] = max(bg)
    errs = []
    for rx in ERR_RES:
        errs += [int(x) for x in rx.findall(text)]
    out["errors"] = max(errs) if errs else 0
    out["first_error"] = 1 if FIRST_ERR_RE.search(text) else 0
    m = DRAWS_RE.search(text)
    if m:
        out["draws"] = int(m.group(1))
    return out


def med(values):
    return statistics.median(values) if values else None


def cv_pct(values):
    if len(values) < 2:
        return None
    m = statistics.fmean(values)
    return 100.0 * statistics.stdev(values) / m if m else None


def boot_median_ci(values, iters=2000, seed=20261212):
    """IC95 par bootstrap de la médiane (graine fixe : sortie reproductible)."""
    if len(values) < 2:
        return None, None
    rng = random.Random(seed)
    n = len(values)
    meds = []
    for _ in range(iters):
        meds.append(statistics.median([values[rng.randrange(n)] for _ in range(n)]))
    meds.sort()
    return meds[int(0.025 * iters)], meds[int(0.975 * iters)]


def fmt(v, nd=2):
    if v is None:
        return "—"
    return f"{v:.{nd}f}"


def fmt_ratio(v):
    return "—" if v is None else f"{v:.3f}"


def main():
    ap = argparse.ArgumentParser(description="aggregate perf_draws_ab.sh runs")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    out = args.out

    manifest = read_manifest(os.path.join(out, "manifest.tsv"))
    bins = read_bins(os.path.join(out, "bins.tsv"))
    meta = read_meta(os.path.join(out, "meta.tsv"))
    if not manifest:
        print("perf_draws_ab.py: manifest vide", file=sys.stderr)
        return 2

    labels = []
    for r in manifest:
        if r["label"] not in labels:
            labels.append(r["label"])
    ref = meta.get("ref") or labels[0]

    # charge les CSV et logs, une entree par invocation
    invocations = {}
    for r in manifest:
        label = r["label"]
        rows = parse_csv(r["csv"]) if os.path.exists(r["csv"]) else []
        cold = [x for x in rows if x["rep"] == 0]
        warm = [x for x in rows if x["rep"] != 0]
        used_cold = False
        if not warm and cold:
            warm = cold
            used_cold = True
        counters = parse_log(r["log"])
        invocations.setdefault(label, []).append({
            "cycle": r["cycle"], "rows": warm, "cold_rows": len(cold),
            "used_cold": used_cold, "rc": r["exit"], "counters": counters,
            "start": r["start"], "end": r["end"], "load": r["load"],
            "sclk": parse_sclk(r.get("sclk", "")),
        })

    summary = {}
    reps_rows = []
    for label in labels:
        allrows = []
        for inv in invocations.get(label, []):
            for row in inv["rows"]:
                allrows.append(row)
                reps_rows.append({"label": label, "cycle": inv["cycle"], **row})
        if not allrows:
            summary[label] = None
            continue
        agg = {"label": label, "n": len(allrows),
               "p50": med([x["p50"] for x in allrows]),
               "p95": med([x["p95"] for x in allrows]),
               "total": med([x["total"] for x in allrows]),
               "cv_p50": cv_pct([x["p50"] for x in allrows]),
               "draws": sorted({x["draws"] for x in allrows})}
        for key, _ in STAGES:
            agg[key] = med([x[key] for x in allrows])
        c = [inv["counters"] for inv in invocations.get(label, [])]
        pipe_vals = [x["pipelines"] for x in c if x["pipelines"] is not None]
        agg["pipelines"] = med(pipe_vals)
        agg["pipelines_min"] = min(pipe_vals) if pipe_vals else None
        agg["pipelines_max"] = max(pipe_vals) if pipe_vals else None
        agg["bgcrea"] = max([x["bgcrea"] for x in c if x["bgcrea"] is not None], default=None)
        agg["wtex"] = max([x["wtex"] for x in c if x["wtex"] is not None], default=None)
        agg["errors"] = max([x["errors"] for x in c], default=0)
        agg["first_error"] = any(x["first_error"] for x in c)
        agg["rc_nonzero"] = any(inv["rc"] != 0 for inv in invocations.get(label, []))
        agg["used_cold"] = any(inv["used_cold"] for inv in invocations.get(label, []))
        clocks = [v for inv in invocations.get(label, []) for v in inv["sclk"]]
        agg["sclk_med"] = med(clocks)
        agg["sclk_min"] = min(clocks) if clocks else None
        agg["sclk_max"] = max(clocks) if clocks else None
        summary[label] = agg

    refagg = summary.get(ref)
    for label in labels:
        agg = summary.get(label)
        if agg is None:
            continue
        agg["ratio_p50"] = (agg["p50"] / refagg["p50"]) if refagg and refagg["p50"] else None
        agg["ratio_p95"] = (agg["p95"] / refagg["p95"]) if refagg and refagg["p95"] else None

    # bruit apparie : labels de meme SHA256 (meme binaire). On appartient
    # (cycle, rep) et on calcule le ratio autre/base.
    noise_rows = []
    groups = {}
    for label in labels:
        key = bins.get(label, {}).get("sha256") or bins.get(label, {}).get("realpath") or label
        groups.setdefault(key, []).append(label)
    for key, group in groups.items():
        if len(group) < 2:
            continue
        base = group[0]
        bidx = {}
        for inv in invocations.get(base, []):
            for row in inv["rows"]:
                bidx[(inv["cycle"], row["rep"])] = row
        for other in group[1:]:
            for metric in ("p50", "p95", "total"):
                ratios = []
                for inv in invocations.get(other, []):
                    for row in inv["rows"]:
                        b = bidx.get((inv["cycle"], row["rep"]))
                        if not b or not b[metric]:
                            continue
                        ratios.append(row[metric] / b[metric])
                if not ratios:
                    continue
                medr = med(ratios)
                span = (max(ratios) - min(ratios)) / 2.0
                lo, hi = boot_median_ci(ratios)
                noise_rows.append({
                    "base": base, "other": other, "metric": metric, "n": len(ratios),
                    "median": medr,
                    "mean": statistics.fmean(ratios),
                    "stdev": statistics.stdev(ratios) if len(ratios) > 1 else 0.0,
                    "min": min(ratios), "max": max(ratios),
                    "ci_lo": lo, "ci_hi": hi,
                    "half_span_pct": 100.0 * span / medr if medr else None,
                })

    # ---- ecritures CSV ----
    reps_path = os.path.join(out, "ab_reps.csv")
    with open(reps_path, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["label", "cycle", "rep", "frames", "draws", "p50_us",
                    "p95_us", "total_us_per_draw"] + [k for k, _ in STAGES])
        for r in reps_rows:
            w.writerow([r["label"], r["cycle"], r["rep"], r["frames"], r["draws"],
                        f"{r['p50']:.3f}", f"{r['p95']:.3f}", f"{r['total']:.3f}"]
                       + [f"{r[k]:.3f}" for k, _ in STAGES])

    sum_path = os.path.join(out, "ab_summary.csv")
    sum_header = (["label", "binary", "sha256", "warm_reps", "p50_us", "p95_us",
                   "total_us_per_draw", "ratio_p50_vs_ref", "ratio_p95_vs_ref",
                   "cv_p50_pct", "sclk_med_mhz", "sclk_min_mhz", "sclk_max_mhz"]
                  + [k for k, _ in STAGES] +
                  ["pipelines_created", "pipelines_min", "pipelines_max",
                   "bgcrea", "wtex", "wgpu_errors", "first_error", "rc_nonzero",
                   "used_cold_rep"])
    with open(sum_path, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(sum_header)
        for label in labels:
            a = summary.get(label)
            if a is None:
                w.writerow([label, bins.get(label, {}).get("path", ""),
                            bins.get(label, {}).get("sha256", ""), 0]
                           + [""] * (len(sum_header) - 4))
                continue
            w.writerow([label, bins.get(label, {}).get("path", ""),
                        bins.get(label, {}).get("sha256", ""), a["n"],
                        f"{a['p50']:.3f}", f"{a['p95']:.3f}", f"{a['total']:.3f}",
                        "" if a["ratio_p50"] is None else f"{a['ratio_p50']:.4f}",
                        "" if a["ratio_p95"] is None else f"{a['ratio_p95']:.4f}",
                        "" if a["cv_p50"] is None else f"{a['cv_p50']:.2f}",
                        "" if a["sclk_med"] is None else f"{a['sclk_med']:.0f}",
                        "" if a["sclk_min"] is None else a["sclk_min"],
                        "" if a["sclk_max"] is None else a["sclk_max"]]
                       + [f"{a[k]:.3f}" for k, _ in STAGES] +
                       ["" if a["pipelines"] is None else f"{a['pipelines']:.0f}",
                        "" if a["pipelines_min"] is None else a["pipelines_min"],
                        "" if a["pipelines_max"] is None else a["pipelines_max"],
                        "" if a["bgcrea"] is None else a["bgcrea"],
                        "" if a["wtex"] is None else a["wtex"],
                        a["errors"], int(a["first_error"]), int(a["rc_nonzero"]),
                        int(a["used_cold"])])

    noise_path = os.path.join(out, "noise.csv")
    with open(noise_path, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["base", "other", "metric", "n", "median", "mean", "stdev",
                    "min", "max", "ci95_lo", "ci95_hi", "half_span_pct"])
        for r in noise_rows:
            w.writerow([r["base"], r["other"], r["metric"], r["n"],
                        f"{r['median']:.4f}", f"{r['mean']:.4f}", f"{r['stdev']:.4f}",
                        f"{r['min']:.4f}", f"{r['max']:.4f}",
                        "" if r["ci_lo"] is None else f"{r['ci_lo']:.4f}",
                        "" if r["ci_hi"] is None else f"{r['ci_hi']:.4f}",
                        "" if r["half_span_pct"] is None else f"{r['half_span_pct']:.1f}"])

    # ---- Markdown ----
    md = []
    md.append("# perf-draws A/B — %s" % os.path.basename(out))
    first = min(r["start"] for r in manifest)
    last = max(r["end"] for r in manifest)
    md.append("")
    md.append("Capture `%s` · reps internes %s · cycles %s · référence **%s** · "
              "runs %d · %d s%s." % (
                  os.path.basename(meta.get("capture", "")),
                  meta.get("reps", "?"), meta.get("cycles", "?"), ref,
                  len(manifest), last - first,
                  " · ordre alterné" if meta.get("alternate") == "1" else ""))
    md.append("")
    md.append("Rep 0 de chaque invocation jetée (froide) ; médiane des reps chaudes. "
              "Ratio = valeur / référence (>1 = plus lent).")
    md.append("")
    md.append("| binaire | reps | p50 µs/draw | p95 µs/draw | total µs/draw | ×réf p50 | ×réf p95 | CV p50 | sclk MHz | pipelines | bgcrea | wtex | err wgpu |")
    md.append("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for label in labels:
        a = summary.get(label)
        if a is None:
            md.append(f"| {label} | 0 | — | — | — | — | — | — | — | — | — | — | — |")
            continue
        err = str(a["errors"])
        if a["first_error"]:
            err += " (first)"
        if a["rc_nonzero"]:
            err += " rc≠0"
        if a["pipelines"] is None:
            pipes = "—"
        elif a["pipelines_min"] != a["pipelines_max"]:
            pipes = "%d (%s–%s)" % (round(a["pipelines"]), a["pipelines_min"], a["pipelines_max"])
        else:
            pipes = str(a["pipelines_max"])
        md.append("| %s | %d | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |" % (
            label, a["n"], fmt(a["p50"]), fmt(a["p95"]), fmt(a["total"]),
            fmt_ratio(a["ratio_p50"]), fmt_ratio(a["ratio_p95"]),
            fmt(a["cv_p50"], 1) if a["cv_p50"] is not None else "—",
            "—" if a["sclk_med"] is None else f"{a['sclk_med']:.0f}",
            pipes,
            "—" if a["bgcrea"] is None else a["bgcrea"],
            "—" if a["wtex"] is None else a["wtex"], err))
    md.append("")
    md.append("## Ventilation par étape (médiane, µs/draw)")
    md.append("")
    md.append("| binaire | " + " | ".join(short for _, short in STAGES) + " |")
    md.append("|---|" + "|".join("---:" for _ in STAGES) + "|")
    for label in labels:
        a = summary.get(label)
        if a is None:
            continue
        md.append("| %s | %s |" % (label, " | ".join(fmt(a[k]) for k, _ in STAGES)))
    if noise_rows:
        md.append("")
        md.append("## Bruit A/A (binaires de même SHA256)")
        md.append("")
        seen = set()
        for r in noise_rows:
            if r["metric"] != "p50":
                continue
            seen.add((r["base"], r["other"]))
            md.append("- **%s / %s** : p50 ×%s médian, IC95 [%s ; %s], min %s, max %s, ±%s %% "
                      "(demi-étendue), n=%d." % (
                          r["other"], r["base"], fmt_ratio(r["median"]),
                          fmt_ratio(r["ci_lo"]), fmt_ratio(r["ci_hi"]),
                          fmt_ratio(r["min"]), fmt_ratio(r["max"]),
                          fmt(r["half_span_pct"], 1) if r["half_span_pct"] is not None else "—",
                          r["n"]))
        for r in noise_rows:
            if r["metric"] == "p50" and (r["base"], r["other"]) in seen:
                continue
            md.append("- %s / %s (%s) : ×%s médian, min %s, max %s." % (
                r["other"], r["base"], r["metric"], fmt_ratio(r["median"]),
                fmt_ratio(r["min"]), fmt_ratio(r["max"])))
    md.append("")
    md.append("Fichiers : `ab_summary.csv`, `ab_reps.csv`, `noise.csv`, "
              "`runs/*.csv`, `runs/*.log`.")
    md.append("")
    text = "\n".join(md)
    with open(os.path.join(out, "ab.md"), "w", encoding="utf-8") as f:
        f.write(text + "\n")
    print(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
