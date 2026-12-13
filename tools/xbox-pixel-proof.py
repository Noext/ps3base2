#!/usr/bin/env python3
"""Preuve pixel frustumcull : égalité stricte ON vs OFF, ≥200 paires.

Usage :
  xbox-pixel-proof.py DIR_ON DIR_OFF [--min N] [--json]
  xbox-pixel-proof.py --pairs DIR_ON DIR_OFF [--min N] [--json]
  xbox-pixel-proof.py --check DIR_ON DIR_OFF [--min N] [--json]
  xbox-pixel-proof.py --check        (dirs depuis $PIXEL_PROOF_ON/$PIXEL_PROOF_OFF)

DIR_ON / DIR_OFF : dossiers de captures du même seed et du même trajet,
culling ON resp. OFF, appariées par index (tri naturel des noms) ou,
avec --pairs, par nom de fichier (stem). Chaque paire doit être
identique bit à bit : octets égaux (passe immédiate), sinon pixels
décodés égaux (PNG : PIL si présent, sinon décodeur pur Python ;
JPEG : PIL — sans PIL, un JPEG d'octets différents est indécodable).
Zéro tolérance : aucun PSNR, un seul pixel différent = divergent.

Verdicts : « preuve OK » (≥N paires, 0 écart) exit 0 ;
« divergent » (≥1 paire différente) exit 1 ;
« preuve insuffisante » (<N paires, images manquantes ou indécodables)
exit 2. Refus de conclure sous le seuil : des paires égales mais <N
ne valent pas preuve. Lecture seule, aucun run, aucune console.
Stdlib + PIL optionnel.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import struct
import sys
import zlib

try:
    from PIL import Image as _PILImage
except Exception:  # PIL absent : PNG pur Python, JPEG indécodable
    _PILImage = None

DEFAULT_MIN = 200
IMG_EXTS = (".png", ".jpg", ".jpeg")
MAX_LISTED = 10


class Undecodable(Exception):
    pass


# ------------------------------------------------------------ PNG pur Python

_PNG_SIG = b"\x89PNG\r\n\x1a\n"
_ADAM7 = ((0, 0, 8, 8), (4, 0, 8, 8), (0, 4, 4, 8), (2, 0, 4, 4),
          (0, 2, 2, 4), (1, 0, 2, 2), (0, 1, 1, 2))
_CHANNELS = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}


def _paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def _unfilter_row(ftype, row, prior, bpp):
    n = len(row)
    if ftype == 0:
        return row
    if ftype == 1:
        for i in range(bpp, n):
            row[i] = (row[i] + row[i - bpp]) & 0xFF
    elif ftype == 2:
        if prior is not None:
            for i in range(n):
                row[i] = (row[i] + prior[i]) & 0xFF
    elif ftype == 3:
        for i in range(n):
            a = row[i - bpp] if i >= bpp else 0
            b = prior[i] if prior is not None else 0
            row[i] = (row[i] + ((a + b) >> 1)) & 0xFF
    elif ftype == 4:
        for i in range(n):
            a = row[i - bpp] if i >= bpp else 0
            b = prior[i] if prior is not None else 0
            c = prior[i - bpp] if (prior is not None and i >= bpp) else 0
            row[i] = (row[i] + _paeth(a, b, c)) & 0xFF
    else:
        raise Undecodable("filtre PNG inconnu %d" % ftype)
    return row


def _sample(row, bitpos, bit_depth):
    if bit_depth == 8:
        return row[bitpos >> 3]
    if bit_depth == 16:
        i = bitpos >> 3
        return (row[i] << 8) | row[i + 1]
    byte = row[bitpos >> 3]
    shift = 8 - bit_depth - (bitpos & 7)
    return (byte >> shift) & ((1 << bit_depth) - 1)


def _to8(v, bit_depth):
    if bit_depth == 8:
        return v
    if bit_depth == 16:
        return v >> 8
    return (v * 255) // ((1 << bit_depth) - 1)


def decode_png_pure(data):
    """PNG → (w, h, octets RGBA8 normalisés). Décodeur pur Python."""
    if data[:8] != _PNG_SIG:
        raise Undecodable("signature PNG absente")
    pos = 8
    ihdr, plte, trns, idat = None, None, None, bytearray()
    while pos + 8 <= len(data):
        (ln,) = struct.unpack(">I", data[pos:pos + 4])
        tag = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + ln]
        if len(body) < ln or pos + 12 + ln > len(data):
            raise Undecodable("chunk %r tronqué" % tag)
        (crc_stored,) = struct.unpack(">I", data[pos + 8 + ln:pos + 12 + ln])
        if zlib.crc32(tag + body) & 0xFFFFFFFF != crc_stored:
            raise Undecodable("CRC chunk %r invalide" % tag)
        pos += 12 + ln
        if tag == b"IHDR":
            ihdr = struct.unpack(">IIBBBBB", body)
        elif tag == b"PLTE":
            plte = body
        elif tag == b"tRNS":
            trns = body
        elif tag == b"IDAT":
            idat += body
        elif tag == b"IEND":
            break
    if ihdr is None:
        raise Undecodable("IHDR absent")
    w, h, bit_depth, ctype, _comp, _filt, interlace = ihdr
    if ctype not in _CHANNELS or bit_depth not in (1, 2, 4, 8, 16):
        raise Undecodable("IHDR non supporté (profondeur %d, type %d)"
                          % (bit_depth, ctype))
    if ctype in (2, 4, 6) and bit_depth < 8:
        raise Undecodable("profondeur <8 interdite pour le type %d" % ctype)
    if ctype == 3 and plte is None:
        raise Undecodable("palette (PLTE) absente")
    channels = _CHANNELS[ctype]
    bpp_bits = channels * bit_depth
    bpp = max(1, (bpp_bits + 7) // 8)
    try:
        raw = zlib.decompress(bytes(idat))
    except Exception as exc:
        raise Undecodable("IDAT illisible : %s" % exc)
    out = bytearray(w * h * 4)
    passes = _ADAM7 if interlace == 1 else ((0, 0, 1, 1),)
    if interlace not in (0, 1):
        raise Undecodable("interlace %d inconnu" % interlace)
    off = 0
    # transparences tRNS (valeurs brutes, avant normalisation)
    trns_gray = trns_rgb = None
    if trns is not None and ctype == 0 and len(trns) >= 2:
        trns_gray = struct.unpack(">H", trns[:2])[0]
    elif trns is not None and ctype == 2 and len(trns) >= 6:
        trns_rgb = struct.unpack(">HHH", trns[:6])
    for (x0, y0, dx, dy) in passes:
        pw = (w - x0 + dx - 1) // dx if w > x0 else 0
        ph = (h - y0 + dy - 1) // dy if h > y0 else 0
        if pw == 0 or ph == 0:
            continue
        stride = (pw * bpp_bits + 7) // 8
        prior = None
        for row_i in range(ph):
            if off + 1 + stride > len(raw):
                raise Undecodable("données d'image tronquées")
            ftype = raw[off]
            row = bytearray(raw[off + 1:off + 1 + stride])
            off += 1 + stride
            _unfilter_row(ftype, row, prior, bpp)
            prior = bytes(row)
            y = y0 + row_i * dy
            for px_i in range(pw):
                x = x0 + px_i * dx
                base = px_i * channels * bit_depth
                s = [_sample(row, base + c * bit_depth, bit_depth)
                     for c in range(channels)]
                o = (y * w + x) * 4
                if ctype == 0:
                    g = _to8(s[0], bit_depth)
                    out[o:o + 4] = bytes((g, g, g, 255))
                    if s[0] == trns_gray:
                        out[o + 3] = 0
                elif ctype == 2:
                    out[o:o + 4] = bytes((_to8(s[0], bit_depth),
                                           _to8(s[1], bit_depth),
                                           _to8(s[2], bit_depth), 255))
                    if tuple(s) == trns_rgb:
                        out[o + 3] = 0
                elif ctype == 3:
                    idx = s[0]
                    p = idx * 3
                    if p + 2 >= len(plte):
                        raise Undecodable("index palette %d hors PLTE" % idx)
                    a = trns[idx] if trns is not None and idx < len(trns) else 255
                    out[o:o + 4] = bytes((plte[p], plte[p + 1], plte[p + 2], a))
                elif ctype == 4:
                    g = _to8(s[0], bit_depth)
                    out[o:o + 4] = bytes((g, g, g, _to8(s[1], bit_depth)))
                else:  # ctype == 6
                    out[o:o + 4] = bytes((_to8(s[0], bit_depth),
                                           _to8(s[1], bit_depth),
                                           _to8(s[2], bit_depth),
                                           _to8(s[3], bit_depth)))
    return w, h, bytes(out)


# ------------------------------------------------------------ décodage unifié

def decode_with_pil(path):
    with _PILImage.open(path) as im:
        im.load()
        rgba = im.convert("RGBA")
        return rgba.size[0], rgba.size[1], rgba.tobytes()


def decode_image(path, data):
    """→ (w, h, RGBA8). PIL si présent, sinon PNG pur Python."""
    ext = os.path.splitext(path)[1].lower()
    if ext == ".png":
        if _PILImage is not None:
            try:
                return decode_with_pil(path)
            except Undecodable:
                raise
            except Exception:
                pass  # repli décodeur pur (message repris s'il échoue aussi)
        return decode_png_pure(data)
    if ext in (".jpg", ".jpeg"):
        if _PILImage is None:
            raise Undecodable("JPEG sans PIL : décodage impossible")
        try:
            return decode_with_pil(path)
        except Exception as exc:
            raise Undecodable("JPEG illisible : %s" % exc)
    raise Undecodable("extension non gérée : %s" % (ext or "(aucune)"))


def compare_pair(path_on, path_off):
    """'identique' | 'divergent' | 'indécodable:<raison>' — jamais d'à-peu-près."""
    try:
        with open(path_on, "rb") as fh:
            data_on = fh.read()
        with open(path_off, "rb") as fh:
            data_off = fh.read()
    except OSError as exc:
        return "indécodable:%s" % exc
    if hashlib.sha256(data_on).digest() == hashlib.sha256(data_off).digest():
        return "identique"
    try:
        won, hon, pix_on = decode_image(path_on, data_on)
        woff, hoff, pix_off = decode_image(path_off, data_off)
    except Undecodable as exc:
        return "indécodable:%s" % exc
    if (won, hon) != (woff, hoff):
        return "divergent"
    return "identique" if pix_on == pix_off else "divergent"


# ------------------------------------------------------------ appariement

_NAT = re.compile(r"(\d+)")


def natural_key(name):
    return [int(t) if t.isdigit() else t.lower() for t in _NAT.split(name)]


def list_images(directory):
    try:
        names = os.listdir(directory)
    except OSError:
        return []
    out = []
    for name in names:
        if os.path.splitext(name)[1].lower() in IMG_EXTS \
                and os.path.isfile(os.path.join(directory, name)):
            out.append(name)
    return sorted(out, key=natural_key)


def pair_by_index(dir_on, dir_off):
    names_on = list_images(dir_on)
    names_off = list_images(dir_off)
    pairs = list(zip(names_on, names_off))
    missing = []
    for name in names_on[len(pairs):]:
        missing.append("ON:" + name)
    for name in names_off[len(pairs):]:
        missing.append("OFF:" + name)
    return pairs, missing


def pair_by_name(dir_on, dir_off):
    def by_stem(directory):
        m = {}
        for name in list_images(directory):
            m.setdefault(os.path.splitext(name)[0], []).append(name)
        return m
    on, off = by_stem(dir_on), by_stem(dir_off)
    pairs, missing = [], []
    for stem in sorted(set(on) | set(off), key=natural_key):
        if stem in on and stem in off:
            pairs.append((on[stem][0], off[stem][0]))
        if stem not in on:
            missing.append("OFF:" + off[stem][0])
        if stem not in off:
            missing.append("ON:" + on[stem][0])
    return pairs, missing


# ------------------------------------------------------------ preuve

def run_proof(dir_on, dir_off, by_name, min_pairs):
    if by_name:
        declared, missing = pair_by_name(dir_on, dir_off)
    else:
        declared, missing = pair_by_index(dir_on, dir_off)
    divergent, undecodable = [], []
    for idx, (name_on, name_off) in enumerate(declared):
        res = compare_pair(os.path.join(dir_on, name_on),
                           os.path.join(dir_off, name_off))
        if res == "divergent":
            divergent.append({"index": idx, "on": name_on, "off": name_off})
        elif res.startswith("indécodable"):
            undecodable.append({"index": idx, "on": name_on, "off": name_off,
                                "raison": res.split(":", 1)[1]})
    rep = {
        "paires": len(declared),
        "min_exige": min_pairs,
        "ecarts": len(divergent),
        "divergences": divergent,
        "manquantes": missing,
        "indecodables": undecodable,
    }
    if divergent:
        rep["verdict"] = "divergent"
        rep["code"] = 1
    elif len(declared) < min_pairs or missing or undecodable:
        rep["verdict"] = "preuve insuffisante"
        rep["code"] = 2
    else:
        rep["verdict"] = "preuve OK"
        rep["code"] = 0
    return rep


def render_text(rep):
    div = rep["divergences"]
    first = ", ".join("#%d %s/%s" % (d["index"], d["on"], d["off"])
                      for d in div[:MAX_LISTED]) or "aucune"
    miss = rep["manquantes"]
    und = rep["indecodables"]
    lines = [
        "paires      : %d (exigé ≥ %d)" % (rep["paires"], rep["min_exige"]),
        "écarts      : %d" % rep["ecarts"],
        "premières divergences : %s" % first,
        "manquantes  : %d%s" % (len(miss),
                                " (" + ", ".join(miss[:MAX_LISTED]) + ")"
                                if miss else ""),
        "indécodables: %d%s" % (len(und),
                                " (" + ", ".join(u["on"] for u in und[:MAX_LISTED])
                                + ")" if und else ""),
        "verdict     : %s" % rep["verdict"],
    ]
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Preuve pixel : égalité stricte des captures ON vs OFF "
                    "(même seed, même trajet), ≥200 paires exigées.")
    ap.add_argument("dirs", nargs="*",
                    help="DIR_ON DIR_OFF (captures culling ON puis OFF)")
    ap.add_argument("--pairs", action="store_true",
                    help="apparie par nom de fichier (stem) au lieu de l'index")
    ap.add_argument("--check", action="store_true",
                    help="mode session : dirs depuis $PIXEL_PROOF_ON/$PIXEL_PROOF_OFF "
                         "si omis ; même verdict et mêmes codes")
    ap.add_argument("--min", type=int, default=DEFAULT_MIN,
                    help="nombre minimal de paires (défaut %d)" % DEFAULT_MIN)
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)

    dirs = list(args.dirs)
    if not dirs and args.check:
        on = os.environ.get("PIXEL_PROOF_ON")
        off = os.environ.get("PIXEL_PROOF_OFF")
        if on and off:
            dirs = [on, off]
    if len(dirs) != 2:
        print("usage: xbox-pixel-proof.py [--pairs|--check] DIR_ON DIR_OFF",
              file=sys.stderr)
        return 2
    dir_on, dir_off = dirs
    for d in (dir_on, dir_off):
        if not os.path.isdir(d):
            print("dossier absent : %s" % d, file=sys.stderr)
            return 2
    rep = run_proof(dir_on, dir_off, args.pairs, max(1, args.min))
    if args.json:
        print(json.dumps(rep, ensure_ascii=False, indent=2))
    else:
        print(render_text(rep))
    return rep["code"]


if __name__ == "__main__":
    sys.exit(main())
