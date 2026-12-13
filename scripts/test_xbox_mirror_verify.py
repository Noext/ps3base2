#!/usr/bin/env python3
"""Tests synthétiques de xbox-mirror-verify.py — aucune console, aucun run.

Fabrique des logs `mirrorlite:` (fenêtres 5000 draws, cumulatifs comme
`ml_emit_window`) et de petites captures PNG, puis vérifie : actif (gain
−8 µs significatif + hits), partiel (gain <2 %), inactif (Δ≈0), absents
=> n/a sans estimation, --pixels identique/acceptable et divergent=rejet
(exit 1), session A1/A2 vs B1/B2 poolée, --json, et les captures archivées
réelles (A1 vs B1 d'une session xbox-proof, si présentes).

Sortie style des tests du dépôt ; exit 1 si un échec.
"""

from __future__ import annotations

import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-mirror-verify.py")
CAP_TOOL = "/root/Dev/ps3/xbox-proof/scripts/xbox-capture-diff.py"
ARCHIVED_A = "/root/Dev/ps3/xbox-proof/sessions/20261213-0016-pipecache-abba/A1"
ARCHIVED_B = "/root/Dev/ps3/xbox-proof/sessions/20261213-0016-pipecache-abba/B1"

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
                       capture_output=True, text=True, timeout=600)
    return p.returncode, p.stdout + p.stderr


def write_mirror_log(path, incr_us, hits_pct):
    """Log synthétique : avg cumulatif recomposé depuis les incréments."""
    lines = []
    total_us = 0.0
    draws = 0
    hits = 0
    for k, inc in enumerate(incr_us):
        total_us += float(inc) * 5000
        draws += 5000
        hits += int(round(5000 * hits_pct[k]))
        avg = int(round(total_us / draws))
        p50 = int(round(float(incr_us[k]) * 0.95))
        miss = draws - hits
        pct = int(100 * hits / draws) if draws else 0
        lines.append(
            "I  %.3f [ 100] wgpu: mirrorlite: us_per_draw p50=%d avg=%d "
            "candidates=%d hash_hits=%d hash_miss=%d hash_hit_pct=%d "
            "memo_hits=%d draws=%d" % (10.0 + k, p50, avg, draws, hits,
                                      miss, pct, hits // 2, draws))
    with open(path, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")


def write_leg(root, name, incr_us, hits_pct, noise_line=True):
    leg = os.path.join(root, name)
    os.makedirs(leg, exist_ok=True)
    write_mirror_log(os.path.join(leg, "ps3base.log"), incr_us, hits_pct)
    if noise_line:
        with open(os.path.join(leg, "ps3base.log"), "a", encoding="utf-8") as fh:
            fh.write("I  99.000 [ 100] wgpu: mirrorlite sans champs (ignorée)\n")
    return leg


def write_png(path, w, h, pixels):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        for x in range(w):
            raw.extend(pixels[y * w + x])

    def chunk(tag, data):
        c = tag + data
        return (struct.pack(">I", len(data)) + c
                + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF))

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw)))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as fh:
        fh.write(png)


def synth_pngs(leg, noisy=False, invert=False):
    w = h = 32
    for lab in ("t0", "t30", "t60"):
        px = []
        for y in range(h):
            for x in range(w):
                r, g, b = (x * 8) % 256, (y * 8) % 256, ((x + y) * 4) % 256
                if noisy:
                    r = (r + 2) % 256
                if invert:
                    r, g, b = 255 - r, 255 - g, 255 - b
                px.append((r, g, b))
        write_png(os.path.join(leg, lab + ".png"), w, h, px)


A_INCR = [16.5, 16.6, 16.4, 16.5, 16.7, 16.5, 16.4, 16.5]
A_HITS = [0.0] * 8
B_INCR = [8.4, 8.5, 8.3, 8.4, 8.6, 8.4, 8.5, 8.3]
B_HITS = [0.6] * 8


def main():
    with tempfile.TemporaryDirectory() as tmp:
        root = os.path.join(tmp, "sess")
        os.makedirs(root)
        A = write_leg(root, "A", A_INCR, A_HITS)
        B = write_leg(root, "B", B_INCR, B_HITS)
        C = write_leg(root, "C", A_INCR, A_HITS)              # Δ≈0, hits 0
        # partiel : Δ = −1 µs sur 55 µs (−1,8 % < 2 %), IC excluant 0, hits > 0.
        # (Fenêtres entières : à 16 µs l'arrondi cumulatif interdit un Δ < 2 %.)
        P = write_leg(root, "P", [55.0] * 8, [0.0] * 8)
        Q = write_leg(root, "Q", [54.0] * 8, B_HITS)
        synth_pngs(A)
        synth_pngs(B)
        synth_pngs(C, invert=True)

        # 1. actif : gain ~-8 µs/draw, IC05 < 0, hits B > 0 => exit 0
        rc, out = run_tool([A, B])
        check("actif(running 16,5->8,4 + hits)", rc == 0 and "verdict levier" in out
              and "actif" in out, "rc=%s\n%s" % (rc, out[:2000]))

        # 2. inactif : Δ≈0, pas de gain => exit 3
        rc, out = run_tool([A, C])
        check("inactif(delta 0)", rc == 3 and "inactif" in out,
              "rc=%s\n%s" % (rc, out[:2000]))

        # 3. partiel : gain −1,8 % < 2 % significatif avec hits => exit 3
        rc, out = run_tool([P, Q])
        check("partiel(gain <2%)", rc == 3 and "partiel" in out,
              "rc=%s\n%s" % (rc, out[:2000]))

        # 4. compteurs absents sur B : n/a, exit 2, jamais d'estimation
        E = os.path.join(tmp, "E")
        os.makedirs(E)
        with open(os.path.join(E, "ps3base.log"), "w", encoding="utf-8") as fh:
            fh.write("I   1.000 [ 100] wgpu: draw normal, aucun compteur\n")
        rc, out = run_tool([A, E, "--json"])
        ok = rc == 2 and "n/a" in out
        try:
            d = json.loads(out[out.index("{"):])
            ok = ok and d["verdict_levier"] == "n/a" \
                and d["delta"]["us_per_draw"] is None \
                and d["delta"]["ic95"] is None
        except Exception as exc:
            ok = False
            out += "\nJSON: %s" % exc
        check("absent=>n/a (pas d'estimation)", ok, "rc=%s\n%s" % (rc, out[:2000]))

        # 5. --json actif complet
        rc, out = run_tool([A, B, "--json"])
        ok = rc == 0
        try:
            d = json.loads(out[out.index("{"):])
            ok = ok and d["verdict_levier"] == "actif" \
                and d["delta"]["us_per_draw"] is not None \
                and d["delta"]["ic95"] is not None and d["delta"]["ic95"][1] < 0 \
                and d["b"]["hash_hits"] and d["b"]["hash_hits"] > 0 \
                and d["a"]["n_fenetres"] == 8
        except Exception as exc:
            ok = False
            out += "\nJSON: %s" % exc
        check("json-actif(IC+hits)", ok, "rc=%s\n%s" % (rc, out[:3000]))

        # 6. --pixels identique (copies exactes) => exit 0
        if os.path.isfile(CAP_TOOL):
            rc, out = run_tool([A, B, "--pixels"])
            check("pixels-identique", rc == 0 and "identique" in out,
                  "rc=%s\n%s" % (rc, out[:2000]))

            # 7. --pixels divergent (inversion) => rejet exit 1
            rc, out = run_tool([A, C, "--pixels"])
            check("pixels-divergent=>rejet", rc == 1 and "divergent" in out
                  and "rejet" in out, "rc=%s\n%s" % (rc, out[:2000]))

            # 8. --pixels acceptable (bruit +2) => exit 0
            F = write_leg(root, "F", B_INCR, B_HITS)
            synth_pngs(F, noisy=True)
            rc, out = run_tool([A, F, "--pixels"])
            check("pixels-acceptable(+2)", rc == 0 and "acceptable" in out,
                  "rc=%s\n%s" % (rc, out[:2000]))
        else:
            print("SKIP pixels (xbox-capture-diff.py absent)")

        # 9. session poolée A1/A2 vs B1/B2
        sroot = os.path.join(tmp, "sess2")
        os.makedirs(sroot)
        write_leg(sroot, "A1", A_INCR, A_HITS)
        write_leg(sroot, "A2", A_INCR, A_HITS)
        write_leg(sroot, "B1", B_INCR, B_HITS)
        write_leg(sroot, "B2", B_INCR, B_HITS)
        rc, out = run_tool([sroot])
        check("session-poolee(A1/A2-B1/B2)", rc == 0 and "actif" in out,
              "rc=%s\n%s" % (rc, out[:2000]))

        # 10. captures archivées réelles (si présentes) : A1 vs B1, lecture seule
        if os.path.isdir(ARCHIVED_A) and os.path.isdir(ARCHIVED_B):
            rc, out = run_tool([ARCHIVED_A, ARCHIVED_B, "--pixels"])
            # Les compteurs sont absents (ancien build) => n/a attendu ;
            # les pixels doivent être comparés (identique/acceptable/divergent).
            ok = rc in (0, 1, 2, 3) and "pixels" in out \
                and ("identique" in out or "acceptable" in out
                     or "divergent" in out)
            check("archivees(A1 vs B1 pixels)", ok,
                  "rc=%s\n%s" % (rc, out[:3000]))
        else:
            print("SKIP archivees (captures absentes)")

    print("\n%d cas, %d échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
