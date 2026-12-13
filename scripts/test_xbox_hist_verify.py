#!/usr/bin/env python3
"""Tests synthétiques de xbox-hist-verify.py — aucune console, aucun run.

Fabrique des DLL factices (ASCII, UTF-16LE seul, incohérente, sans sonde,
tronquée en bord de bloc) et vérifie verdict + codes de sortie
(0 ARMABLE, 2 ABSENTE, 3 INCOHERENTE) et les compteurs exigés/déduits.

Sortie style des tests du dépôt ; exit 1 si un échec.
"""

from __future__ import annotations

import io
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-hist-verify.py")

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


def run_tool(args, stdin=None):
    p = subprocess.run([sys.executable, TOOL] + list(args), input=stdin,
                       capture_output=True)
    return p.returncode, p.stdout.decode("utf-8", "replace")


def w16(s):
    return s.encode("utf-16-le")


def main():
    with tempfile.TemporaryDirectory() as tmp:
        def write(name, data):
            path = os.path.join(tmp, name)
            with open(path, "wb") as fh:
                fh.write(data)
            return path

        armed = write("armed.dll",
                      b"MZ\x90\x00sessionframes\x00GOWA_FRAMES_HIST\x00"
                      b"env.txt\x00sessionframes armed\x00hist_\x00")
        rc, out = run_tool([armed])
        check("DLL armable ASCII+armed -> 0 ARMABLE",
              rc == 0 and "ARMABLE" in out and "env.txt" in out, out)

        utf16 = write("utf16.dll",
                      b"MZ" + w16("sessionframes") + w16("GOWA_FRAMES_HIST")
                      + w16("sessionframes armed") + b"\x00\x00")
        rc, out = run_tool([utf16])
        check("chaînes UTF-16LE seules -> 0 ARMABLE",
              rc == 0 and "ARMABLE" in out, out)

        incoherent = write("incoherent.dll",
                           b"MZ\x90sessionframes\x00GOWA_FRAMES_HIST\x00")
        rc, out = run_tool([incoherent])
        check("sessionframes sans armed -> 3 INCOHERENTE",
              rc == 3 and "INCOHERENTE" in out, out)

        absent = write("absent.dll", b"MZ\x90nopace: presents=123\x00")
        rc, out = run_tool([absent])
        check("aucun mécanisme -> 2 ABSENTE",
              rc == 2 and "ABSENTE" in out, out)

        rc, out = run_tool([armed, "--counters", "hist_,absent_mee"])
        check("compteur exigé absent -> 3 INCOHERENTE",
              rc == 3 and "INCOHERENTE" in out, out)
        rc, out = run_tool([armed, "--counters", "hist_"])
        check("compteur exigé présent -> 0 ARMABLE",
              rc == 0 and "ARMABLE" in out, out)

        rc, out = run_tool([armed, "--json"])
        try:
            doc = json.loads(out)
            ok = (doc["verdict"] == "ARMABLE" and doc["code"] == 0
                  and doc["p99_9_possible"] is True)
        except ValueError:
            ok = False
        check("--json armable cohérent (verdict/code/p99_9)",
              ok and rc == 0, out)

        # Bord de bloc : la chaîne à cheval sur deux lectures (1 Mio).
        big = bytearray(b"\x00" * (1 << 20))
        big[-(len(b"sessionframes") - 2):] = b"sessionframes"
        edge = write("edge.dll", bytes(big)
                     + b"GOWA_FRAMES_HIST sessionframes armed\x00")
        rc, out = run_tool([edge])
        check("chaîne à cheval sur le bord de bloc détectée",
              rc == 0 and "ARMABLE" in out, out)

        # stdin (flux) : même verdict qu'un fichier local.
        rc, out = run_tool(["-"], stdin=open(armed, "rb").read())
        check("stdin en flux -> 0 ARMABLE", rc == 0 and "ARMABLE" in out, out)

        # Compteur déduit du JSON compagnon (heuristique souple).
        doc_path = armed[:-4] + ".json"
        with open(doc_path, "w", encoding="utf-8") as fh:
            json.dump({"attendu": "lignes `hist_total=` et compteur "
                                  "`presentmode:` croissant"}, fh)
        rc, out = run_tool([armed])
        check("compteur déduit du JSON présent dans le tableau",
              "compteur: hist_total" in out and rc == 0, out)

        rc, out = run_tool([])
        check("aucun argument -> usage exit 1", rc == 1, out)

    print("%d cas, %d échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    raise SystemExit(main())
