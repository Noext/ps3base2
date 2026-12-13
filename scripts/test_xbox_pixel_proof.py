#!/usr/bin/env python3
"""Tests synthétiques de xbox-pixel-proof.py — aucune console, aucun run.

Fabrique deux séries de captures PNG 8x8 RGB (décodeur pur Python, sans
PIL) : 200 paires identiques (preuve OK, exit 0), une paire différant
d'un pixel (divergent, exit 1), séries trop courtes ou avec image
manquante/orpheline (preuve insuffisante, exit 2). Vérifie aussi :
octets différents mais pixels identiques (filtrage PNG différent =>
preuve OK), appariement par nom (--pairs), mode --check par
environnement, --json, --min explicite, et le décodeur pur Python en
direct (obligatoire même quand PIL est présent).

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
TOOL = os.path.join(HERE, "xbox-pixel-proof.py")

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


def run_tool(args, env_extra=None):
    env = dict(os.environ)
    env.pop("PIXEL_PROOF_ON", None)
    env.pop("PIXEL_PROOF_OFF", None)
    if env_extra:
        env.update(env_extra)
    p = subprocess.run([sys.executable, TOOL] + list(args),
                       capture_output=True, text=True, timeout=300, env=env)
    return p.returncode, p.stdout + p.stderr


def write_png(path, w, h, pixels, filter_type=0, compresslevel=6):
    """pixels : liste de (r,g,b) ligne par ligne. Filtre 0 (None) ou 1 (Sub)."""
    raw = bytearray()
    bpp = 3
    for y in range(h):
        if filter_type == 0:
            raw.append(0)
            for x in range(w):
                raw.extend(pixels[y * w + x])
        elif filter_type == 1:
            raw.append(1)
            prev = (0, 0, 0)
            for x in range(w):
                cur = pixels[y * w + x]
                raw.extend(bytes(((cur[0] - prev[0]) & 0xFF,
                                  (cur[1] - prev[1]) & 0xFF,
                                  (cur[2] - prev[2]) & 0xFF)))
                prev = cur
        else:
            raise ValueError(filter_type)

    def chunk(tag, data):
        c = tag + data
        return (struct.pack(">I", len(data)) + c
                + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF))

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), compresslevel))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as fh:
        fh.write(png)


def synth_pixels(seed, flip=None):
    """Image 8x8 déterministe ; flip=(x,y,comp) modifie un canal d'un pixel."""
    px = []
    for y in range(8):
        for x in range(8):
            r = (x * 31 + y * 17 + seed * 7) % 256
            g = (x * 13 + y * 41 + seed * 3) % 256
            b = (x * 7 + y * 23 + seed * 11) % 256
            px.append((r, g, b))
    if flip is not None:
        x, y, comp = flip
        lst = list(px[y * 8 + x])
        lst[comp] = (lst[comp] + 1) % 256
        px[y * 8 + x] = tuple(lst)
    return px


def write_series(directory, count, flip_at=None, flip=None, filter_type=0,
                 compresslevel=6):
    if os.path.isdir(directory):
        shutil.rmtree(directory)
    os.makedirs(directory, exist_ok=True)
    for i in range(count):
        px = synth_pixels(i, flip if i == flip_at else None)
        write_png(os.path.join(directory, "cap%03d.png" % i), 8, 8, px,
                  filter_type=filter_type, compresslevel=compresslevel)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        on = os.path.join(tmp, "on")
        off = os.path.join(tmp, "off")
        write_series(on, 200)
        write_series(off, 200)

        # 1. 200 paires identiques octet pour octet => preuve OK, exit 0
        rc, out = run_tool([on, off])
        check("200-identiques=>preuve OK",
              rc == 0 and "preuve OK" in out and "paires" in out
              and "écarts      : 0" in out,
              "rc=%s\n%s" % (rc, out[:1500]))

        # 2. une image différente d'1 pixel => divergent, exit 1
        write_series(off, 200, flip_at=137, flip=(3, 5, 1))
        rc, out = run_tool([on, off, "--json"])
        ok = rc == 1 and "divergent" in out
        try:
            d = json.loads(out[out.index("{"):])
            ok = ok and d["verdict"] == "divergent" and d["ecarts"] == 1 \
                and d["divergences"][0]["index"] == 137 \
                and d["divergences"][0]["on"] == "cap137.png"
        except Exception as exc:
            ok = False
            out += "\nJSON: %s" % exc
        check("1-pixel=>divergent(index 137)", ok, "rc=%s\n%s" % (rc, out[:1500]))

        # 3. 199 paires identiques => preuve insuffisante, exit 2
        write_series(off, 199)
        rc, out = run_tool([on, off])
        check("199-paires=>insuffisante",
              rc == 2 and "preuve insuffisante" in out,
              "rc=%s\n%s" % (rc, out[:1500]))

        # 4. image manquante au milieu (OFF saute cap050, 199 fichiers OFF)
        off2 = os.path.join(tmp, "off2")
        shutil.copytree(on, off2)
        os.unlink(os.path.join(off2, "cap050.png"))
        # --pairs par nom : 199 paires nommées, 1 manquante => insuffisante
        rc, out = run_tool([on, off2, "--pairs"])
        ok = rc == 2 and "preuve insuffisante" in out and "cap050.png" in out
        check("manquante(--pairs)=>insuffisante", ok, "rc=%s\n%s" % (rc, out[:1500]))
        # par index : le trou décale tout — cap050 OFF contient les pixels
        # de cap051 => divergences dès l'index 50 => divergent, jamais OK
        rc, out = run_tool([on, off2])
        check("trou(--index)=>divergent-des-50",
              rc == 1 and "divergent" in out and "#50" in out,
              "rc=%s\n%s" % (rc, out[:1500]))

        # 5. octets différents (filtre Sub + niveau zlib) mais pixels identiques
        #    => preuve OK (comparaison décodée, pas seulement les octets)
        off3 = os.path.join(tmp, "off3")
        write_series(off3, 200, filter_type=1, compresslevel=1)
        rc, out = run_tool([on, off3])
        check("octets-diff-pixels-egaux=>OK",
              rc == 0 and "preuve OK" in out, "rc=%s\n%s" % (rc, out[:1500]))

        # 6. --check : dossiers depuis l'environnement, pas d'arguments
        rc, out = run_tool(["--check"],
                           env_extra={"PIXEL_PROOF_ON": on,
                                      "PIXEL_PROOF_OFF": off3})
        check("--check(env)=>OK", rc == 0 and "preuve OK" in out,
              "rc=%s\n%s" % (rc, out[:1500]))
        rc, out = run_tool(["--check"])
        check("--check(sans-env)=>refus", rc == 2 and "usage:" in out,
              "rc=%s\n%s" % (rc, out[:1500]))

        # 7. décodeur pur Python en direct : RGB + filtre Sub + un pixel flip
        import importlib.util
        spec = importlib.util.spec_from_file_location("xbox_pixel_proof", TOOL)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        p_sub = os.path.join(tmp, "sub.png")
        write_png(p_sub, 8, 8, synth_pixels(42), filter_type=1)
        p_none = os.path.join(tmp, "none.png")
        write_png(p_none, 8, 8, synth_pixels(42), filter_type=0)
        w1, h1, pix1 = mod.decode_png_pure(open(p_sub, "rb").read())
        w2, h2, pix2 = mod.decode_png_pure(open(p_none, "rb").read())
        check("decodeur-pur(filtre Sub=filtre None)",
              (w1, h1) == (8, 8) and pix1 == pix2
              and mod.compare_pair(p_sub, p_none) == "identique",
              "dims=%sx%s egaux=%s" % (w1, h1, pix1 == pix2))
        p_flip = os.path.join(tmp, "flip.png")
        write_png(p_flip, 8, 8, synth_pixels(42, flip=(0, 0, 0)), filter_type=0)
        check("decodeur-pur(1 pixel flip)",
              mod.compare_pair(p_none, p_flip) == "divergent",
              "compare=%s" % mod.compare_pair(p_none, p_flip))

        # 8. --min explicite : 199 paires appariées exigées, mais avec
        #    off=199 fichiers contre on=200, cap199 ON est orpheline :
        #    série incomplète => insuffisante malgré 199 paires égales
        rc, out = run_tool([on, off, "--min", "199", "--json"])
        ok = rc == 2 and "preuve insuffisante" in out
        try:
            d = json.loads(out[out.index("{"):])
            ok = ok and d["paires"] == 199 and d["manquantes"] == ["ON:cap199.png"]
        except Exception as exc:
            ok = False
            out += "\nJSON: %s" % exc
        check("orpheline(--min 199)=>insuffisante", ok, "rc=%s\n%s" % (rc, out[:1500]))

        # 9. --min explicite sur séries équilibrées (199 = 199) => OK
        on199 = os.path.join(tmp, "on199")
        write_series(on199, 199)
        rc, out = run_tool([on199, off, "--min", "199"])
        check("--min 199(series 199=199)=>OK",
              rc == 0 and "preuve OK" in out, "rc=%s\n%s" % (rc, out[:1500]))

    print("\n%d cas, %d échec(s)" % (CASES, FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
