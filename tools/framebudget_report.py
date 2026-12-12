#!/usr/bin/env python3
"""framebudget_report.py — lit les lignes framebudget d'un log de session.

Usage :
  python3 tools/framebudget_report.py <session/ps3base.log>
  python3 tools/framebudget_report.py <session/ps3base.log> --json

Champs (docs/perf/VARIANT-FRAMEBUDGET.md) : f draws draw_ms top1_ms top5_ms
submit_ms wait_ms vb total_ms ; resume framebudget-win: over265/over334/over50
+ parts draw/wait/submit sur les frames >26,5 ms.ms = us/1000).

Controles : draw+submit+wait == total (tolere l'arrondi d'affichage, 0,005 ms
par champ), top1 <= top5 <= draw, parts du resume coherentes avec les lignes.
"""
import json
import re
import sys

FRAME_RE = re.compile(
    r"framebudget: f=(\d+) draws=(\d+) draw_ms=([\d.]+) top1_ms=([\d.]+) "
    r"top5_ms=([\d.]+) submit_ms=([\d.]+) wait_ms=([\d.]+) vb=(\d+) total_ms=([\d.]+)")
WIN_RE = re.compile(
    r"framebudget-win: frames=(\d+) over265=(\d+) over334=(\d+) over50=(\d+) "
    r"over265_part draw=([\d.]+)% wait=([\d.]+)% submit=([\d.]+)%")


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
                                   total_ms=float(g[8])))
                continue
            w = WIN_RE.search(line)
            if w:
                g = w.groups()
                wins.append(dict(frames=int(g[0]), over265=int(g[1]),
                                 over334=int(g[2]), over50=int(g[3]),
                                 part_draw=float(g[4]), part_wait=float(g[5]),
                                 part_submit=float(g[6])))
    problems = []
    for fr in frames:
        resid = fr["draw_ms"] + fr["submit_ms"] + fr["wait_ms"] - fr["total_ms"]
        if abs(resid) > 0.02:
            problems.append("f=%d residu %.3f ms" % (fr["f"], resid))
        if not (fr["top1_ms"] <= fr["top5_ms"] + 1e-9 <= fr["draw_ms"] + 1e-9):
            problems.append("f=%d top1/top5/draw incoherents" % fr["f"])
    over = [fr for fr in frames if fr["total_ms"] > 26.5]
    if as_json:
        print(json.dumps({"frames": frames, "windows": wins,
                          "over265": len(over), "problems": problems},
                         ensure_ascii=False, indent=1))
        return
    print("frames lues : %d (fenetres : %d)" % (len(frames), len(wins)))
    for w in wins:
        print("win frames=%d over265=%d over334=%d over50=%d part draw=%.1f%% wait=%.1f%% submit=%.1f%%"
              % (w["frames"], w["over265"], w["over334"], w["over50"],
                 w["part_draw"], w["part_wait"], w["part_submit"]))
    print("frames >26,5 ms : %d" % len(over))
    for fr in over[:20]:
        print("  f=%d draws=%d draw=%.3f top1=%.3f top5=%.3f submit=%.3f wait=%.3f vb=%d total=%.3f"
              % (fr["f"], fr["draws"], fr["draw_ms"], fr["top1_ms"], fr["top5_ms"],
                 fr["submit_ms"], fr["wait_ms"], fr["vb"], fr["total_ms"]))
    for p in problems:
        print("PROBLEME: " + p)
    if problems:
        sys.exit(1)


if __name__ == "__main__":
    main()
