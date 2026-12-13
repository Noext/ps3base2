#!/usr/bin/env python3
"""Tests synthétiques de xbox-usleep-report.py — aucune console, aucun run.

Fabrique des journaux `usleep:` puis vérifie : agrégation par (thr, lr) sur
plusieurs lignes, surcoût cumulé et tri, top N, dérivation de over_med,
verdict « notre usleep dort plus que demandé » (term req 1000 / got 1400),
« le jeu dort trop », « mixte », refus (< 3 entrées, totaux absents, journal
vide), fichier absent, sortie JSON et --top.

Sortie style dépôt ; exit 1 si un échec. Stdlib uniquement.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-usleep-report.py")

VERDICT_OUR = "notre usleep dort plus que demandé"
VERDICT_GAME = "usleep honore la demande, le jeu dort trop"
VERDICT_MIXED = "mixte"
VERDICT_NA = "indéterminé"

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


def run(*args):
    p = subprocess.run([sys.executable, TOOL, *args], capture_output=True, text=True)
    return p.returncode, p.stdout, p.stderr


def write(root, name, lines):
    path = os.path.join(root, name)
    with open(path, "w") as fh:
        fh.write("\n".join(lines) + "\n")
    return path


def fixt_our(root):
    # 3 threads, term à 1000 → 1400 ; term en deux lignes (agrégation).
    return write(root, "our.log", [
        "I 12.001 [boot] build: usleep fixture",
        "usleep: lr=0x0001a71c thr=term n=800 req_med_us=1000 got_med_us=1400 over_med_us=400 over_max_us=4200",
        "usleep: lr=0x00550c18 thr=main n=500 req_med_us=16666 got_med_us=16700 over_med_us=34 over_max_us=900",
        "usleep: lr=0x0008b220 thr=audio n=300 req_med_us=5000 got_med_us=5060 over_med_us=60 over_max_us=700",
        "usleep: lr=0x0001a71c thr=term n=400 req_med_us=1000 got_med_us=1400 over_med_us=400 over_max_us=3800",
        "usleep: total n=2000 req_sum_us=11033000 got_sum_us=11388000 over_sum_us=515000",
    ])


def fixt_game(root):
    return write(root, "game.log", [
        "usleep: lr=0x1000 thr=main n=500 req_med_us=16666 got_med_us=16680 over_med_us=14 over_max_us=300",
        "usleep: lr=0x2000 thr=audio n=300 req_med_us=5000 got_med_us=5020 over_med_us=20 over_max_us=200",
        "usleep: lr=0x3000 thr=term n=400 req_med_us=1000 got_med_us=1030 over_med_us=30 over_max_us=400",
        "usleep: total n=1200 req_sum_us=10333000 got_sum_us=10405000 over_sum_us=25000",
    ])


def fixt_mixed(root):
    return write(root, "mixed.log", [
        "usleep: lr=0x1000 thr=main n=500 req_med_us=16666 got_med_us=16680 over_med_us=14 over_max_us=300",
        "usleep: lr=0x2000 thr=audio n=300 req_med_us=5000 got_med_us=5070 over_med_us=70 over_max_us=200",
        "usleep: lr=0x3000 thr=term n=400 req_med_us=1000 got_med_us=1150 over_med_us=150 over_max_us=900",
        "usleep: total n=1200 req_sum_us=10333000 got_sum_us=10393000 over_sum_us=33000",
    ])


def main():
    with tempfile.TemporaryDirectory(prefix="usleep-report-") as root:
        # 1. cas nominal : term dort 40 % de trop ⇒ notre usleep est en cause.
        rc, out, err = run(fixt_our(root))
        check("verdict notre usleep sur term 1000/1400", rc == 0 and VERDICT_OUR in out, err)
        check("term en tête (surcoût 480 ms)", "term" in out.splitlines()[1]
              and "480.0" in out.splitlines()[1], out)
        check("agrégation n=1200 sur deux lignes", "1200" in out.splitlines()[1], out)
        check("totaux et ratio global affichés", "ratio global got_sum/req_sum = 1.032" in out, out)
        check("totaux n/req/got", "n=2000 req_sum=11033000 µs got_sum=11388000 µs" in out, out)

        # 2. over_med absent ⇒ dérivé got − req.
        path = write(root, "derive.log", [
            "usleep: lr=0x1 thr=a n=10 req_med_us=1000 got_med_us=1200 over_max_us=500",
            "usleep: lr=0x2 thr=b n=10 req_med_us=1000 got_med_us=1050",
            "usleep: lr=0x3 thr=c n=10 req_med_us=1000 got_med_us=1000",
            "usleep: total n=30 req_sum_us=30000 got_sum_us=32500 over_sum_us=2500",
        ])
        rc, out, err = run("--json", path)
        try:
            data = json.loads(out)
        except json.JSONDecodeError:
            data = {}
        row = next((r for r in data.get("entries", []) if r["thr"] == "a"), {})
        check("over_med dérivé = got − req", row.get("over_med") == 200, out)

        # 3. jeu dort trop.
        rc, out, err = run(fixt_game(root))
        check("verdict jeu dort trop", rc == 0 and VERDICT_GAME in out, out)

        # 4. mixte (term 1,15).
        rc, out, err = run(fixt_mixed(root))
        check("verdict mixte", rc == 0 and VERDICT_MIXED in out, out)

        # 5. refus : 2 entrées distinctes.
        path = write(root, "two.log", [
            "usleep: lr=0x1 thr=a n=10 req_med_us=1000 got_med_us=1000 over_med_us=0",
            "usleep: lr=0x2 thr=b n=10 req_med_us=1000 got_med_us=1000 over_med_us=0",
            "usleep: total n=20 req_sum_us=20000 got_sum_us=20000 over_sum_us=0",
        ])
        rc, out, err = run(path)
        check("refus < 3 entrées (exit 3)", rc == 3 and VERDICT_NA in out, out)

        # 6. refus : totaux absents.
        path = write(root, "nototal.log", [
            "usleep: lr=0x1 thr=a n=10 req_med_us=1000 got_med_us=1000 over_med_us=0",
            "usleep: lr=0x2 thr=b n=10 req_med_us=1000 got_med_us=1000 over_med_us=0",
            "usleep: lr=0x3 thr=c n=10 req_med_us=1000 got_med_us=1000 over_med_us=0",
        ])
        rc, out, err = run(path)
        check("refus totaux absents (exit 3)", rc == 3 and VERDICT_NA in out
              and "ABSENTS" in out, out)

        # 7. journal sans ligne usleep.
        path = write(root, "empty.log", ["I 1.0 boot", "rien ici"])
        rc, out, err = run(path)
        check("journal vide ⇒ indéterminé", rc == 3 and "aucune ligne `usleep:`" in out, out)

        # 8. fichier absent.
        rc, out, err = run(os.path.join(root, "nope.log"))
        check("fichier absent ⇒ exit 1", rc == 1 and "absent" in err, err)

        # 9. --top 1 tronque et signale les autres.
        rc, out, err = run("--top", "1", fixt_our(root))
        rows = [l for l in out.splitlines() if l.startswith("term ") or l.startswith("main ")
                or l.startswith("audio ")]
        check("--top 1", rc == 0 and len(rows) == 1
              and "2 autre(s) entrée(s)" in out, out)

        # 10. JSON : clés attendues.
        rc, out, err = run("--json", fixt_our(root))
        try:
            data = json.loads(out)
        except json.JSONDecodeError:
            data = {}
        check("json verdict + ratio_global",
              data.get("verdict") == VERDICT_OUR
              and abs(data.get("ratio_global", 0) - 1.0322) < 0.01, out)

    print("%d cas, %d échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    raise SystemExit(main())
