#!/usr/bin/env python3
"""framebudget_report.py — lit les lignes framebudget d'un log de session.

Usage :
  python3 tools/framebudget_report.py <session/ps3base.log>
  python3 tools/framebudget_report.py <session/ps3base.log> --json

Champs (docs/perf/VARIANT-FRAMEBUDGET.md + VARIANT-FRAMEBUDGET-WTEX.md) :
f draws draw_ms top1_ms top5_ms submit_ms wait_ms vb total_ms wtex wbytes
texcrea evict ; resume framebudget-win: over265/over334/over50
+ parts draw/wait/submit sur les frames >26,5 ms + wtex/wbytes/texcrea/evict
(totaux fenetre) et over_wtex/over_wbytes/over_texcrea/over_evict (sommes
sur les seules frames >26,5 ms). ms = us/1000.

Controles : draw+submit+wait == total (tolere l'arrondi d'affichage, 0,005 ms
par champ), top1 <= top5 <= draw, cumuls fenetre coherents avec les lignes
(totaux et sous-totaux over265), correlation wtex/wbytes <-> total_ms.
"""
import json
import re
import sys

FRAME_RE = re.compile(
    r"framebudget: f=(\d+) draws=(\d+) draw_ms=([\d.]+) top1_ms=([\d.]+) "
    r"top5_ms=([\d.]+) submit_ms=([\d.]+) wait_ms=([\d.]+) vb=(\d+) total_ms=([\d.]+) "
    r"wtex=(\d+) wbytes=(\d+) texcrea=(\d+) evict=(\d+)")
WIN_RE = re.compile(
    r"framebudget-win: frames=(\d+) over265=(\d+) over334=(\d+) over50=(\d+) "
    r"over265_part draw=([\d.]+)% wait=([\d.]+)% submit=([\d.]+)% "
    r"wtex=(\d+) wbytes=(\d+) texcrea=(\d+) evict=(\d+) "
    r"over_wtex=(\d+) over_wbytes=(\d+) over_texcrea=(\d+) over_evict=(\d+)")


def main():
    if len(sys.argv) < 2:
        sys.exit("usage: framebudget_report.py <log> [--json]")
    path = sys.argv[1]
    as_json = "--json" in sys.argv
    frames, wins = [], []
    with open(path, encoding="utf-8", errors="replace") as fh:
        for line in fh:
            m = FRAME_RE.search(line)
            if m:
                g = m.groups()
                frames.append(dict(f=int(g[0]), draws=int(g[1]),
                                   draw_ms=float(g[2]), top1_ms=float(g[3]),
                                   top5_ms=float(g[4]), submit_ms=float(g[5]),
                                   wait_ms=float(g[6]), vb=int(g[7]),
                                   total_ms=float(g[8]), wtex=int(g[9]),
                                   wbytes=int(g[10]), texcrea=int(g[11]),
                                   evict=int(g[12])))
                continue
            w = WIN_RE.search(line)
            if w:
                g = w.groups()
                wins.append(dict(frames=int(g[0]), over265=int(g[1]),
                                 over334=int(g[2]), over50=int(g[3]),
                                 part_draw=float(g[4]), part_wait=float(g[5]),
                                 part_submit=float(g[6]),
                                 wtex=int(g[7]), wbytes=int(g[8]),
                                 texcrea=int(g[9]), evict=int(g[10]),
                                 over_wtex=int(g[11]), over_wbytes=int(g[12]),
                                 over_texcrea=int(g[13]), over_evict=int(g[14])))
    problems = []
    for fr in frames:
        resid = fr["draw_ms"] + fr["submit_ms"] + fr["wait_ms"] - fr["total_ms"]
        if abs(resid) > 0.02:
            problems.append("f=%d residu %.3f ms" % (fr["f"], resid))
        if not (fr["top1_ms"] <= fr["top5_ms"] + 1e-9 <= fr["draw_ms"] + 1e-9):
            problems.append("f=%d top1/top5/draw incoherents" % fr["f"])
    over = [fr for fr in frames if fr["total_ms"] > 26.5]
    # Correlation fenetre: les totaux du resume doivent egaler la somme des
    # deltas par frame (tolere une fenetre tronquee en fin de log via --json).
    wi = 0
    for w in wins:
        chunk = frames[wi:wi + w["frames"]]
        if len(chunk) == w["frames"]:
            for k in ("wtex", "wbytes", "texcrea", "evict"):
                if sum(fr[k] for fr in chunk) != w[k]:
                    problems.append("win %d: somme %s lignes != resume" % (wi // 60, k))
            oc = [fr for fr in chunk if fr["total_ms"] > 26.5]
            for k in ("wtex", "wbytes", "texcrea", "evict"):
                if sum(fr[k] for fr in oc) != w["over_" + k]:
                    problems.append("win %d: somme over %s lignes != resume" % (wi // 60, k))
        wi += w["frames"]
    # Correlation image par image (affiche dans le resume texte).
    corr = None
    if len(frames) >= 2:
        def _mean(xs):
            return sum(xs) / len(xs)
        mt = _mean([fr["total_ms"] for fr in frames])
        mw = _mean([fr["wtex"] for fr in frames])
        mb = _mean([fr["wbytes"] for fr in frames])
        cov_w = sum((fr["total_ms"] - mt) * (fr["wtex"] - mw) for fr in frames)
        cov_b = sum((fr["total_ms"] - mt) * (fr["wbytes"] - mb) for fr in frames)
        var_t = sum((fr["total_ms"] - mt) ** 2 for fr in frames)
        var_w = sum((fr["wtex"] - mw) ** 2 for fr in frames)
        var_b = sum((fr["wbytes"] - mb) ** 2 for fr in frames)
        def _r(cov, va, vb):
            d = (va * vb) ** 0.5
            return cov / d if d else 0.0
        corr = dict(r_total_wtex=_r(cov_w, var_t, var_w),
                    r_total_wbytes=_r(cov_b, var_t, var_b),
                    mean_total_ms=mt, mean_wtex=mw, mean_wbytes=mb,
                    top_wbytes_frame=(max(frames, key=lambda fr: fr["wbytes"])["f"]
                                      if frames else None))
    if as_json:
        print(json.dumps({"frames": frames, "windows": wins,
                          "over265": len(over), "problems": problems,
                          "correlation": corr},
                         ensure_ascii=False, indent=1))
        return
    print("frames lues : %d (fenetres : %d)" % (len(frames), len(wins)))
    for w in wins:
        print("win frames=%d over265=%d over334=%d over50=%d part draw=%.1f%% wait=%.1f%% submit=%.1f%% wtex=%d wbytes=%d texcrea=%d evict=%d over_wtex=%d over_wbytes=%d over_texcrea=%d over_evict=%d"
              % (w["frames"], w["over265"], w["over334"], w["over50"],
                 w["part_draw"], w["part_wait"], w["part_submit"],
                 w["wtex"], w["wbytes"], w["texcrea"], w["evict"],
                 w["over_wtex"], w["over_wbytes"], w["over_texcrea"], w["over_evict"]))
    if corr is not None:
        print("correlation total_ms<->wtex r=%.3f ; total_ms<->wbytes r=%.3f "
              "(moyennes %.3f ms / %.1f wtex / %.0f o)"
              % (corr["r_total_wtex"], corr["r_total_wbytes"],
                 corr["mean_total_ms"], corr["mean_wtex"], corr["mean_wbytes"]))
    print("frames >26,5 ms : %d" % len(over))
    for fr in over[:20]:
        print("  f=%d draws=%d draw=%.3f top1=%.3f top5=%.3f submit=%.3f wait=%.3f vb=%d total=%.3f wtex=%d wbytes=%d texcrea=%d evict=%d"
              % (fr["f"], fr["draws"], fr["draw_ms"], fr["top1_ms"], fr["top5_ms"],
                 fr["submit_ms"], fr["wait_ms"], fr["vb"], fr["total_ms"],
                 fr["wtex"], fr["wbytes"], fr["texcrea"], fr["evict"]))
    for p in problems:
        print("PROBLEME: " + p)
    if problems:
        sys.exit(1)


if __name__ == "__main__":
    main()
