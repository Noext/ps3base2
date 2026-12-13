#!/usr/bin/env python3
"""Tests synthétiques de xbox-objective-gate.py — aucune console, aucun run.

Fabrique des frames.bin GFRM1 binaires (<d12f6I) + logs ps3base.log
synthétiques, puis vérifie le verdict du gate (exit + sortie) :

  parfaite (PASS), une image à 34 ms (FAIL index nommé), une à 52 ms
  (FAIL ≥50 index nommé), bord 33,41 ms (FAIL strict), frames.bin
  absent (refus), fenêtre < 300 images (refus), frametimeline non
  armée (PASS + avertissement), draws/flip divergent > 12 % (PASS +
  avertissement), faute en fenêtre conduite (FAIL), dérive p99
  > 10 % entre sessions (FAIL --two-sessions), --report.

Sortie style des tests shell du dépôt ; exit 1 si un échec.
"""

from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-objective-gate.py")
MAGIC = b"GFRM1\x00\x00\x00"
REC = struct.Struct("<d12f6I")  # t, gap, draw, tex=0..., draws...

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


def make_session(root, name, gaps, draws=100, armed=True, drive_gap=None,
                 drive_at=123, t_ly=10.0, with_r2=False):
    """Manche synthétique : gaps[i] à t = t_ly+5,2 + i*0,05 (fenêtre ly-).

    Fenêtre marche : ly- t=10 at=0.20 for=62 → [15,2 ; 72,2]. Avec r2 :
    injection t=100 at=1.20 for=62 → conduite [106,4 ; 163,2], records
    t = 106,4 + i*0,05, gap = drive_gap (défaut = gaps) sauf à drive_at.
    """
    d = os.path.join(root, name)
    os.makedirs(d)
    lines = ["I 1.000 [boot] build: id fixture-0001"]
    if armed:
        lines.append("I 2.000 [session] sessionframes armed: "
                     "frames.bin + frametimeline.csv, slowframe off")
    lines.append("I %.3f [16669] input: vpad file: ly- at 0.20s for 62.00s" % t_ly)
    if with_r2:
        lines.append("I 100.000 [16669] input: vpad file: r2 at 1.20s for 62.00s")
    with open(os.path.join(d, "ps3base.log"), "w") as fh:
        fh.write("\n".join(lines) + "\n")

    recs = []
    t0 = t_ly + 5.2
    for i, g in enumerate(gaps):
        recs.append((round(t0 + i * 0.05, 6), g, draws))
    if with_r2:
        for i, g in enumerate(gaps):
            gg = drive_gap if (drive_gap is not None and i == drive_at) else g
            recs.append((round(106.4 + i * 0.05, 6), gg, draws))
    blob = bytearray(MAGIC)
    for t, g, dw in recs:
        # tex..gpu à 0 : l'appariement GVBS1 échoue (t_flip=0) → GFRM1 seul
        blob += REC.pack(t, float(g), 1.0, 0.0, 0.0, 0.0, 0.0, 0.0,
                         0.0, 0.0, 0.0, 0.0, 0.0, int(dw), 0, 0, 0, 0, 0)
    with open(os.path.join(d, "frames.bin"), "wb") as fh:
        fh.write(bytes(blob))
    return d


def run_gate(*args):
    p = subprocess.run([sys.executable, TOOL] + list(args),
                       capture_output=True, text=True, timeout=120)
    return p.returncode, p.stdout + p.stderr


def main():
    base = tempfile.mkdtemp(prefix="objective-gate-test-")
    try:
        base_gaps = [20.0] * 400

        # 1 — parfaite → PASS
        d = make_session(base, "parfaite", base_gaps)
        rc, out = run_gate(d)
        check("parfaite PASS (exit 0)", rc == 0 and "xbox-objective-gate : PASS" in out, out)
        check("parfaite : 0 fautive", "≥33,4: 0" in out, out)

        # 2 — une image à 34 ms → FAIL, index nommé
        gaps = list(base_gaps); gaps[123] = 34.0
        d = make_session(base, "une-34", gaps)
        rc, out = run_gate(d)
        check("34 ms FAIL (exit 1)", rc == 1 and "xbox-objective-gate : FAIL" in out, out)
        check("34 ms : index 123 nommé", "#123 (abs 123" in out, out)
        check("34 ms : >33,4 = 1", ">33,4: 1" in out, out)

        # 3 — une image à 52 ms → FAIL, index + ≥50 nommé
        gaps = list(base_gaps); gaps[200] = 52.0
        d = make_session(base, "une-52", gaps)
        rc, out = run_gate(d)
        check("52 ms FAIL (exit 1)", rc == 1, out)
        check("52 ms : index 200 nommé", "#200 (abs 200" in out, out)
        check("52 ms : ≥50 = 1", "≥50: 1" in out, out)

        # 4 — bord strict : 33,41 ms → FAIL (seuil objectif strict)
        gaps = list(base_gaps); gaps[7] = 33.41
        d = make_session(base, "bord-3341", gaps)
        rc, out = run_gate(d)
        check("33,41 ms FAIL (strict ≥33,4)", rc == 1 and "#7 (abs 7" in out, out)

        # 5 — frames.bin absent → refus, jamais PASS
        d = make_session(base, "sans-frames", base_gaps)
        os.remove(os.path.join(d, "frames.bin"))
        rc, out = run_gate(d)
        check("frames.bin absent FAIL (exit 1)", rc == 1 and "FAIL" in out, out)
        check("frames.bin absent : raison citée", "frames.bin absent" in out, out)

        # 6 — fenêtre incomplète (< 300 images) → refus
        d = make_session(base, "courte", [20.0] * 100)
        rc, out = run_gate(d)
        check("<300 images FAIL", rc == 1 and "incomplète" in out, out)

        # 7 — frametimeline non armée → PASS + avertissement (pas d'invalidation)
        d = make_session(base, "non-armee", base_gaps, armed=False)
        rc, out = run_gate(d)
        check("non armée PASS malgré tout", rc == 0, out)
        check("non armée : avertissement", "frametimeline non armée" in out, out)

        # 8 — draws/flip divergent > 12 % entre sessions → avertissement, PASS inchangé
        d1 = make_session(base, "draws-a", base_gaps, draws=100)
        d2 = make_session(base, "draws-b", base_gaps, draws=130)
        rc, out = run_gate("--two-sessions", d1, d2)
        check("draws/flip divergent : PASS inchangé", rc == 0 and "PASS" in out, out)
        check("draws/flip divergent : avertissement",
              "draws/flip divergent" in out and ">12 %" in out, out)

        # 9 — faute en fenêtre conduite → FAIL conduite, index de la fenêtre nommé
        d = make_session(base, "conduite-faute", base_gaps, with_r2=True,
                         drive_gap=40.0, drive_at=50)
        rc, out = run_gate(d)
        check("conduite fautive FAIL", rc == 1, out)
        check("conduite : raison + index fenêtre 50",
              "conduite" in out and "#50 (abs 450" in out, out)

        # 10 — dérive p99 > 10 % entre sessions parfaites → FAIL --two-sessions
        d1 = make_session(base, "derive-a", [20.0] * 400)
        d2 = make_session(base, "derive-b", [25.0] * 400)
        rc, out = run_gate("--two-sessions", d1, d2)
        check("dérive p99 >10 % FAIL", rc == 1 and "dérive p99" in out, out)
        rc, out = run_gate(d1)
        check("session seule à 20 ms PASS", rc == 0, out)

        # 11 — --report : tableau par session
        d = make_session(base, "rapport", base_gaps)
        rc, out = run_gate("--report", d)
        check("--report tableau", rc == 0 and "| Session | Fenêtre |" in out
              and "p99.9 (ms)" in out and "100" in out, out)

        # 12 — --json structuré
        rc, out = run_gate("--json", d)
        ok12 = False
        try:
            import json
            payload = json.loads(out)
            ok12 = (payload.get("verdict") == "PASS"
                    and payload["sessions"][0]["windows"]["marche"]["n_images"] == 400)
        except Exception:
            ok12 = False
        check("--json PASS + fenêtre marche", ok12 and rc == 0, out)
    finally:
        import shutil
        shutil.rmtree(base, ignore_errors=True)

    print("tests objective-gate: %s cas, %s échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
