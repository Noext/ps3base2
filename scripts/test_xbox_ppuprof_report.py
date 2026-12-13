#!/usr/bin/env python3
"""Tests synthétiques de xbox-ppuprof-report.py — aucun run, aucune console.

Fixture réaliste : deux fenêtres de 60 s (samples=60000), jeu dominant,
une fonction à 30 % (suspect) ; plus une fenêtre de classes d'adresses
(drivers, runtime, inconnu), une d'attente dominante, un cas vide et la
nommage par --symbols. Vérifie parts pondérées, classes, verdict et codes
de sortie. Exit 1 si un échec.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-ppuprof-report.py")

CASES = 0
FAILS = 0

GAME_LOG = (
    "[00:01] ppuprof: samples=60000 inv_pure=71.2 syscall=28.8 "
    "top=0x001a71c:31.0,0x002a9168:18.0,0x00184500:14.0,"
    "0x3000abcd:20.0,0x30001234:8.0\n"
    "[00:02] ppuprof: samples=60000 inv_pure=74.0 syscall=26.0 "
    "top=0x001a71c:29.0,0x002a9168:19.0,0x00184500:15.0,"
    "0x3000abcd:18.0,0x30001234:9.0\n"
    "ppuprof: pairs=0x3000abcd->0x001a71c:8.4,0x001a71c->0x002a9168:5.1\n"
    "ppuprof: pairs=0x3000abcd->0x001a71c:9.6,0x001a71c->0x002a9168:4.9\n"
)


def check(name, ok, detail=""):
    global CASES, FAILS
    CASES += 1
    if ok:
        print("ok %s - %s" % (CASES, name))
    else:
        FAILS += 1
        print("FAIL %s - %s %s" % (CASES, name, detail), file=sys.stderr)


def run_tool(args, stdin=None):
    p = subprocess.run([sys.executable, TOOL] + list(args), input=stdin,
                       capture_output=True, text=True)
    return p.returncode, p.stdout, p.stderr


def near(a, b, eps=0.05):
    return a is not None and abs(float(a) - b) <= eps


def main():
    with tempfile.TemporaryDirectory() as tmp:
        def write(name, text):
            path = os.path.join(tmp, name)
            with open(path, "w", encoding="utf-8") as fh:
                fh.write(text)
            return path

        game = write("game.log", GAME_LOG)
        sym = write("sym.txt", "0x001a71c entry_1a71c  # suspect\n")

        # --- 1. jeu dominant, parts pondérées, verdict + suspect -------
        rc, out, err = run_tool([game, "--json"])
        check("jeu/exit 0", rc == 0, err)
        try:
            res = json.loads(out)
        except ValueError:
            res = {}
        check("jeu/2 fenêtres top", res.get("top_windows") == 2,
              res.get("top_windows"))
        check("jeu/2 lignes pairs", res.get("pair_windows") == 2,
              res.get("pair_windows"))
        check("jeu/120000 échantillons", res.get("samples") == 120000)
        check("jeu/inv_pure moyen 72,6", near(res["inv_pure"]["mean"], 72.6),
              res.get("inv_pure"))
        check("jeu/syscall moyen 27,4", near(res["syscall"]["mean"], 27.4),
              res.get("syscall"))
        shares = {e["addr"]: e["share"] for e in res.get("top", [])}
        check("jeu/0x001a71c à 30 %", near(shares.get("0x001a71c"), 30.0),
              shares)
        check("jeu/0x30001234 à 8,5 %", near(shares.get("0x30001234"), 8.5),
              shares)
        classes = {c["class"]: c["share"] for c in res.get("classes", [])}
        check("jeu/classe jeu 63 %", near(classes.get("jeu"), 63.0), classes)
        check("jeu/classe liblv2 27,5 %", near(classes.get("liblv2"), 27.5),
              classes)
        check("jeu/hors top 9,5 %", near(res.get("hors_top"), 9.5),
              res.get("hors_top"))
        verdict = res.get("verdict") or {}
        check("jeu/verdict PPU calcule", verdict.get("code") == "calcule",
              verdict.get("label"))
        check("jeu/suspect 0x001a71c", verdict.get("suspect") == "0x001a71c",
              verdict.get("suspect"))
        pairs = {p["pair"]: p["share"] for p in res.get("pairs", [])}
        check("jeu/couple liblv2->jeu 9 %", near(
            pairs.get("0x3000abcd->0x001a71c"), 9.0), pairs)
        check("jeu/couple jeu->jeu 5 %", near(
            pairs.get("0x001a71c->0x002a9168"), 5.0), pairs)

        # --- 2. nommage du suspect par --symbols ----------------------
        rc, out, _ = run_tool([game, "--json", "--symbols", sym])
        verdict = (json.loads(out) if rc == 0 else {}).get("verdict") or {}
        check("symbols/suspect nommé", verdict.get("suspect_name")
              == "entry_1a71c", verdict)

        # --- 3. classes : drivers, runtime, inconnu --------------------
        mixed = write("mixed.log",
                      "ppuprof: samples=1000 top=0x30001234:20.0,"
                      "0x33000010:15.0,0x00200000:40.0,0xffff0010:5.0,"
                      "0x12345678:20.0\n")
        rc, out, _ = run_tool([mixed, "--json"])
        res = json.loads(out) if rc == 0 else {}
        classes = {c["class"]: c["share"] for c in res.get("classes", [])}
        check("classes/jeu 40", near(classes.get("jeu"), 40.0), classes)
        check("classes/liblv2 20", near(classes.get("liblv2"), 20.0), classes)
        check("classes/drivers 15", near(classes.get("drivers"), 15.0),
              classes)
        check("classes/runtime 5", near(classes.get("runtime"), 5.0), classes)
        check("classes/inconnu 20", near(classes.get("autre"), 20.0), classes)
        check("classes/indécis sans règle",
              (res.get("verdict") or {}).get("code") == "indecis",
              res.get("verdict"))

        # --- 4. attente dominante (> 40 %) -----------------------------
        wait = write("wait.log",
                     "ppuprof: samples=5000 inv_pure=55.0 syscall=45.0 "
                     "top=0x30000010:45.0,0x00100000:30.0\n")
        rc, out, _ = run_tool([wait])
        check("attente/exit 0", rc == 0)
        check("attente/verdict attentes",
              "VERDICT : le temps est dans nos attentes" in out, out)

        # --- 5. aucune ligne ppuprof ----------------------------------
        empty = write("empty.log", "rien ici\nppuprof: \n")
        rc, out, err = run_tool([empty])
        check("vide/exit 2", rc == 2, (rc, err))
        check("vide/message", "aucune ligne ppuprof" in out, out)

        # --- 6. stdin -------------------------------------------------
        rc, out, _ = run_tool(["-"], stdin=GAME_LOG)
        check("stdin/exit 0 et verdict",
              rc == 0 and "VERDICT : le PPU calcule" in out, out)

    print("%d cas, %d échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
