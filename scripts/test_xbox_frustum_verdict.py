#!/usr/bin/env python3
"""Tests synthétiques de xbox-frustum-verdict.py — aucune console, aucun run."""

from __future__ import annotations

import json
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-frustum-verdict.py")
MAGIC = b"GFRM1\x00\x00\x00"
GFRM = struct.Struct("<d12f6I")
GVBS = struct.Struct("<4q3q2Q2I")
VB_MS = 1000.0 / 60.0

CASES = 0
FAILS = 0


def check(name, ok, detail=""):
    global CASES, FAILS
    CASES += 1
    if ok:
        print("ok %s - %s" % (CASES, name))
    else:
        FAILS += 1
        print("FAIL %s - %s %s" % (CASES, name, detail), file=sys.stderr)


def run_tool(args):
    p = subprocess.run([sys.executable, TOOL] + list(args),
                       capture_output=True, timeout=300)
    return p.returncode, p.stdout.decode("utf-8", "replace")


def fc_line(t, tested, skipped, skipped_state=0, vp_nonaffine=0, us=0,
            planes=(0, 0, 0, 0, 0, 0)):
    return ("I   %.6f [ 6728] frustumcull: tested=%d skipped=%d "
            "skipped_state=%d vp_nonaffine=%d us=%d "
            "planes=x+:%d x-:%d y+:%d y-:%d z+:%d z-:%d"
            % (t, tested, skipped, skipped_state, vp_nonaffine, us, *planes))


def write_frames_bin(path, rows, paired=True):
    out = bytearray(MAGIC)
    for (t, gap, draw_ms, draws, nb) in rows:
        out += GFRM.pack(float(t), float(gap), float(draw_ms), 0.0, 0.0, 0.0,
                         0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, int(draws), 0, 0, 0, 0, 0)
        if paired:
            out += GVBS.pack(int(t * 1e9), 0, 0, int(t * 1e9), 0, 0, 0,
                             int(nb if nb is not None else 2), 1000, 0, 0)
    with open(path, "wb") as fh:
        fh.write(bytes(out))


def write_leg(root, name, fc_rows, vb_list, draw_ms=20.0, draws=1000):
    leg = os.path.join(root, name)
    os.makedirs(leg, exist_ok=True)
    rows = []
    for i, vb in enumerate(vb_list):
        rows.append((16.0 + 0.28 * i, vb * VB_MS, draw_ms,
                     int(draws) + (i % 5) * 10, vb))
    write_frames_bin(os.path.join(leg, "frames.bin"), rows, paired=True)
    lines = ["I   10.000000 [ 100] input: vpad file: ly- at 0.20s for 62.00s"]
    for (t, tested, skipped, sstate, vp, us) in fc_rows:
        lines.append(fc_line(t, tested, skipped, sstate, vp, us,
                             planes=(skipped, 0, 0, 0, 0, 0)))
    for i, vb in enumerate(vb_list):
        lines.append(
            "I   %.6f [ 200] wgpu: framebudget: f=%d draws=%d draw_ms=%.3f "
            "top1_ms=1.000 top5_ms=1.000 submit_ms=0.100 wait_ms=1.000 vb=%d "
            "total_ms=%.3f" % (rows[i][0], i, rows[i][3], draw_ms, vb, vb * VB_MS))
    with open(os.path.join(leg, "ps3base.log"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")
    return leg


def main():
    with tempfile.TemporaryDirectory() as tmp:
        # 1) Levier actif : ≥10 % sur ≥3 fenêtres, us/tested ≤ 1 µs.
        #    ON : tested=60000, skipped=9000 (15 %), us=30000 (0,5 µs/tested)
        #    3 fenêtres actives + 1 faible (5 %) → poolé ≥10 %, verdict actif.
        root = os.path.join(tmp, "s_actif")
        os.makedirs(root)
        vb_a = [2] * 100 + [3] * 100
        vb_b = [2] * 160 + [3] * 40
        fc_on = [(20.0, 60000, 9000, 100, 50, 30000),
                 (21.0, 60000, 9000, 100, 50, 30000),
                 (22.0, 60000, 9000, 100, 50, 30000),
                 (23.0, 60000, 3000, 100, 50, 30000)]
        write_leg(root, "A", [], vb_a)
        write_leg(root, "B", fc_on, vb_b)
        rc, out = run_tool([root, "--bootstrap", "200"])
        check("levier actif (≥10 % sur ≥3 fenêtres)",
              "verdict frustumcull : levier actif" in out
              and "attendu on" in out and "15.00 %" in out, out)
        check("comparaison ON vs OFF déléguée (ajustés + Δ draw)",
              "ajusté@" in out and "Δ draw B−A" in out, out)
        rc, out = run_tool([root, "--bootstrap", "200", "--json"])
        try:
            doc = json.loads(out)
            pool = doc["bras"]["B"]["pool"]
            ok = (doc["verdict"] == "levier actif"
                  and pool["fenetres_actives"] == 3
                  and pool["skipped_pct"] == 12.5
                  and pool["us_per_tested"] == 0.5
                  and abs(pool["us_ms_per_image"] - 0.5) < 1e-9
                  and doc["comparison"]["adjusted"] is not None
                  and doc["comparison"]["delta_draw"]["delta_mean"] is not None)
        except Exception:
            ok = False
        check("--json actif cohérent (pool, µs/tested, ms/image)",
              ok, out[:2000])

        # 2) Inactif : skipped/tested poolé < 5 %
        root2 = os.path.join(tmp, "s_inactif")
        os.makedirs(root2)
        fc_faible = [(20.0, 60000, 1200, 0, 0, 12000),
                     (21.0, 60000, 1200, 0, 0, 12000)]
        write_leg(root2, "A", [], vb_a)
        write_leg(root2, "B", fc_faible, vb_b)
        rc, out = run_tool([root2, "--bootstrap", "200"])
        check("inactif (poolé < 5 %)",
              "verdict frustumcull : inactif" in out, out)

        # 3) Coût prohibitif : us/tested > 1 µs (prioritaire sur actif)
        root3 = os.path.join(tmp, "s_cout")
        os.makedirs(root3)
        fc_cher = [(20.0, 60000, 9000, 0, 0, 120000),
                   (21.0, 60000, 9000, 0, 0, 120000),
                   (22.0, 60000, 9000, 0, 0, 120000)]
        write_leg(root3, "A", [], vb_a)
        write_leg(root3, "B", fc_cher, vb_b)
        rc, out = run_tool([root3, "--bootstrap", "200"])
        check("coût prohibitif (us/tested = 2 µs > 1 µs)",
              "verdict frustumcull : coût prohibitif" in out, out)

        # 4) Invalide : tested=0 partout (sentinelle/env non pris)
        root4 = os.path.join(tmp, "s_invalide")
        os.makedirs(root4)
        fc_zero = [(20.0, 0, 0, 0, 0, 0), (21.0, 0, 0, 0, 0, 0)]
        write_leg(root4, "A", [], vb_a)
        write_leg(root4, "B", fc_zero, vb_b)
        rc, out = run_tool([root4, "--bootstrap", "200"])
        check("invalide tested=0 (sentinelle/env non pris)",
              "verdict frustumcull : invalide" in out, out)

        # 5) OFF pollué : lignes en bras OFF (A) → invalide sur A, verdict global sur B
        root5 = os.path.join(tmp, "s_off")
        os.makedirs(root5)
        write_leg(root5, "A", [(20.0, 60000, 600, 0, 0, 6000)], vb_a)
        write_leg(root5, "B", fc_faible, vb_b)
        rc, out = run_tool([root5, "--bootstrap", "200", "--json"])
        try:
            doc = json.loads(out)
            ok = (doc["bras"]["A"]["verdict"].startswith("invalide")
                  and doc["bras"]["B"]["verdict"] == "inactif")
        except Exception:
            ok = False
        check("bras OFF avec compteurs -> invalide (variable résiduelle)",
              ok, out[:2000])

        # 6) --log nus : comparaison n/a, verdict compteurs seul
        logp = os.path.join(tmp, "on.log")
        with open(logp, "w", encoding="utf-8") as fh:
            fh.write("\n".join(fc_line(20.0 + i, 60000, 9000, 0, 0, 30000)
                                 for i in range(3)) + "\n")
        rc, out = run_tool(["--log", logp, "--leg", "B"])
        check("--log nus -> levier actif, comparaison n/a",
              "levier actif" in out and "comparaison" in out, out)

        # 7) Session absente -> invalide, pas de traceback
        rc, out = run_tool([os.path.join(tmp, "absente")])
        check("session absente -> invalide sans traceback",
              "Traceback" not in out and "invalide" in out, out)

    print("test_xbox_frustum_verdict : %d cas, %d échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
