#!/usr/bin/env python3
"""Verdict unique d'un run xbox/gta : cadence canonique + OSD de fin de run.

    xbox-verdict.py <run_id> [--window 180] [--content-band 950-1150] [--json]
    xbox-verdict.py --selftest

La cadence est mesuree sur les intervalles `wgpu: submit(frame): enter` des
`--window` dernieres secondes de ps3base.log (voir docs/perf/MESURE-CANONIQUE.md).
L'OSD est lu par tesseract sur la derniere capture `shot-*.png` (plus grand
indice), et la bande rouge (ligne SPIKE, y ~336-365) est comptee pixel par
pixel : R>150 et R>G+B.

**Normalisation par contenu.** `gta_walk` ne rejoue pas la meme scene : a DLL
identique, `draws/image` va de 848 a 1471 et la dispersion intra-build depasse
l'inter-builds de 3,6x (docs/perf/SCENARIO-CONTENT.md). Le p50 brut compare donc
surtout des decors. Deux mesures normalisees sont ajoutees :

  - `--content-band LOW-HIGH` (defaut 950-1150, `off` pour couper) : la courbe
    cumulee de draws (`drawprof2 ... per draw, N draws`, completee par `chunk N:
    400 draws`) est interpolee a chaque `submit(frame)` pour donner la serie
    `draws/image` ; p50/p95/>=50/min/>=60/min sont recalcules sur les seules
    images dont `draws` tombe dans la bande, avec le pourcentage retenu. Les
    debits par minute sont ramenes au temps reellement passe sur ces images
    (sinon la retention les sous-estime mecaniquement).
  - cout par draw : median des `chunk`: ms pour 400 draws, et µs/draw. Insensible
    au decor, c'est la metrique la plus robuste entre runs.

Seule cette sortie fait foi pour un run : les compteurs forge (`fps_presented`,
histogrammes) ne remplacent ni les intervalles ni la capture.

Codes : 0 verdict rendu (OK ou KO) · 1 erreur de mesure · 2 telechargement /
artefact introuvable · 64 usage.  `--selftest` rend 0 si tous les comptes
attendus sont justes.
"""
from __future__ import annotations

import argparse
import bisect
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request
import zlib
from pathlib import Path

DEFAULT_URL = "http://192.168.100.184:8000"
DEFAULT_LOG_DIR = "/tmp/opencode/logs"
DEFAULT_SHOT_DIR = "/tmp/opencode/shots"
DEFAULT_WINDOW = 180.0
DEFAULT_BAND_MIN_PX = 500
DEFAULT_CONTENT_BAND = (950.0, 1150.0)
# drawprof2 n'emet que tous les 1200 draws : une image seule n'a pas de
# `draws` fiable. La bande s'applique donc a des fenetres de 8 images.
MIN_CONTENT_FRAMES = 8
ENTER_RE = re.compile(r"wgpu:\s*submit\s*\(\s*frame\s*\)\s*:\s*enter", re.IGNORECASE)
DRAWPROF2_RE = re.compile(r"per draw,\s*(\d+)\s+draws\)")
CHUNK_RE = re.compile(
    r"chunk\s+(\d+):\s*(\d+)\s+draws in ([0-9.]+)\s*ms\s*\(([0-9.]+)\s*ms/draw\)")
NUM_RE = re.compile(r"^[+-]?\d+(?:\.\d+)?$")
BRACKET_RE = re.compile(r"^\[[^\]]*\]$")
LEVELS = {"V", "D", "I", "W", "E", "F", "T", "TRACE", "DEBUG", "INFO", "WARN", "ERROR"}

# Police du panneau (runtime/src/gpu/overlay.cpp) : glyphes 3x5, bit 2 = colonne 0.
FONT = {
    "0": (0x7, 0x5, 0x5, 0x5, 0x7), "1": (0x2, 0x6, 0x2, 0x2, 0x7),
    "2": (0x7, 0x1, 0x7, 0x4, 0x7), "3": (0x7, 0x1, 0x7, 0x1, 0x7),
    "4": (0x5, 0x5, 0x7, 0x1, 0x1), "5": (0x7, 0x4, 0x7, 0x1, 0x7),
    "6": (0x7, 0x4, 0x7, 0x5, 0x7), "7": (0x7, 0x1, 0x1, 0x1, 0x1),
    "8": (0x7, 0x5, 0x7, 0x5, 0x7), "9": (0x7, 0x5, 0x7, 0x1, 0x7),
    "A": (0x2, 0x5, 0x7, 0x5, 0x5), "B": (0x6, 0x5, 0x6, 0x5, 0x6),
    "C": (0x3, 0x4, 0x4, 0x4, 0x3), "D": (0x6, 0x5, 0x5, 0x5, 0x6),
    "E": (0x7, 0x4, 0x6, 0x4, 0x7), "F": (0x7, 0x4, 0x6, 0x4, 0x4),
    "G": (0x3, 0x4, 0x5, 0x5, 0x3), "H": (0x5, 0x5, 0x7, 0x5, 0x5),
    "I": (0x7, 0x2, 0x2, 0x2, 0x7), "J": (0x1, 0x1, 0x1, 0x5, 0x2),
    "K": (0x5, 0x5, 0x6, 0x5, 0x5), "L": (0x4, 0x4, 0x4, 0x4, 0x7),
    "M": (0x5, 0x7, 0x7, 0x5, 0x5), "N": (0x5, 0x7, 0x7, 0x7, 0x5),
    "O": (0x2, 0x5, 0x5, 0x5, 0x2), "P": (0x6, 0x5, 0x6, 0x4, 0x4),
    "Q": (0x2, 0x5, 0x5, 0x6, 0x3), "R": (0x6, 0x5, 0x6, 0x5, 0x5),
    "S": (0x7, 0x4, 0x7, 0x1, 0x7), "T": (0x7, 0x2, 0x2, 0x2, 0x2),
    "U": (0x5, 0x5, 0x5, 0x5, 0x7), "V": (0x5, 0x5, 0x5, 0x5, 0x2),
    "W": (0x5, 0x5, 0x7, 0x7, 0x5), "X": (0x5, 0x5, 0x2, 0x5, 0x5),
    "Y": (0x5, 0x5, 0x2, 0x2, 0x2), "Z": (0x7, 0x1, 0x2, 0x4, 0x7),
    ":": (0x0, 0x2, 0x0, 0x2, 0x0), ".": (0x0, 0x0, 0x0, 0x0, 0x2),
    "/": (0x1, 0x1, 0x2, 0x4, 0x4), "%": (0x5, 0x1, 0x2, 0x4, 0x5),
    "-": (0x0, 0x0, 0x7, 0x0, 0x0), "+": (0x0, 0x2, 0x7, 0x2, 0x0),
    ">": (0x4, 0x2, 0x1, 0x2, 0x4), "(": (0x1, 0x2, 0x2, 0x2, 0x1),
    ")": (0x4, 0x2, 0x2, 0x2, 0x4), "=": (0x0, 0x7, 0x0, 0x7, 0x0),
    "#": (0x5, 0x7, 0x5, 0x7, 0x5), " ": (0x0, 0x0, 0x0, 0x0, 0x0),
}
FONT_INV = {}
for _ch, _rows in FONT.items():
    FONT_INV.setdefault(_rows, _ch)


# --------------------------------------------------------------------- mesure

def parse_ts(line: str):
    for tok in line.split():
        if tok in LEVELS:
            continue
        if BRACKET_RE.match(tok):
            continue
        if NUM_RE.match(tok):
            return float(tok)
        m = re.match(r"^(\d+(?:\.\d+)?)[^\d.]", tok)
        if m:
            return float(m.group(1))
        return None
    return None


def percentile(vals, q):
    if not vals:
        return None
    pos = (len(vals) - 1) * q
    lo = int(pos)
    hi = min(lo + 1, len(vals) - 1)
    frac = pos - lo
    return vals[lo] * (1.0 - frac) + vals[hi] * frac


def measure_log(path, window=DEFAULT_WINDOW):
    stamps = []
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            if ENTER_RE.search(line):
                ts = parse_ts(line)
                if ts is not None:
                    stamps.append(ts)
    res = {
        "file": str(path), "window_s": window, "n_lines": len(stamps),
        "n": 0, "span_s": 0.0, "fps": None, "p50": None, "p95": None,
        "p99": None, "le_33_4_pct": None, "ge_50": 0, "ge_60": 0,
        "ge_50_pct": None, "ge_60_pct": None, "ge_50_per_min": None,
        "ge_60_per_min": None, "max": None,
    }
    if len(stamps) < 2:
        return res
    last = stamps[-1]
    sel = [t for t in stamps if t >= last - window]
    if len(sel) < 2:
        return res
    gaps = sorted((b - a) * 1000.0 for a, b in zip(sel, sel[1:]))
    n = len(sel)
    span = sel[-1] - sel[0]
    total = len(gaps)
    minutes = span / 60.0 if span > 0 else 0.0
    ge50 = sum(1 for g in gaps if g >= 50.0)
    ge60 = sum(1 for g in gaps if g >= 60.0)
    res.update(
        n=n, span_s=round(span, 3),
        fps=round((n - 1) / span, 3) if span > 0 else None,
        p50=round(percentile(gaps, 0.50), 1),
        p95=round(percentile(gaps, 0.95), 1),
        p99=round(percentile(gaps, 0.99), 1),
        le_33_4_pct=round(100.0 * sum(1 for g in gaps if g <= 33.4) / total, 1),
        ge_50=ge50, ge_60=ge60,
        ge_50_pct=round(100.0 * ge50 / total, 1),
        ge_60_pct=round(100.0 * ge60 / total, 1),
        ge_50_per_min=round(ge50 / minutes, 1) if minutes > 0 else None,
        ge_60_per_min=round(ge60 / minutes, 1) if minutes > 0 else None,
        max=round(gaps[-1], 1),
    )
    return res


# ------------------------------------------------------------------- contenu

def parse_band(text):
    """`LOW-HIGH` -> (low, high) ; `off`/`none` -> None. Leve ValueError sinon."""
    s = (text or "").strip().lower()
    if s in ("off", "none", "non", ""):
        return None
    m = re.match(r"^([0-9]+(?:\.[0-9]+)?)\s*[-:]\s*([0-9]+(?:\.[0-9]+)?)$", s)
    if not m:
        raise ValueError(f"bande de contenu invalide: {text!r} (attendu LOW-HIGH)")
    lo, hi = float(m.group(1)), float(m.group(2))
    if lo > hi:
        lo, hi = hi, lo
    return (lo, hi)


def _band_arg(text):
    """Type argparse : parse_band, ArgumentTypeError pour un message propre."""
    try:
        return parse_band(text)
    except ValueError as exc:
        raise argparse.ArgumentTypeError(str(exc)) from None


def read_draw_stream(path):
    """(frames, courbe cumulee, chunks) lus en une passe sur ps3base.log.

    frames : timestamps des `submit(frame): enter` (images presentees).
    courbe : [(t, draws cumules)] des `drawprof2 ... per draw, N draws`
             (N est cumulatif depuis le boot). Completee par les `chunk` si
             le profil est absent : `chunk N: C draws` finit a (N+1)*C.
    chunks : [(t, index, n_draws, ms)] des `chunk N: C draws in M ms (m ms/draw)`.
    """
    frames, curve, chunks = [], [], []
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            if "submit" in line:
                if ENTER_RE.search(line):
                    ts = parse_ts(line)
                    if ts is not None:
                        frames.append(ts)
                continue
            if "drawprof2" in line:
                m = DRAWPROF2_RE.search(line)
                if m:
                    ts = parse_ts(line)
                    if ts is not None:
                        curve.append((ts, int(m.group(1))))
                continue
            if "chunk" in line:
                m = CHUNK_RE.search(line)
                if m:
                    ts = parse_ts(line)
                    if ts is not None:
                        chunks.append((ts, int(m.group(1)), int(m.group(2)),
                                       float(m.group(3))))
    if not curve and chunks:
        # repli : drawprof2 absent, les index de chunk donnent le cumul
        curve = [(t, (idx + 1) * n) for (t, idx, n, _ms) in chunks]
    return frames, curve, chunks


def cum_at(curve):
    """Fonction t -> draws cumules, interpolation lineaire entre deux points."""
    ct = [c[0] for c in curve]
    cv = [c[1] for c in curve]

    def cum(t):
        i = bisect.bisect_left(ct, t)
        if i <= 0 or i >= len(ct):
            return None
        t0, t1 = ct[i - 1], ct[i]
        c0, c1 = cv[i - 1], cv[i]
        if t1 <= t0:
            return None
        return c0 + (c1 - c0) * (t - t0) / (t1 - t0)

    return cum


def content_windows(frames, curve, min_frames=MIN_CONTENT_FRAMES):
    """[(i0, i1, draws/image)] : paquets de `min_frames` images consecutives.

    Une image seule n'a pas de `draws` fiable : `drawprof2` n'emet que tous les
    1200 draws (0,8 a 1,7 echantillon par image selon la scene), donc differer
    le cumul image par image alterne 600/1200 sans rien dire du decor. Sur un
    paquet, (cum[t_i1] - cum[t_i0]) / (i1 - i0) est exact en moyenne, et la
    bande s'applique a ces fenetres. Resolution = min_frames images (~0,3 s a
    25 fps), bien plus fine que la derive de scene observee (848 -> 1471 sur un
    run).
    """
    if len(frames) < 2 or len(curve) < 2:
        return []
    cum = cum_at(curve)
    marks = [cum(t) for t in frames]
    step = max(2, int(min_frames))
    out = []
    for a in range(0, len(frames) - step, step):
        c0, c1 = marks[a], marks[a + step]
        if c0 is None or c1 is None or c1 < c0:
            continue
        out.append((a, a + step, (c1 - c0) / float(step)))
    return out


def measure_content(path, window=DEFAULT_WINDOW, band=DEFAULT_CONTENT_BAND):
    """Contenu sur la fenetre `window` + cout par draw (`chunk`).

    `draws` par fenetre de MIN_CONTENT_FRAMES images, bande de contenu, et
    cadence des images retenues. Les debits par minute sont rapportes au temps
    reellement passe sur ces images : sinon la retention (11 % sur une scene
    lourde) sous-estime mecaniquement le nombre d'images lentes.
    """
    frames, curve, chunks = read_draw_stream(path)
    res = {
        "band": list(band) if band else None, "frames": len(frames),
        "min_frames": MIN_CONTENT_FRAMES,
        "n_images": 0, "n_windows": 0, "span_s": 0.0,
        "draws_med": None, "draws_mean": None,
        "kept": 0, "kept_pct": None, "kept_windows": 0, "kept_span_s": 0.0,
        "p50": None, "p95": None, "ge_50": 0, "ge_60": 0,
        "ge_50_pct": None, "ge_60_pct": None,
        "ge_50_per_min": None, "ge_60_per_min": None,
        "per_400_ms": None, "us_per_draw": None, "chunks": 0,
        "per_400_ms_all": None,
    }
    if not frames:
        return res
    last = frames[-1]
    sel = [t for t in frames if t >= last - window]
    res["n_images"] = len(sel)
    wins = content_windows(sel, curve)
    res["n_windows"] = len(wins)
    if not wins:
        return res
    res["span_s"] = round(sel[wins[-1][1]] - sel[wins[0][0]], 3)
    dr = sorted(w[2] for w in wins)
    res["draws_med"] = round(percentile(dr, 0.50), 0)
    res["draws_mean"] = round(sum(dr) / len(dr), 0)
    kept = [w for w in wins if band is None or band[0] <= w[2] <= band[1]]
    res["kept_windows"] = len(kept)
    if band is not None:
        res["kept_pct"] = round(100.0 * len(kept) / len(wins), 1)
    idx = set()
    for (i0, i1, _d) in kept:
        idx.update(range(i0, i1 + 1))
    res["kept"] = len(idx)
    if kept:
        # les images retenues ne sont pas contigues entre fenetres : l'ecart
        # entre la fin d'une fenetre et le debut de la suivante traverse des
        # images exclues et n'est pas une duree d'image. Chaque fenetre ne
        # fournit donc que ses ecarts internes.
        gaps = []
        span = 0.0
        for (i0, i1, _d) in kept:
            win_ts = sel[i0:i1 + 1]
            gaps.extend((b - a) * 1000.0 for a, b in zip(win_ts, win_ts[1:]))
            span += win_ts[-1] - win_ts[0]
        gaps.sort()
        mins = span / 60.0
        ge50 = sum(1 for g in gaps if g >= 50.0)
        ge60 = sum(1 for g in gaps if g >= 60.0)
        res.update(
            kept_span_s=round(span, 3),
            p50=round(percentile(gaps, 0.50), 1),
            p95=round(percentile(gaps, 0.95), 1),
            ge_50=ge50, ge_60=ge60,
            ge_50_pct=round(100.0 * ge50 / len(gaps), 1),
            ge_60_pct=round(100.0 * ge60 / len(gaps), 1),
            ge_50_per_min=round(ge50 / mins, 1) if mins > 0 else None,
            ge_60_per_min=round(ge60 / mins, 1) if mins > 0 else None,
        )
    # cout par draw : median des chunks de la fenetre (ms pour 400 draws)
    def med400(rows):
        vals = sorted(ms * 400.0 / n for (_t, _i, n, ms) in rows if n > 0)
        return (round(percentile(vals, 0.50), 2) if vals else None, len(vals))

    res["chunks"] = len(chunks)
    res["per_400_ms_all"] = med400(chunks)[0]
    if chunks:
        tmax = chunks[-1][0]
        win = [c for c in chunks if c[0] >= tmax - window]
        val, n = med400(win)
        res["per_400_ms"] = val
        res["us_per_draw"] = round(val * 1000.0 / 400.0, 1) if val is not None else None
        res["chunks_window"] = n
    return res


# ------------------------------------------------------------------- PNG / PGM

def read_png(path):
    """Decodeur PNG 8 bits RGB/RGBA, non entrelace -> (w, h, rgb bytes)."""
    data = Path(path).read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("pas un PNG")
    pos, idat = 8, bytearray()
    w = h = bd = ct = inter = None
    while pos < len(data):
        ln = struct.unpack(">I", data[pos:pos + 4])[0]
        typ = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + ln]
        pos += 12 + ln
        if typ == b"IHDR":
            w, h, bd, ct, _comp, _filt, inter = struct.unpack(">IIBBBBB", chunk)
        elif typ == b"IDAT":
            idat += chunk
        elif typ == b"IEND":
            break
    if not w or bd != 8 or ct not in (2, 6) or inter != 0:
        raise ValueError(f"PNG non supporte (w={w} bd={bd} ct={ct} inter={inter})")
    bpp = 3 if ct == 2 else 4
    stride = w * bpp
    raw = zlib.decompress(bytes(idat))
    out = bytearray(stride * h)
    prev = bytearray(stride)
    p = 0
    for y in range(h):
        ft = raw[p]
        p += 1
        line = bytearray(raw[p:p + stride])
        p += stride
        if ft == 1:
            for i in range(bpp, stride):
                line[i] = (line[i] + line[i - bpp]) & 255
        elif ft == 2:
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 255
        elif ft == 3:
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                line[i] = (line[i] + ((a + prev[i]) >> 1)) & 255
        elif ft == 4:
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                pp = a + b - c
                pa, pb, pc = abs(pp - a), abs(pp - b), abs(pp - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 255
        elif ft != 0:
            raise ValueError(f"filtre PNG {ft}")
        out[y * stride:(y + 1) * stride] = line
        prev = line
    if bpp == 4:
        rgb = bytearray(w * h * 3)
        for i in range(w * h):
            rgb[3 * i:3 * i + 3] = out[4 * i:4 * i + 3]
        return w, h, rgb
    return w, h, out


def write_png(path, w, h, rgb):
    raw = bytearray()
    stride = w * 3
    for y in range(h):
        raw.append(0)
        raw += rgb[y * stride:(y + 1) * stride]

    def chunk(typ, payload):
        return (struct.pack(">I", len(payload)) + typ + payload
                + struct.pack(">I", zlib.crc32(typ + payload) & 0xFFFFFFFF))

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr)
                           + chunk(b"IDAT", zlib.compress(bytes(raw), 6))
                           + chunk(b"IEND", b""))


def write_pgm(path, w, h, gray):
    with open(path, "wb") as fh:
        fh.write(b"P5\n%d %d\n255\n" % (w, h))
        fh.write(gray)


# ------------------------------------------------------------------------ OSD

def white_lines(w, h, rgb, top=280):
    """Groupes de lignes de texte blanc (les lignes rouges sont exclues)."""
    stride = w * 3
    counts = []
    for y in range(min(h, top)):
        row = rgb[y * stride:(y + 1) * stride]
        c = 0
        for x in range(0, w * 3, 3):
            if row[x] > 90 and row[x + 1] > 90 and row[x + 2] > 90:
                c += 1
        counts.append(c)
    ys = [y for y, c in enumerate(counts) if c >= 2]
    groups = []
    for y in ys:
        if groups and y <= groups[-1][-1] + 2:
            groups[-1].append(y)
        else:
            groups.append([y])
    return [(g[0], g[-1]) for g in groups if g[-1] - g[0] >= 6]


def crop_pgm(w, rgb, y0, y1, scale, path):
    y0 = max(0, y0 - 2)
    y1 = min(len(rgb) // (w * 3) - 1, y1 + 3)
    hh = y1 - y0 + 1
    gray = bytearray(w * hh)
    stride = w * 3
    for y in range(hh):
        row = rgb[(y0 + y) * stride:(y0 + y + 1) * stride]
        o = y * w
        for x in range(w):
            i = x * 3
            gray[o + x] = 255 if (row[i] > 90 and row[i + 1] > 90 and row[i + 2] > 90) else 0
    # agrandissement au plus proche
    big = bytearray(w * scale * hh * scale)
    bw = w * scale
    for y in range(hh):
        src = gray[y * w:(y + 1) * w]
        for sy in range(scale):
            o = (y * scale + sy) * bw
            for x in range(w):
                v = src[x]
                if v:
                    oo = o + x * scale
                    big[oo:oo + scale] = bytes([v]) * scale
    write_pgm(path, bw, hh * scale, big)


def tesseract_line(w, rgb, y0, y1, scale, tmpdir, idx):
    pgm = os.path.join(tmpdir, f"line-{idx}.pgm")
    crop_pgm(w, rgb, y0, y1, scale, pgm)
    try:
        out = subprocess.run(["tesseract", pgm, "stdout", "--psm", "7"],
                             capture_output=True, text=True, timeout=30)
        return " ".join(out.stdout.split())
    except (OSError, subprocess.SubprocessError):
        return ""


def decode_glyphs(w, h, rgb, y0, y1):
    """Decode exactement la police 3x5 du panneau (corrige 1/7 de tesseract)."""
    stride = w * 3
    x_min = None
    for y in range(y0, y1 + 1):
        row = rgb[y * stride:(y + 1) * stride]
        for x in range(w):
            i = x * 3
            if row[i] > 90 and row[i + 1] > 90 and row[i + 2] > 90:
                x_min = x
                break
        if x_min is not None:
            break
    if x_min is None:
        return "", 0.0
    line_h = y1 - y0 + 1
    scales = {max(1, round(line_h / 5.0)), max(1, round(line_h / 5.0) - 1),
              max(1, round(line_h / 5.0) + 1)}
    best_text, best_score = "", 0.0
    for scale in sorted(s for s in scales if 2 <= s <= 10):
        adv = 4 * scale
        for off in range(0, adv):
            x0 = x_min - off
            if x0 < 0:
                continue
            text, known, total = [], 0, 0
            blanks = 0
            for i in range(120):
                cx = x0 + i * adv
                if cx + 3 * scale > w:
                    break
                rows, ink = [], 0
                for r in range(5):
                    bits = 0
                    for c in range(3):
                        sx = cx + c * scale + scale // 2
                        sy = y0 + r * scale + scale // 2
                        if sy <= y1 and sx < w:
                            j = (sy * w + sx) * 3
                            if rgb[j] > 90 and rgb[j + 1] > 90 and rgb[j + 2] > 90:
                                bits |= 1 << (2 - c)
                                ink += 1
                    rows.append(bits)
                ch = FONT_INV.get(tuple(rows), "?") if ink else " "
                text.append(ch)
                if ink:
                    total += 1
                    if ch != "?":
                        known += 1
                    blanks = 0
                else:
                    blanks += 1
                    if blanks >= 3 and i > 4:
                        break
            score = known / total if total else 0.0
            txt = "".join(text).rstrip()
            if score > best_score or (score == best_score and len(txt) > len(best_text)):
                best_text, best_score = txt, score
    return best_text, best_score


LABELS = {
    "fps": r"(?:FPS|FFS|FES|FF5|FP5)\s*[:=]?\s*([0-9]+(?:[.,][0-9]+)?)",
    "min": r"(?:MIN|MIM|AIN|HIN)\s*[:=]?\s*([0-9]+(?:[.,][0-9]+)?)",
    "avg": r"(?:AVG|AUG|ALG|ALLG|AWG|ANG)\s*[:=]?\s*([0-9]+(?:[.,][0-9]+)?)",
    "max": r"(?:MAX|WAX|WAN|WAM|AAX|AAR|MAS)\s*[:=]?\s*([0-9]+(?:[.,][0-9]+)?)",
}


def num(s):
    return float(s.replace(",", "."))


def parse_fields(texts):
    got = {}
    for text in texts:
        up = text.upper()
        for key, pat in LABELS.items():
            if key in got:
                continue
            m = re.search(pat, up)
            if m:
                got[key] = num(m.group(1))
        if len(got) == 4:
            break
    return got


def ocr_osd(path, tmpdir):
    w, h, rgb = read_png(path)
    lines = white_lines(w, h, rgb)[:5]
    raw, decoded = [], []
    for y0, y1 in lines:
        raw.append(tesseract_line(w, rgb, y0, y1, 4, tmpdir, len(raw)))
        txt, score = decode_glyphs(w, h, rgb, y0, y1)
        if score >= 0.7 and len(txt) >= 4:
            decoded.append(txt)
    texts = decoded + raw
    fields = parse_fields(texts)
    # coherence : une valeur impossible signale une lecture fausse
    if all(k in fields for k in ("min", "avg", "max")) and not (
            fields["min"] <= fields["avg"] <= fields["max"]):
        fields = {}
    if not all(k in fields for k in ("fps", "min", "avg", "max")):
        # secours numerique : premiere ligne = FPS, seconde = MIN AVG MAX
        nums = []
        for t in (raw + decoded):
            nums.extend(num(x) for x in re.findall(r"\d+(?:[.,]\d+)?", t))
        if "fps" not in fields:
            cand = [v for v in nums[:4] if 5 <= v <= 240]
            if cand:
                fields["fps"] = cand[0]
        if not all(k in fields for k in ("min", "avg", "max")):
            tail = nums[-3:]
            if len(tail) == 3 and tail[0] <= tail[1] <= tail[2]:
                fields.setdefault("min", tail[0])
                fields.setdefault("avg", tail[1])
                fields.setdefault("max", tail[2])
    return {
        "size": [w, h], "tesseract": raw, "decoded": decoded,
        "fps": fields.get("fps"), "min": fields.get("min"),
        "avg": fields.get("avg"), "max": fields.get("max"),
    }


def measure_band(w, h, rgb, threshold=DEFAULT_BAND_MIN_PX):
    stride = w * 3
    rows = []
    for y in range(int(h * 0.6)):
        row = rgb[y * stride:(y + 1) * stride]
        c = 0
        for x in range(0, w * 3, 3):
            r, g, b = row[x], row[x + 1], row[x + 2]
            if r > 150 and r > g + b:
                c += 1
        rows.append(c)
    groups = []
    for y, c in enumerate(rows):
        if c >= 3:
            if groups and y == groups[-1][-1] + 1:
                groups[-1].append(y)
            else:
                groups.append([y])
    cand = [g for g in groups if 10 <= len(g) <= 50]
    pick = None
    for g in cand:
        if sum(rows[y] for y in g) >= 100:
            pick = g
            break
    if pick is None:
        pick = max(cand, key=lambda g: sum(rows[y] for y in g), default=None)
    if pick is None:
        return {"red_px": 0, "y0": None, "y1": None, "width_pct": 0.0,
                "area_pct": 0.0, "empty": True, "threshold_px": threshold,
                "present": False}
    y0, y1 = pick[0], pick[-1]
    total = sum(rows[y] for y in pick)
    best = max(rows[y] for y in pick)
    return {
        "red_px": total, "y0": y0, "y1": y1,
        "width_pct": round(100.0 * best / w, 1),
        "area_pct": round(100.0 * total / (w * (y1 - y0 + 1)), 1),
        "empty": total < threshold, "threshold_px": threshold, "present": True,
    }


# ------------------------------------------------------------------- reseau

def http_json(url, timeout=30):
    req = urllib.request.Request(url, headers={"Accept": "application/json"})
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return json.loads(resp.read().decode("utf-8"))


def download(url, dest, sha256=None, timeout=120):
    dest = Path(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    h = hashlib.sha256()
    with urllib.request.urlopen(url, timeout=timeout) as resp, open(dest, "wb") as fh:
        while True:
            chunk = resp.read(1 << 20)
            if not chunk:
                break
            fh.write(chunk)
            h.update(chunk)
    if sha256 and h.hexdigest().lower() != sha256.lower():
        raise ValueError(f"sha256 {h.hexdigest()} != {sha256} pour {dest}")
    return dest


def artifact_url(base, run_id, art):
    if art.get("download_url"):
        return base.rstrip("/") + art["download_url"]
    return (base.rstrip("/") + f"/api/runs/{urllib.parse.quote(run_id, safe='')}"
            f"/artifacts/{urllib.parse.quote(str(art['id']), safe='')}/content")


def shot_index(art):
    m = re.search(r"(\d+)", art.get("name") or art.get("filename") or "")
    return int(m.group(1)) if m else -1


def prepare(run_id, base, log_dir, shot_dir, log_override, shot_override):
    meta, metrics = {}, {}
    try:
        meta = http_json(f"{base}/api/runs/{urllib.parse.quote(run_id, safe='')}")
    except (urllib.error.URLError, TimeoutError, OSError):
        pass
    try:
        metrics = http_json(f"{base}/api/runs/{urllib.parse.quote(run_id, safe='')}/metrics")
    except (urllib.error.URLError, TimeoutError, OSError):
        pass
    arts = []
    if not (log_override and shot_override):
        data = http_json(f"{base}/api/runs/{urllib.parse.quote(run_id, safe='')}/artifacts")
        arts = data.get("data", data)
    log_path = Path(log_override) if log_override else None
    shot_path = Path(shot_override) if shot_override else None
    if log_path is None:
        logs = [a for a in arts if (a.get("name") or "").endswith("ps3base.log")]
        if not logs:
            raise FileNotFoundError("ps3base.log absent des artefacts")
        a = logs[0]
        log_path = Path(log_dir) / f"{run_id}.log"
        download(artifact_url(base, run_id, a), log_path, a.get("sha256"))
    if shot_path is None:
        shots = [a for a in arts if re.match(r"shot-\d+\.png$", a.get("name") or "")]
        if not shots:
            raise FileNotFoundError("aucune capture shot-*.png")
        a = max(shots, key=shot_index)
        shot_path = Path(shot_dir) / f"{run_id}-{a['name']}"
        download(artifact_url(base, run_id, a), shot_path, a.get("sha256"))
    return meta, metrics, log_path, shot_path


# -------------------------------------------------------------------- verdict

def judge(m, osd, band):
    checks = {
        "ge_60_zero": m.get("ge_60") == 0,
        "ge_50_lt_5": (m.get("ge_50_per_min") is not None
                       and m.get("ge_50_per_min") < 5),
        "p50_le_39": (m.get("p50") is not None and m.get("p50") <= 39.0),
        "band_empty": bool(band.get("empty")),
    }
    reasons = []
    if not checks["ge_60_zero"]:
        reasons.append(f">=60/min {m.get('ge_60_per_min')} != 0")
    if not checks["ge_50_lt_5"]:
        reasons.append(f">=50/min {m.get('ge_50_per_min')} >= 5")
    if not checks["p50_le_39"]:
        reasons.append(f"p50 {m.get('p50')} > 39")
    if not checks["band_empty"]:
        reasons.append(f"bande rouge {band.get('red_px')} px (non vide)")
    return ("OK" if all(checks.values()) else "KO"), checks, reasons


def run(run_id, args):
    base = (args.forge_url or os.environ.get("FORGE_URL") or DEFAULT_URL).rstrip("/")
    meta, metrics, log_path, shot_path = prepare(
        run_id, base, args.log_dir, args.shot_dir, args.log, args.shot)
    m = measure_log(log_path, args.window)
    content = measure_content(log_path, args.window, args.content_band)
    tmpdir = tempfile.mkdtemp(prefix="xbox-verdict-", dir="/tmp/opencode")
    try:
        w, h, rgb = read_png(shot_path)
        osd = ocr_osd(shot_path, tmpdir)
        band = measure_band(w, h, rgb, args.band_min_px)
    finally:
        shutil.rmtree(tmpdir, ignore_errors=True)
    verdict, checks, reasons = judge(m, osd, band)
    return {
        "run_id": run_id,
        "build_id": (meta.get("dll") or {}).get("build_id"),
        "scenario": meta.get("scenario_code"), "status": meta.get("status"),
        "forge_fps": (metrics.get("forge_metrics") or {}).get("fps", {}).get("presented")
        if metrics else None,
        "log": str(log_path), "shot": str(shot_path),
        "measure": m, "content": content, "osd": osd, "band": band,
        "verdict": verdict, "checks": checks, "reasons": reasons,
    }


def print_text(res):
    m, osd, band = res["measure"], res["osd"], res["band"]
    c = res.get("content") or {}
    def f(v, fmt="{:.1f}"):
        return "n/a" if v is None else fmt.format(v)
    print(f"MESURE n={m['n']} fps={f(m['fps'])} p50={f(m['p50'])} "
          f"p95={f(m['p95'])} p99={f(m['p99'])} ms "
          f"<=33.4={f(m['le_33_4_pct'])}% >=50/min={f(m['ge_50_per_min'])} "
          f">=60/min={f(m['ge_60_per_min'])} max={f(m['max'])}")
    if c.get("band"):
        tag = f"bande {c['band'][0]:.0f}-{c['band'][1]:.0f} draws"
        kept = f"retenu {f(c.get('kept_pct'))}% ({c['kept']}/{c['n_images']})"
        if c.get("kept_pct") is None:
            kept = f"retenu n/a ({c['kept']}/{c['n_images']})"
        p50 = f(c.get("p50"))
        if c.get("n_images") and c.get("p50") is None:
            p50 = "n/a"
        print(f"CONTENU draws/img med={f(c.get('draws_med'), '{:.0f}')} "
              f"moy={f(c.get('draws_mean'), '{:.0f}')} | {tag} : {kept} "
              f"p50={p50} p95={f(c.get('p95'))} "
              f">=50/min={f(c.get('ge_50_per_min'))} "
              f">=60/min={f(c.get('ge_60_per_min'))}")
    print(f"COUT {f(c.get('per_400_ms'), '{:.2f}')} ms/400 draws = "
          f"{f(c.get('us_per_draw'))} us/draw "
          f"(median {c.get('chunks_window', 0)}/{c.get('chunks', 0)} chunks)")
    band_txt = "VIDE" if band["empty"] else "NON VIDE"
    where = f"y{band['y0']}-{band['y1']}" if band.get("present") else "absente"
    print(f"OSD FPS={f(osd['fps'], '{:.0f}')} MIN={f(osd['min'], '{:.0f}')} "
          f"AVG={f(osd['avg'], '{:.0f}')} MAX={f(osd['max'])} "
          f"rouge={band['red_px']}px largeur={band['width_pct']}% "
          f"aire={band['area_pct']}% bande={band_txt} ({where})")
    detail = " ; ".join(res["reasons"]) if res["reasons"] else "tous les seuils"
    print(f"VERDICT {res['verdict']} — {detail}")


# ------------------------------------------------------------------- selftest

def selftest():
    tmp = tempfile.mkdtemp(prefix="xbox-verdict-selftest-", dir="/tmp/opencode")
    ok = True
    try:
        # 100 images, 99 intervalles : 94 x 20 ms, 3 x 55 ms, 2 x 65 ms.
        stamps, t = [], 0.0
        stamps.append(t)
        for i in range(99):
            if i < 94:
                t += 0.020
            elif i < 97:
                t += 0.055
            else:
                t += 0.065
            stamps.append(t)
        log = Path(tmp) / "fake.log"
        with open(log, "w", encoding="utf-8") as fh:
            for ts in stamps:
                fh.write(f"I {ts:12.6f} [1] noise\n")
                fh.write(f"I {ts:12.6f} [1] wgpu: submit(frame): enter\n")
        m = measure_log(log, 180)
        if m["n"] != 100 or m["ge_50"] != 5 or m["ge_60"] != 2:
            print(f"selftest KO mesure: n={m['n']} ge50={m['ge_50']} ge60={m['ge_60']}")
            ok = False

        shot = Path(tmp) / "shot-0.png"
        empty = Path(tmp) / "shot-empty.png"
        try:
            from PIL import Image, ImageDraw, ImageFont
            font = ImageFont.load_default(size=48)
            img = Image.new("RGB", (1920, 1080), (0, 0, 0))
            d = ImageDraw.Draw(img)
            d.text((12, 12), "FPS 25 40MS", font=font, fill=(255, 255, 255))
            d.text((12, 60), "MIN 35 AVG 39 MAX 114,5 MS", font=font, fill=(255, 255, 255))
            d.text((12, 336), "LVL 3 SPIKE 71MS/1F PIPE 0", font=font, fill=(255, 0, 0))
            img.save(shot)
            img2 = Image.new("RGB", (1920, 1080), (0, 0, 0))
            d2 = ImageDraw.Draw(img2)
            d2.text((12, 12), "FPS 25 40MS", font=font, fill=(255, 255, 255))
            d2.text((12, 60), "MIN 35 AVG 39 MAX 114,5 MS", font=font, fill=(255, 255, 255))
            d2.text((12, 336), "SPIKE: NONE YET", font=font, fill=(255, 255, 255))
            img2.save(empty)
            pil = True
        except Exception:
            w, h = 1920, 1080
            rgb = bytearray(w * h * 3)
            for y in range(336, 366):
                for x in range(12, 1901):
                    i = (y * w + x) * 3
                    rgb[i], rgb[i + 1], rgb[i + 2] = 255, 0, 0
            write_png(shot, w, h, rgb)
            write_png(empty, w, h, bytearray(w * h * 3))
            pil = False

        w, h, rgb = read_png(shot)
        band = measure_band(w, h, rgb)
        if band["red_px"] < 1000 or band["empty"]:
            print(f"selftest KO bande pleine: {band}")
            ok = False
        _, _, rgb0 = read_png(empty)
        band0 = measure_band(w, h, rgb0)
        if band0["red_px"] != 0 or not band0["empty"]:
            print(f"selftest KO bande vide: {band0}")
            ok = False

        if pil and shutil.which("tesseract"):
            osd = ocr_osd(shot, tmp)
            exp = {"fps": 25.0, "min": 35.0, "avg": 39.0, "max": 114.5}
            for k, v in exp.items():
                if osd.get(k) != v:
                    print(f"selftest KO ocr {k}: {osd.get(k)} != {v} ({osd['tesseract']})")
                    ok = False

        # --- normalisation par contenu : meme code, scenes differentes -----
        # Deux journaux synthetiques de MEME code (20 us/draw) : l'un pese
        # 1 000 draws/image, l'autre 1 450. Le p50 brut doit differer, la
        # bande 950-1150 doit les ramener au meme p50, et le cout par draw
        # (ms/400 draws) doit etre identique.
        if not selftest_content(tmp):
            ok = False

        if parse_band("950-1150") != (950.0, 1150.0):
            print("selftest KO parse_band 950-1150")
            ok = False
        if parse_band("off") is not None or parse_band("1150:950") != (950.0, 1150.0):
            print("selftest KO parse_band off/inverse")
            ok = False

        print("selftest OK" if ok else "selftest KO")
        return 0 if ok else 1
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


US_PER_DRAW = 20.0
BASE_MS = 8.0
MS_PER_DRAW = 0.012


def fake_scene_log(path, base_draws, accent_draws, accent_images,
                   n_images=1200, us_per_draw=US_PER_DRAW):
    """Journal synthetique : `accent_images` images a `accent_draws` en tete,
    le reste a `base_draws`. Meme code partout : duree d'image =
    BASE_MS + MS_PER_DRAW*draws, soit 20,0 ms a 1000 draws et 25,4 ms a 1450.
    `chunk` tous les 400 draws (8,0 ms / 400 = 20 us/draw), `drawprof2` tous
    les 1200 draws. Les segments font plus que MIN_CONTENT_FRAMES images,
    comme la derive de scene reelle (848 -> 1471 sur un run).
    """
    lines = []
    t, cum, nxt_dp, nxt_ch = 0.0, 0, 1200, 400
    for i in range(n_images):
        draws = accent_draws if i < accent_images else base_draws
        t += (BASE_MS + MS_PER_DRAW * draws) / 1000.0
        lines.append(f"I {t:12.6f} [ 1234] wgpu: submit(frame): enter\n")
        cum += draws
        while cum >= nxt_ch:
            ms = 400.0 * us_per_draw / 1000.0
            lines.append(f"I {t:12.6f} [ 1234] wgpu: chunk {nxt_ch // 400 - 1}: "
                         f"400 draws in {ms:.3f} ms "
                         f"({ms / 400.0:.3f} ms/draw)\n")
            nxt_ch += 400
        while cum >= nxt_dp:
            lines.append(f"I {t:12.6f} [ 1234] drawprof2: renderer draw: "
                         f"before mirror 8 us, mirror 12 us "
                         f"(per draw, {nxt_dp} draws)\n")
            nxt_dp += 1200
    Path(path).write_text("".join(lines), encoding="utf-8")
    return path


def selftest_content(tmp):
    """Selftest de la normalisation : p50 brut ecarte, p50 bande et cout egaux.

    Deux journaux de MEME code (20 us/draw), scene differente : le premier
    passe 200 images a 1450 draws puis 1000 a 1000 ; le second l'inverse
    (1000 a 1000 puis 200 a 1450). Le premier est donc leger 83 % du temps,
    le second lourd 83 %. p50 brut doit differer de plusieurs ms ; restreint a
    la bande 950-1150, les deux doivent revenir a ~20,0 ms (le cout d'une image
    a 1000 draws) ; le cout par draw doit etre identique.
    """
    ok = True
    band = DEFAULT_CONTENT_BAND
    light = fake_scene_log(Path(tmp) / "fake-1000.log", 1000, 1450, 200)
    heavy = fake_scene_log(Path(tmp) / "fake-1450.log", 1450, 1000, 200)
    raw_light = measure_content(light, 600.0, None)
    raw_heavy = measure_content(heavy, 600.0, None)
    light = measure_content(light, 600.0, band)
    heavy = measure_content(heavy, 600.0, band)
    if raw_light["p50"] is None or raw_heavy["p50"] is None or \
            abs(raw_light["p50"] - raw_heavy["p50"]) < 3.0:
        print(f"selftest KO p50 brut: {raw_light['p50']} / "
              f"{raw_heavy['p50']} (deux scenes differentes)")
        ok = False
    if light["per_400_ms"] is None or light["per_400_ms"] != heavy["per_400_ms"]:
        print(f"selftest KO cout/draw: {light['per_400_ms']} != "
              f"{heavy['per_400_ms']}")
        ok = False
    if abs((light["per_400_ms"] or 0) - 8.0) > 0.01:
        print(f"selftest KO cout/draw attendu 8,0 ms/400 : {light['per_400_ms']}")
        ok = False
    if light["p50"] is None or heavy["p50"] is None:
        print(f"selftest KO bande vide: light={light['p50']} heavy={heavy['p50']}")
        return False
    if abs(light["p50"] - heavy["p50"]) > 0.5:
        print(f"selftest KO bande: p50 {light['p50']} != {heavy['p50']}")
        ok = False
    if abs(light["p50"] - 20.0) > 0.5 or abs(heavy["p50"] - 20.0) > 0.5:
        print(f"selftest KO bande attendu 20,0 ms : light={light['p50']} "
              f"heavy={heavy['p50']}")
        ok = False
    if not light["kept_pct"] or not heavy["kept_pct"]:
        print(f"selftest KO retention: light={light['kept_pct']} "
              f"heavy={heavy['kept_pct']}")
        ok = False
    print(f"selftest contenu: p50 brut {raw_light['p50']} / {raw_heavy['p50']} ms"
          f" -> bande {light['p50']} / {heavy['p50']} ms, "
          f"retenu {light['kept_pct']}% / {heavy['kept_pct']}%, "
          f"cout {light['per_400_ms']} ms/400 draws")
    return ok


# ----------------------------------------------------------------------- main

def main(argv):
    ap = argparse.ArgumentParser(
        description="Verdict d'un run xbox/gta : cadence submit(frame) + OSD.")
    ap.add_argument("run_id", nargs="?", help="run id forge")
    ap.add_argument("--forge-url", default=None, help="defaut: $FORGE_URL")
    ap.add_argument("--window", type=float, default=DEFAULT_WINDOW,
                    help="fenetre en secondes (defaut 180)")
    ap.add_argument("--log", default=None, help="ps3base.log local (pas de telechargement)")
    ap.add_argument("--shot", default=None, help="capture locale (pas de telechargement)")
    ap.add_argument("--log-dir", default=DEFAULT_LOG_DIR)
    ap.add_argument("--shot-dir", default=DEFAULT_SHOT_DIR)
    ap.add_argument("--band-min-px", type=int, default=DEFAULT_BAND_MIN_PX,
                    help="seuil « bande vide » en pixels rouges (defaut 500)")
    ap.add_argument("--content-band", type=_band_arg,
                    default=DEFAULT_CONTENT_BAND,
                    metavar="LOW-HIGH",
                    help="bande de contenu en draws/image (defaut 950-1150, "
                         "« off » pour couper la normalisation)")
    ap.add_argument("--json", action="store_true", help="sortie JSON")
    ap.add_argument("--selftest", action="store_true")
    args = ap.parse_args(argv)

    if args.selftest:
        return selftest()
    if not args.run_id and not (args.log and args.shot):
        ap.error("run_id requis (ou --log et --shot)")
    run_id = args.run_id or "local"
    try:
        res = run(run_id, args)
    except FileNotFoundError as exc:
        print(f"xbox-verdict: artefact introuvable: {exc}", file=sys.stderr)
        return 2
    except (urllib.error.URLError, TimeoutError, OSError, ValueError) as exc:
        print(f"xbox-verdict: erreur: {exc}", file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps(res, indent=2, ensure_ascii=False))
    else:
        print_text(res)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
