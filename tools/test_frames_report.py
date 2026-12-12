#!/usr/bin/env python3
"""Tests de tools/frames_report.py sur un frames.bin synthétique.

Aucun chiffre réel : records GFRM1 fabriqués de tailles connues (12 images,
une frontière de remise à zéro des Stats, une queue partielle de 10 octets).
Fichier tronqué (1 enregistrement, queue partielle seule, NaN) : refus
propre exit 2, jamais de traceback.
Lancée : python3 tools/test_frames_report.py
Sortie : PASS/FAIL par cas, exit 1 si un cas échoue.
"""
import json
import math
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "frames_report.py")
REC = struct.Struct("<d12f6I")
assert REC.size == 80, REC.size

# (t, gap, draw, tex, vertices, indices, bind, record, copy, complete,
#  present, fence, gpu, draws, skipped, uploads, upload_kb, pipelines, copies)
ROWS = [
    (10.00, 16.7, 5.0, 1.0, 1.5, 0.5, 0.3, 0.2, 0.4, 0.1, 0.8, 0.0, 0.0, 3000, 0, 12, 30, 0, 0),
    (10.02, 20.0, 6.0, 1.5, 1.8, 0.6, 0.4, 0.2, 0.5, 0.1, 0.9, 0.0, 0.0, 3100, 0, 15, 40, 1, 1),
    (10.04, 33.4, 8.0, 2.0, 2.0, 0.8, 0.5, 0.3, 0.6, 0.1, 1.0, 0.0, 0.0, 3200, 0, 18, 50, 0, 2),
    (10.07, 40.0, 10.0, 3.0, 3.0, 1.0, 0.6, 0.4, 0.7, 0.2, 1.5, 0.0, 0.0, 3300, 1, 200, 500, 5, 10),
    (10.11, 55.0, 12.0, 4.0, 3.5, 1.2, 0.7, 0.5, 0.8, 0.2, 2.0, 0.0, 0.0, 3400, 0, 25, 60, 2, 3),
    (10.17, 60.0, 14.0, 4.5, 4.0, 1.4, 0.8, 0.6, 0.9, 0.3, 2.5, 0.0, 0.0, 3500, 2, 30, 70, 0, 4),
    # reset_boundary : valeurs débordées, doit être exclue des stats draw/tops.
    (10.23, 16.7, 9.0e13, 1.0, 1.0, 1.0, 0.5, 0.5, 0.5, 0.1, 1.0, 0.0, 0.0, 2000, 0, 4294967290, 4294967290, 3, 4294967290),
    (10.25, 80.0, 20.0, 5.0, 5.0, 2.0, 1.0, 0.8, 1.0, 0.4, 3.0, 90.0, 0.0, 4000, 5, 250, 800, 8, 15),
    (10.33, 45.0, 9.0, 2.5, 2.2, 0.9, 0.5, 0.3, 0.6, 0.1, 1.2, 0.0, 45.0, 3050, 0, 20, 45, 1, 2),
    (10.37, 50.0, 9.5, 2.6, 2.3, 1.0, 0.6, 0.4, 0.7, 0.1, 4.0, 0.0, 0.0, 3150, 1, 22, 48, 0, 2),
    (10.42, 16.7, 4.0, 0.8, 1.2, 0.4, 0.2, 0.1, 0.3, 0.1, 0.6, 0.0, 0.0, 2900, 0, 10, 25, 0, 0),
    (10.44, 25.0, 7.0, 1.8, 1.9, 0.7, 0.4, 0.2, 0.5, 0.1, 1.1, 0.0, 0.0, 3250, 0, 16, 42, 1, 1),
]
TAIL = b"\xde\xad" * 5  # 10 octets : queue partielle


def build(path):
    with open(path, "wb") as f:
        f.write(b"GFRM1\x00\x00\x00")
        for r in ROWS:
            f.write(REC.pack(*r))
        f.write(TAIL)


def close(a, b, tol=1e-6):
    return a is not None and abs(a - b) <= tol


def percentile_ref(vals, p):
    s = sorted(vals)
    rank = (p / 100.0) * (len(s) - 1)
    lo = int(rank)
    hi = min(lo + 1, len(s) - 1)
    return s[lo] + (s[hi] - s[lo]) * (rank - lo)


def main():
    fails = []

    def check(name, cond, detail=""):
        print("%s %s %s" % ("PASS" if cond else "FAIL", name, detail))
        if not cond:
            fails.append(name)

    with tempfile.TemporaryDirectory() as td:
        binp = os.path.join(td, "frames.bin")
        jp = os.path.join(td, "r.json")
        mp = os.path.join(td, "r.md")
        cp = os.path.join(td, "r.csv")
        build(binp)
        r = subprocess.run([sys.executable, TOOL, binp, "--json", jp,
                            "--markdown", mp, "--csv", cp, "--top", "5"],
                           capture_output=True, text=True)
        check("exit0", r.returncode == 0, r.stderr[-300:])
        rep = json.load(open(jp))
        gaps = [row[1] for row in ROWS]
        clean_draws = [row[2] for i, row in enumerate(ROWS) if i != 6]
        check("meta.n_records", rep["meta"]["n_records"] == 12, str(rep["meta"]))
        check("meta.partial", rep["meta"]["partial_tail_bytes"] == 10)
        check("meta.reset", rep["meta"]["reset_boundary_records"] == 1)
        check("gap.median", close(rep["gap_stats"]["median"], percentile_ref(gaps, 50)))
        check("gap.p95", close(rep["gap_stats"]["p95"], percentile_ref(gaps, 95)))
        check("gap.p99", close(rep["gap_stats"]["p99"], percentile_ref(gaps, 99)))
        check("gap.max", rep["gap_stats"]["max"] == 80.0)
        check("draw.n_excludes_reset", rep["draw_stats"]["n"] == 11)
        check("draw.median", close(rep["draw_stats"]["median"], percentile_ref(clean_draws, 50)))
        check("draw.max", rep["draw_stats"]["max"] == 20.0)
        b = rep["buckets"]
        check("buckets5", (b["lt_16_7"]["count"], b["16_7_to_33_4"]["count"],
                          b["33_4_to_50"]["count"], b["50_to_66_7"]["count"],
                          b["ge_66_7"]["count"]) == (0, 5, 3, 3, 1), str(b))
        check("buckets legacy", (b["le_33_4"]["count"], b["ge_50"]["count"]) == (5, 4), str(b))
        check("buckets.pct", close(b["le_33_4"]["pct"], 100.0 * 5 / 12, 0.01))
        check("slow_count", rep["slow_count"] == 6)  # gaps > 33,4 : 40,55,60,80,45,50
        slow = {f["idx"]: f for f in rep["slow_frames"]}
        check("slow_dominant",
              slow[7]["dominant"] == "fence" and slow[8]["dominant"] == "gpu"
              and slow[5]["dominant"] == "autre", str({k: v["dominant"] for k, v in slow.items()}))
        check("slow_reset_excluded_from_tops",
              all(e["idx"] != 6 for e in rep["tops"]["uploads"]))
        check("top_pipelines", rep["tops"]["pipelines"][0]["value"] == 8
              and rep["tops"]["pipelines"][0]["idx"] == 7)
        check("top_uploads", rep["tops"]["uploads"][0]["value"] == 250)
        check("warnings_zero_fields", any("fence" in w for w in rep["warnings"])
              and any("gpu" in w for w in rep["warnings"]), str(rep["warnings"]))
        check("warnings_partial", any("partielle" in w for w in rep["warnings"]))
        check("markdown_file", os.path.exists(mp) and "Histogramme" in open(mp).read())
        csv_lines = open(cp).read().strip().splitlines()
        check("csv_rows", len(csv_lines) == 13 and csv_lines[0].startswith("idx,t,gap"),
              csv_lines[0] if csv_lines else "")
        # corrélation gap/draw calculée à la main sur les 11 images propres
        xs = [row[1] for i, row in enumerate(ROWS) if i != 6]
        ys = [row[2] for i, row in enumerate(ROWS) if i != 6]
        mx, my = sum(xs) / len(xs), sum(ys) / len(ys)
        sxy = sum((x - mx) * (y - my) for x, y in zip(xs, ys))
        sxx = sum((x - mx) ** 2 for x in xs)
        syy = sum((y - my) ** 2 for y in ys)
        expect = round(sxy / math.sqrt(sxx * syy), 4)
        check("corr_gap_draw_value",
              close(rep["correlations"]["gap_draw"], expect, 1e-9),
              "attendu %r obtenu %r" % (expect, rep["correlations"]["gap_draw"]))
        check("corr_value_shape", -1.0 <= rep["correlations"]["gap_uploads"] <= 1.0)
        # --from/--to
        r2 = subprocess.run([sys.executable, TOOL, binp, "--json", jp,
                             "--from", "10.04", "--to", "10.25"],
                            capture_output=True, text=True)
        check("from_to_exit0", r2.returncode == 0, r2.stderr[-200:])
        rep2 = json.load(open(jp))
        check("from_to_count", rep2["meta"]["n_after_filter"] == 6,
              str(rep2["meta"]))
        # dossier contenant le fichier + magic absent
        r3 = subprocess.run([sys.executable, TOOL, td, "--json", jp],
                            capture_output=True, text=True)
        check("dir_arg", r3.returncode == 0, r3.stderr[-200:])
        bad = os.path.join(td, "bad.bin")
        open(bad, "wb").write(b"NOTFRM1!" + b"\x00" * 80)
        r4 = subprocess.run([sys.executable, TOOL, bad], capture_output=True, text=True)
        check("bad_magic_exit2", r4.returncode == 2)
        # Fichier tronqué : refus propre exit 2, aucun traceback.
        trunc_cases = {
            "tronque_magic_only": b"GFRM1\x00\x00\x00",
            "tronque_partial_only": b"GFRM1\x00\x00\x00" + b"\x00" * 40,
        }
        one = os.path.join(td, "one.bin")
        with open(one, "wb") as f:
            f.write(b"GFRM1\x00\x00\x00")
            f.write(REC.pack(*ROWS[0]))
        trunc_cases["tronque_one_record"] = open(one, "rb").read()
        nanp = os.path.join(td, "nan.bin")
        with open(nanp, "wb") as f:
            f.write(b"GFRM1\x00\x00\x00")
            badrow = list(ROWS[0])
            badrow[1] = float("nan")
            f.write(REC.pack(*badrow))
            f.write(REC.pack(*ROWS[1]))
        trunc_cases["tronque_nan_field"] = open(nanp, "rb").read()
        for name, data in trunc_cases.items():
            tp = os.path.join(td, name + ".bin")
            open(tp, "wb").write(data)
            r5 = subprocess.run([sys.executable, TOOL, tp],
                                capture_output=True, text=True)
            check(name + "_exit2_no_traceback",
                  r5.returncode == 2 and "Traceback" not in r5.stderr
                  and "erreur" in r5.stderr,
                  "rc=%d err=%s" % (r5.returncode, r5.stderr.strip()[:160]))

    print("FAILURES: %d" % len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
