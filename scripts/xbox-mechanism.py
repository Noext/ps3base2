#!/usr/bin/env python3
"""Juge le MÉCANISME d'une manche Xbox, famille par famille — pas le total bruité.

Usage :
  xbox-mechanism.py LEG [LEG...] [--json]
  xbox-mechanism.py --compare FROID CHAUD [--json]

Chaque LEG est un dossier de manche (ex. A1/) contenant le log
(ps3base.log, sinon nav.log, sinon ps3base-session.log) et frames.bin.
 --compare FROID CHAUD : les deux manches sont étiquetées froid/chaud et
le bloc de preuve compare cette paire (créations en jeu froid→chaud…).

Fenêtre « en jeu / en marche », identique pour tous : marche `ly-`
+5,2 s → +62,2 s (t_ly+at+5,0 .. t_ly+at+for ; convention xbox-spike-
verdict). Sans ly-, span observé de la manche, signalé.

Familles extraites (compteurs d'événements, présents en log/frames.bin) :
  pipelines : créations EN JEU = somme des sauts positifs de
              `pipelines (created N)` entre lignes counters de la fenêtre
              (base = 1re ligne counters dans la fenêtre, comme
              precreate-extract) ; SLOWCREATE shader/pipeline en marche
              (nombre + ms cumulées) et sur toute la manche ; lignes
              `shader dumped` en marche. SLOWCREATE ne loggue que les
              créations lentes : sa durée en marche est une borne basse.
  flip/finish : depuis frames.bin (gap > seuil) : >5/10/20/50 ms (+>100) ;
              `wait_ms` des lignes `framebudget` si présentes (n/moy/
              p95/max) ; « 3 vb » = frames GVBS1 à nb_vb==3 si le flux est
              apparié de façon cohérente, sinon compteur littéral log,
              sinon n/a (jamais estimé depuis vblanks/flip moyen).
  uploads   : `wtex`/`texcrea` cumulés en marche (lignes appels/trame de
              la fenêtre, deltas par ligne) + uploads/Mo du compteur
              `texture hash` : valeurs par frame sur blocs de 60 flips
              (remise à zéro par bloc dans la source) → cumul = Σ×60 ;
              Mo arrondis à 0,1 près par bloc dans le log (grossier).
  timer     : `wake_err_us` des lignes `timeres` en marche : n, p95, max.
  totaux    : spikes/min (gap >50 ms), max, p99.9, p99, p50, histogramme
              (<16.7 / 16.7-33.4 / 33.4-50 / 50-66.7 / ≥66.7 ms).
              frames.bin absent/inexploitable → repli compteurs log
              `rsx: flip … >50ms` (spikes/min et max exacts, seuils
              5/10/20 et quantiles/distribution = n/a, jamais inventés).

Sortie : tableau (lignes = compteurs, colonnes = manches) + bloc
« ce que le mécanisme prouve » (comparaison de la paire froid→chaud ou
des deux premières manches). Tolérant : absent/corrompu → `n/a`
(texte) / null (JSON), jamais de traceback. Stdlib uniquement.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
import struct
import sys

NA = "n/a"
LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")
REC_SIZE = 80
GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")
GVBS_REC = struct.Struct("<4q3q2Q2I")
HIST_BINS = ((0.0, 16.7), (16.7, 33.4), (33.4, 50.0), (50.0, 66.7), (66.7, float("inf")))

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_LY = re.compile(
    r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_COUNTERS = re.compile(
    r"counters:\s*draws\s+(\d+).*?pipelines\s+(\d+)(?:\s*\(created\s+(\d+)\))?")
RE_SLOW = re.compile(r"SLOWCREATE\s+(shader|pipeline)\b.*?([0-9]+(?:\.[0-9]+)?)\s*ms\b")
RE_DUMPED = re.compile(r"shader dumped:.*?(\d+)\s*words")
RE_APPELS = re.compile(r"appels/trame:.*?wtex=(\d+).*?texcrea=(\d+)")
RE_TEXHASH = re.compile(
    r"texture hash\s+[0-9.]+ per frame \([0-9.]+ MB,\s*[0-9.]+ ms\),\s*"
    r"unchanged by watch\s+[0-9.]+,\s*uploads\s+([0-9.]+)\s*\(([0-9.]+)\s*MB\)")
RE_FLIP = re.compile(
    r"rsx:\s*flip\s+([0-9]+)\s*\(buffer\s+[0-9]+\)\s*worst\s+"
    r"([0-9]+(?:\.[0-9]+)?)\s*ms,\s*>50ms\s+([0-9]+),\s*>100ms\s+([0-9]+)")
RE_FB_WAIT = re.compile(r"wait_ms\s*=\s*([0-9]+(?:\.[0-9]+)?)")
RE_WAKE = re.compile(r"wake_err_us\s*[:=]?\s*([0-9]+(?:\.[0-9]+)?)")
RE_3VB_LIT = re.compile(r"(?<![0-9A-Za-z_x])(3\s*vb)\b")


def fmt(v, nd=1):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def fmt_int(v):
    return NA if v is None else str(int(round(float(v))))


def quantile(sorted_vals, q):
    """Interpolation linéaire rang q*(n-1) (convention xbox-spike-verdict)."""
    if not sorted_vals:
        return None
    if len(sorted_vals) == 1:
        return sorted_vals[0]
    pos = q * (len(sorted_vals) - 1)
    lo = int(pos)
    hi = min(lo + 1, len(sorted_vals) - 1)
    frac = pos - lo
    return sorted_vals[lo] * (1.0 - frac) + sorted_vals[hi] * frac


def rnd(v, nd=3):
    return None if v is None else round(float(v), nd)


# --------------------------------------------------------------------- log

def scan_log(path):
    """Mono-passe tolérante sur un log : tous les compteurs mécanisme."""
    s = {"ly": [], "counters": [], "slow": [], "dumped": [], "appels": [],
         "texhash": [], "flips": [], "fb_waits": [], "wakes": [], "vb_lit": []}
    if not path or not os.path.isfile(path):
        return s
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return s
    with fh:
        for line in fh:
            m = RE_TS.match(line)
            if not m:
                continue
            t = float(m.group(1))
            ml = RE_LY.search(line)
            if ml:
                s["ly"].append((t, float(ml.group(1)), float(ml.group(2))))
            mc = RE_COUNTERS.search(line)
            if mc:
                created = int(mc.group(3)) if mc.group(3) is not None else int(mc.group(2))
                s["counters"].append((t, created))
                continue
            ms = RE_SLOW.search(line)
            if ms:
                s["slow"].append((t, ms.group(1), float(ms.group(2))))
                continue
            md = RE_DUMPED.search(line)
            if md:
                s["dumped"].append((t, int(md.group(1))))
                continue
            ma = RE_APPELS.search(line)
            if ma:
                s["appels"].append((t, int(ma.group(1)), int(ma.group(2))))
                continue
            mt = RE_TEXHASH.search(line)
            if mt:
                s["texhash"].append((t, float(mt.group(1)), float(mt.group(2))))
                continue
            mf = RE_FLIP.search(line)
            if mf:
                s["flips"].append((t, int(mf.group(1)), float(mf.group(2)),
                                   int(mf.group(3)), int(mf.group(4))))
                continue
            if "framebudget" in line:
                mw = RE_FB_WAIT.search(line)
                if mw:
                    s["fb_waits"].append((t, float(mw.group(1))))
            if "timeres" in line or "wake_err_us" in line:
                mk = RE_WAKE.search(line)
                if mk:
                    s["wakes"].append((t, float(mk.group(1))))
            if "flags" not in line and RE_3VB_LIT.search(line):
                s["vb_lit"].append(t)
    return s


def pick_log(legdir):
    for name in LOG_CANDIDATES:
        p = os.path.join(legdir, name)
        if os.path.isfile(p):
            return name, p
    return None, None


def find_window(legdir, primary_scan):
    """Fenêtre marche depuis ly- (dernier ly- du log principal, sinon des
    autres candidats) ; sinon None (l'appelant prend le span observé)."""
    scans = [primary_scan]
    if primary_scan["ly"]:
        t_line, at_s, for_s = primary_scan["ly"][-1]
    else:
        t_line = at_s = for_s = None
        for name in LOG_CANDIDATES:
            p = os.path.join(legdir, name)
            if os.path.isfile(p):
                sc = scan_log(p)
                if sc["ly"]:
                    t_line, at_s, for_s = sc["ly"][-1]
                    break
        if t_line is None:
            return None
    return {"lo": round(t_line + at_s + 5.0, 6),
            "hi": round(t_line + at_s + for_s, 6),
            "source": "ly- t=%.3f at=%.2fs for=%.2fs (+5,2..+62,2 s)"
                      % (t_line, at_s, for_s)}


# --------------------------------------------------------------- frames.bin

def parse_frames_bin(path):
    """GFRM1 (+GVBS1 apparié cohérent) → records [(t, gap_ms, nb_vb|None)].

    Même critères d'appariement que xbox-spike-verdict. records=None si
    en-tête absent ou fichier illisible (l'appelant retombe compteurs).
    """
    info = {"paired": False, "notes": []}
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except Exception as exc:
        info["notes"].append("frames.bin illisible (%s)" % exc)
        return None, info
    if len(data) < 8 or data[:8] != GFRM_MAGIC:
        info["notes"].append("frames.bin sans en-tête GFRM1 (lu %r)" % data[:8])
        return None, info
    body = data[8:]
    nblocks = len(body) // REC_SIZE
    if len(body) % REC_SIZE:
        info["notes"].append("queue partielle de %d o ignorée" % (len(body) % REC_SIZE))
    if nblocks < 2:
        info["notes"].append("frames.bin tronqué (%d enregistrement(s))" % nblocks)
        return [], info
    blocks = [body[i * REC_SIZE:(i + 1) * REC_SIZE] for i in range(nblocks)]
    paired, gvbs = False, []
    if nblocks >= 2:
        ok, cand = True, []
        for i in range(0, nblocks - 1, 2):
            v = GVBS_REC.unpack(blocks[i + 1])
            t_now, t_flip, nb_vb, vb_seq = v[0], v[3], v[7], v[8]
            if t_now <= 0 or (t_flip != -1 and t_flip < t_now) or nb_vb > 10000:
                ok = False
                break
            cand.append((nb_vb, vb_seq, t_flip))
        if ok and cand and all(cand[i][1] <= cand[i + 1][1]
                               for i in range(len(cand) - 1)):
            paired, gvbs = True, cand
    info["paired"] = paired
    if paired:
        holes = sum(1 for c in gvbs if c[2] == -1)
        if holes:
            info["notes"].append("%d flip(s) GVBS1 sans flip_done (t=-1) exclus du 3 vb" % holes)
        if nblocks % 2 == 1:
            info["notes"].append("dernier GFRM1 orphelin sans GVBS1 (run coupé en paire)")
        g_blocks = blocks[0::2]
    else:
        g_blocks = blocks
    records, bad = [], 0
    for idx, blk in enumerate(g_blocks):
        row = GFRM_REC.unpack(blk)
        t, gap = float(row[0]), float(row[1])
        if not (math.isfinite(t) and math.isfinite(gap)) or gap < 0:
            bad += 1
            continue
        nb_vb = gvbs[idx][0] if (paired and idx < len(gvbs) and gvbs[idx][2] != -1) else None
        records.append((t, gap, nb_vb))
    if bad:
        info["notes"].append("%d enregistrement(s) non finis/négatifs exclus" % bad)
    return records, info


# ------------------------------------------------------------------ manche

def counter_totals(flips, lo, hi):
    """Repli compteurs log : spikes>50 et max exacts, quantiles n/a."""
    out = {"usable": False, "notes": []}
    win = [f for f in flips if lo <= f[0] <= hi]
    if len(win) < 2:
        out["notes"].append("moins de 2 lignes flip dans la fenêtre")
        return out
    blocks = []
    for (t0, c0, _w0, _a0, _b0), (t1, c1, w1, a1, b1) in zip(win, win[1:]):
        delta = c1 - c0
        if delta < 0:
            delta = c1
        if delta <= 0 or t1 <= t0:
            continue
        blocks.append((delta, w1, a1, b1))
    if not blocks:
        out["notes"].append("aucun bloc de flips exploitable dans la fenêtre")
        return out
    total = sum(b[0] for b in blocks)
    duration = win[-1][0] - win[0][0]
    out.update({"usable": True, "images": total, "duration_s": round(duration, 3)})
    if all(b[2] is not None for b in blocks):
        out["spikes_n"] = sum(b[2] for b in blocks)
        out["ge100_n"] = sum(b[3] for b in blocks)
    if all(b[1] is not None for b in blocks):
        out["max_ms"] = round(max(b[1] for b in blocks), 3)
    return out


def analyze_leg(legdir):
    label = os.path.basename(os.path.abspath(legdir)) or "leg"
    d = {"leg": label, "path": legdir, "present": os.path.isdir(legdir),
         "log_source": None, "frames_source": NA, "window": None,
         "images": None, "duration_s": None, "notes": [], "issues": [],
         "pipelines": {"created_jumps_walk": None, "created_first_walk": None,
                       "created_last_walk": None, "created_first_all": None,
                       "created_last_all": None, "created_jumps_all": None,
                       "slow_walk": None, "slow_all_n": None, "slow_all_ms": None,
                       "dumped_walk_n": None, "dumped_walk_words": None},
         "flip": {"gt5": None, "gt10": None, "gt20": None, "gt50": None,
                  "gt100": None, "wait_ms": None, "n_3vb": None,
                  "n_3vb_base": None, "pct_3vb": None, "n_3vb_source": None},
         "uploads": {"wtex_walk": None, "texcrea_walk": None,
                     "tex_uploads_walk": None, "tex_mb_walk": None,
                     "tex_blocks_walk": None},
         "timer": {"wake_err_us_n": None, "p95_us": None, "max_us": None},
         "totals": {"spikes_per_min": None, "max_ms": None, "p999_ms": None,
                    "p99_ms": None, "p50_ms": None, "hist": None, "hist_pct": None}}
    if not d["present"]:
        d["issues"].append("dossier de manche absent")
        return d
    try:
        return _analyze_leg_inner(legdir, d)
    except Exception as exc:  # tolérant : jamais de traceback par manche
        d["issues"].append("erreur d'analyse (%s)" % exc)
        return d


def _analyze_leg_inner(legdir, d):
    log_name, log_path = pick_log(legdir)
    d["log_source"] = log_name
    scan = scan_log(log_path) if log_path else {"ly": [], "counters": [],
            "slow": [], "dumped": [], "appels": [], "texhash": [], "flips": [],
            "fb_waits": [], "wakes": [], "vb_lit": []}
    if log_name is None:
        d["issues"].append("aucun log (%s)" % "/".join(LOG_CANDIDATES))

    fpath = os.path.join(legdir, "frames.bin")
    records, finfo = (None, {"paired": False, "notes": []})
    if os.path.isfile(fpath):
        records, finfo = parse_frames_bin(fpath)
        d["notes"].extend(finfo["notes"])
    else:
        d["notes"].append("pas de frames.bin")

    win = find_window(legdir, scan)
    if win is None:
        # span observé : frames sinon compteurs log sinon flips
        if records:
            win = {"lo": records[0][0], "hi": records[-1][0],
                   "source": "span frames.bin (pas de ly-)"}
        elif scan["counters"]:
            win = {"lo": scan["counters"][0][0], "hi": scan["counters"][-1][0],
                   "source": "span counters log (pas de ly-)"}
        elif scan["flips"]:
            win = {"lo": scan["flips"][0][0], "hi": scan["flips"][-1][0],
                   "source": "span flips log (pas de ly-)"}
        else:
            d["issues"].append("fenêtre indéterminable (ni ly-, ni données)")
            return d
        d["issues"].append("fenêtre = span observé (pas de ly-)")
    d["window"] = win
    lo, hi = win["lo"], win["hi"]

    def inwin(t):
        return lo <= t <= hi

    # --- pipelines ---------------------------------------------------
    pin = d["pipelines"]
    cnts = [(t, c) for (t, c) in scan["counters"] if inwin(t)]
    if len(cnts) >= 1:
        jumps = sum(max(0, b[1] - a[1]) for a, b in zip(cnts, cnts[1:]))
        pin["created_jumps_walk"] = jumps if len(cnts) >= 2 else 0
        pin["created_first_walk"] = cnts[0][1]
        pin["created_last_walk"] = cnts[-1][1]
    else:
        d["notes"].append("aucune ligne counters dans la fenêtre : créations en jeu n/a")
    if scan["counters"]:
        call = scan["counters"]
        pin["created_first_all"] = call[0][1]
        pin["created_last_all"] = call[-1][1]
        pin["created_jumps_all"] = sum(max(0, b[1] - a[1])
                                       for a, b in zip(call, call[1:]))
    slow_walk = [(k, v) for (t, k, v) in scan["slow"] if inwin(t)]
    if scan["slow"] or slow_walk:
        pin["slow_walk"] = {
            "n": len(slow_walk),
            "shader_n": sum(1 for k, _v in slow_walk if k == "shader"),
            "pipeline_n": sum(1 for k, _v in slow_walk if k == "pipeline"),
            "shader_ms": rnd(sum(v for k, v in slow_walk if k == "shader"), 1),
            "pipeline_ms": rnd(sum(v for k, v in slow_walk if k == "pipeline"), 1),
            "total_ms": rnd(sum(v for _k, v in slow_walk), 1)}
        pin["slow_all_n"] = len(scan["slow"])
        pin["slow_all_ms"] = rnd(sum(v for _t, _k, v in scan["slow"]), 1)
    dum = [(t, w) for (t, w) in scan["dumped"] if inwin(t)]
    if scan["dumped"] or dum:
        pin["dumped_walk_n"] = len(dum)
        pin["dumped_walk_words"] = sum(w for _t, w in dum)

    # --- uploads -------------------------------------------------------
    up = d["uploads"]
    apps = [(t, w, x) for (t, w, x) in scan["appels"] if inwin(t)]
    if scan["appels"]:
        up["wtex_walk"] = sum(w for _t, w, _x in apps)
        up["texcrea_walk"] = sum(x for _t, _w, x in apps)
    texs = [(t, u, mb) for (t, u, mb) in scan["texhash"] if inwin(t)]
    if scan["texhash"]:
        up["tex_blocks_walk"] = len(texs)
        up["tex_uploads_walk"] = rnd(sum(u for _t, u, _mb in texs) * 60.0, 1)
        up["tex_mb_walk"] = rnd(sum(mb for _t, _u, mb in texs) * 60.0, 2)

    # --- timer + framebudget -------------------------------------------
    wakes = [v for (t, v) in scan["wakes"] if inwin(t)]
    if wakes:
        d["timer"] = {"wake_err_us_n": len(wakes),
                      "p95_us": rnd(quantile(sorted(wakes), 0.95), 1),
                      "max_us": rnd(max(wakes), 1)}
    fbs = [v for (t, v) in scan["fb_waits"] if inwin(t)]
    if fbs:
        d["flip"]["wait_ms"] = {
            "n": len(fbs), "mean_ms": rnd(sum(fbs) / len(fbs), 3),
            "p95_ms": rnd(quantile(sorted(fbs), 0.95), 3),
            "max_ms": rnd(max(fbs), 3)}

    # --- flip/totaux : frames.bin sinon compteurs -----------------------
    metrics_done = False
    if records:
        wrecs = [(t, g, nb) for (t, g, nb) in records if inwin(t)]
        if len(wrecs) >= 2:
            gaps = sorted(g for _t, g, _nb in wrecs)
            duration = wrecs[-1][0] - wrecs[0][0]
            if duration > 0:
                metrics_done = True
                d["frames_source"] = "frames.bin GFRM1%s" % ("+GVBS1" if finfo["paired"] else "")
                d["images"] = len(wrecs)
                d["duration_s"] = rnd(duration, 3)
                fl = d["flip"]
                for key, thr in (("gt5", 5.0), ("gt10", 10.0), ("gt20", 20.0),
                                 ("gt50", 50.0), ("gt100", 100.0)):
                    fl[key] = sum(1 for g in gaps if g > thr)
                nb3 = [nb for _t, _g, nb in wrecs if nb is not None]
                if nb3:
                    fl["n_3vb"] = sum(1 for nb in nb3 if nb == 3)
                    fl["n_3vb_base"] = len(nb3)
                    fl["pct_3vb"] = rnd(100.0 * fl["n_3vb"] / len(nb3), 3)
                    fl["n_3vb_source"] = "frames.bin GVBS1 nb_vb==3"
                elif finfo["paired"]:
                    d["notes"].append("GVBS1 apparié mais aucun nb_vb exploitable : 3 vb n/a")
                hist = []
                for blo, bhi in HIST_BINS:
                    hist.append(sum(1 for g in gaps if blo <= g < bhi))
                d["totals"] = {
                    "spikes_per_min": rnd(fl["gt50"] * 60.0 / duration, 2),
                    "max_ms": rnd(gaps[-1], 2),
                    "p999_ms": rnd(quantile(gaps, 0.999), 2),
                    "p99_ms": rnd(quantile(gaps, 0.99), 2),
                    "p50_ms": rnd(quantile(gaps, 0.50), 2),
                    "hist": hist,
                    "hist_pct": [rnd(100.0 * h / len(gaps), 2) for h in hist]}
            else:
                d["notes"].append("durée nulle dans la fenêtre frames.bin")
        else:
            d["notes"].append("frames.bin inexploitable dans la fenêtre (%d images)" % len(wrecs))
    if not metrics_done and scan["flips"]:
        m = counter_totals(scan["flips"], lo, hi)
        d["notes"].extend(m["notes"])
        if m["usable"]:
            metrics_done = True
            d["frames_source"] = "compteurs log (>50ms/bloc)"
            d["images"] = m.get("images")
            d["duration_s"] = m.get("duration_s")
            if m.get("spikes_n") is not None:
                d["flip"]["gt50"] = m["spikes_n"]
                d["flip"]["gt100"] = m.get("ge100_n")
                if m.get("duration_s"):
                    d["totals"]["spikes_per_min"] = rnd(
                        m["spikes_n"] * 60.0 / m["duration_s"], 2)
            d["totals"]["max_ms"] = m.get("max_ms")
            d["notes"].append(
                "repli compteurs : seuils 5/10/20 ms, p99.9/p99/p50/distribution = n/a")
    if not metrics_done:
        d["issues"].append("aucune donnée flip exploitable (ni frames.bin ni flips log)")

    # 3 vb littéral log si pas de GVBS1 exploitable
    if d["flip"]["n_3vb"] is None:
        lit = [t for t in scan["vb_lit"] if inwin(t)]
        if lit:
            d["flip"]["n_3vb"] = len(lit)
            d["flip"]["n_3vb_source"] = "log littéral « 3 vb »"
        elif finfo["paired"]:
            d["notes"].append("3 vb : pas de GVBS1 exploitable ni de compteur littéral")
        else:
            d["notes"].append("3 vb : pas de GVBS1 apparié ni de compteur littéral log")
    if d["issues"]:
        pass
    return d


# -------------------------------------------------------------------- preuve

def _arrow(label, a, b, unit, nd=1):
    if a is None or b is None:
        return None
    return "%s %s → %s %s" % (label, fmt(a, nd), fmt(b, nd), unit)


def proof_lines(legs, pair_idx):
    """Bloc « ce que le mécanisme prouve » — uniquement des comparaisons
    calculables entre la paire désignée (froid→chaud si --compare)."""
    if pair_idx is None or len(legs) < 2:
        return ["mécanisme : une seule manche — aucune comparaison "
                "(fournir deux manches ou --compare froid chaud pour prouver)"]
    i, j = pair_idx
    A, B = legs[i], legs[j]
    la, lb = A["leg"], B["leg"]
    out, missing = [], []

    fa = A["pipelines"].get("created_first_all")
    fb = B["pipelines"].get("created_first_all")
    if fa is not None and fb is not None and fa != fb and (fa <= 3 or fb > 3):
        out.append("created au 1er counters : %s=%s → %s=%s (%s)"
                   % (la, fmt_int(fa), lb, fmt_int(fb),
                      "seconde manche démarre avec le cache chaud hérité"
                      if fb > fa else "seconde manche repart à froid"))
    a = A["pipelines"]["created_jumps_walk"]
    b = B["pipelines"]["created_jumps_walk"]
    if a is not None and b is not None:
        if b == 0 and a > 0:
            verdict = "0 création dans la seconde manche → cache efficace"
        elif b < a:
            verdict = "créations en jeu en baisse dans la seconde manche"
        elif b > a:
            verdict = "créations en jeu en hausse dans la seconde manche"
        else:
            verdict = "créations en jeu inchangées"
        out.append("pipelines en jeu : %s=%s → %s=%s (%s, %s)"
                   % (la, fmt_int(a), lb, fmt_int(b),
                      ("%+d" % (b - a)) if b != a else "Δ0", verdict))
    else:
        missing.append("créations en jeu (counters absents)")

    sa = (A["pipelines"]["slow_walk"] or {}).get("total_ms")
    sb = (B["pipelines"]["slow_walk"] or {}).get("total_ms")
    if sa is not None and sb is not None:
        if sa == 0 and sb == 0:
            out.append("créations lentes en jeu : 0 ms des deux côtés → le coût "
                       "pipeline est au boot/chargement, pas en marche "
                       "(SLOWCREATE ne loggue que les lentes : borne basse)")
        else:
            out.append("durée SLOWCREATE en jeu : %s → %s ms (%s)"
                       % (fmt(sa, 1), fmt(sb, 1),
                          "réduite" if sb < sa else ("en hausse" if sb > sa else "inchangée")))
    else:
        missing.append("durée SLOWCREATE en jeu")

    da = A["pipelines"]["dumped_walk_n"]
    db = B["pipelines"]["dumped_walk_n"]
    if da is not None and db is not None:
        out.append("shader dumped en jeu : %s=%s → %s=%s" % (la, fmt_int(da), lb, fmt_int(db)))
    else:
        missing.append("shader dumped en jeu")

    for label, va, vbv, unit, nd in (
            ("max", A["totals"]["max_ms"], B["totals"]["max_ms"], "ms", 1),
            ("p99.9", A["totals"]["p999_ms"], B["totals"]["p999_ms"], "ms", 1),
            ("spikes/min", A["totals"]["spikes_per_min"], B["totals"]["spikes_per_min"], "/min", 1)):
        s = _arrow(label, va, vbv, unit, nd)
        if s:
            out.append(s)
        else:
            missing.append("%s (pas de distribution commune)" % label)

    wa = A["uploads"]["wtex_walk"]
    wb = B["uploads"]["wtex_walk"]
    if wa is not None and wb is not None:
        extra = ""
        if wa:
            extra = " (×%.1f)" % (wb / wa) if wa else ""
        out.append("wtex en marche : %s=%s → %s=%s%s%s"
                   % (la, fmt_int(wa), lb, fmt_int(wb), extra,
                      " — trafic texture en hausse" if wb > wa else
                      (" — trafic texture en baisse" if wb < wa else "")))
    else:
        missing.append("wtex en marche")

    for label, va, vbv, unit in (
            ("3 vb", A["flip"]["n_3vb"], B["flip"]["n_3vb"], ""),
            ("wake_err_us p95", A["timer"]["p95_us"], B["timer"]["p95_us"], "µs")):
        s = _arrow(label, va, vbv, unit, 1) if va is not None and vbv is not None else None
        if s:
            out.append(s)
        else:
            missing.append(label)
    wm_a = (A["flip"]["wait_ms"] or {}).get("p95_ms")
    wm_b = (B["flip"]["wait_ms"] or {}).get("p95_ms")
    s = _arrow("wait_ms p95 (framebudget)", wm_a, wm_b, "ms", 3)
    if s:
        out.append(s)
    else:
        missing.append("wait_ms (framebudget absent)")

    if len(legs) > 2:
        others = []
        for k, leg in enumerate(legs):
            if k in (i, j):
                continue
            others.append("%s créations=%s max=%s spikes/min=%s wtex=%s" % (
                leg["leg"], fmt_int(leg["pipelines"]["created_jumps_walk"]),
                fmt(leg["totals"]["max_ms"], 1), fmt(leg["totals"]["spikes_per_min"], 1),
                fmt_int(leg["uploads"]["wtex_walk"])))
        out.append("autres manches : " + " ; ".join(others))
    if missing:
        out.append("n/a (non prouvable ici) : " + ", ".join(missing))
    return out


# -------------------------------------------------------------------- rendu

def rows_for(leg):
    p, f, u, t, tot = (leg["pipelines"], leg["flip"], leg["uploads"],
                       leg["timer"], leg["totals"])
    sw = p["slow_walk"] or {}
    wm = f["wait_ms"] or {}
    hist = tot["hist"] or [None] * 5
    hist_pct = tot["hist_pct"] or [None] * 5
    rows = [
        ("**pipelines**", None),
        ("créations en jeu (sauts created)", fmt_int(p["created_jumps_walk"])),
        ("created 1re→dernière ligne fenêtre",
         (NA if p["created_first_walk"] is None
          else "%s→%s" % (fmt_int(p["created_first_walk"]), fmt_int(p["created_last_walk"])))),
        ("créations totales manche (sauts, 1re→dernière)",
         (NA if p.get("created_first_all") is None
          else "%s→%s (%s)" % (fmt_int(p["created_first_all"]), fmt_int(p["created_last_all"]),
                               fmt_int(p.get("created_jumps_all"))))),
        ("SLOWCREATE en jeu (n / ms cumul.)",
         (NA if p["slow_walk"] is None else "%s / %s" % (fmt_int(sw.get("n")), fmt(sw.get("total_ms"), 1)))),
        ("dont shader ms / pipeline ms",
         (NA if p["slow_walk"] is None else "%s / %s" % (fmt(sw.get("shader_ms"), 1), fmt(sw.get("pipeline_ms"), 1)))),
        ("SLOWCREATE total manche (n / ms)", 
         (NA if p["slow_all_n"] is None else "%s / %s" % (fmt_int(p["slow_all_n"]), fmt(p["slow_all_ms"], 1)))),
        ("shader dumped en jeu (n)", fmt_int(p["dumped_walk_n"])),
        ("**flip/finish**", None),
        ("gap >5 ms", fmt_int(f["gt5"])),
        ("gap >10 ms", fmt_int(f["gt10"])),
        ("gap >20 ms", fmt_int(f["gt20"])),
        ("gap >50 ms", fmt_int(f["gt50"])),
        ("gap >100 ms", fmt_int(f["gt100"])),
        ("wait_ms p95/max (framebudget)",
         (NA if not wm else "%s / %s" % (fmt(wm.get("p95_ms"), 3), fmt(wm.get("max_ms"), 3)))),
        ("« 3 vb » (%s)" % (f["n_3vb_source"] or "source absente"),
         (NA if f["n_3vb"] is None else
          ("%s/%s (%s%%)" % (fmt_int(f["n_3vb"]), fmt_int(f["n_3vb_base"]), fmt(f["pct_3vb"], 1))
           if f["n_3vb_base"] else fmt_int(f["n_3vb"])))),
        ("**uploads**", None),
        ("wtex en marche", fmt_int(u["wtex_walk"])),
        ("texcrea en marche", fmt_int(u["texcrea_walk"])),
        ("uploads texture hash en marche (Σ×60)", fmt(u["tex_uploads_walk"], 1)),
        ("Mo uploadés en marche (Σ×60)", fmt(u["tex_mb_walk"], 2)),
        ("**timer**", None),
        ("wake_err_us n / p95 / max",
         (NA if t["wake_err_us_n"] is None else "%s / %s / %s µs"
          % (fmt_int(t["wake_err_us_n"]), fmt(t["p95_us"], 1), fmt(t["max_us"], 1)))),
        ("**totaux**", None),
        ("images / durée fenêtre (s)",
         (NA if leg["images"] is None else "%s / %s" % (fmt_int(leg["images"]), fmt(leg["duration_s"], 2)))),
        ("spikes/min (>50 ms)", fmt(tot["spikes_per_min"], 1)),
        ("max (ms)", fmt(tot["max_ms"], 1)),
        ("p99.9 (ms)", fmt(tot["p999_ms"], 1)),
        ("p99 (ms)", fmt(tot["p99_ms"], 1)),
        ("p50 (ms)", fmt(tot["p50_ms"], 1)),
        ("histo <16.7/16.7–33.4/33.4–50/50–66.7/≥66.7 (%)",
         " / ".join(NA if h is None else "%s (%s%%)" % (fmt_int(h), fmt(pc, 1))
                    for h, pc in zip(hist, hist_pct))),
    ]
    return rows


def render_text(legs, proof):
    heads = [leg["leg"] for leg in legs]
    lines = ["| métrique | " + " | ".join(heads) + " |",
             "|" + "---|" * (len(heads) + 1)]
    all_rows = [rows_for(leg) for leg in legs]
    for idx in range(len(all_rows[0])):
        label = all_rows[0][idx][0]
        cells = []
        for r in all_rows:
            cells.append(r[idx][1] if r[idx][1] is not None else "—")
        lines.append("| %s | %s |" % (label, " | ".join(cells)))
    lines.append("")
    for leg in legs:
        w = leg["window"]
        wtxt = ("fenêtre [%s..%s] %s" % (fmt(w["lo"], 2), fmt(w["hi"], 2), w["source"])
                if w else "fenêtre n/a")
        note = (" | notes : " + "; ".join(leg["notes"])) if leg["notes"] else ""
        issue = (" | problèmes : " + "; ".join(leg["issues"])) if leg["issues"] else ""
        lines.append("%s [%s, log %s] %s%s%s" % (
            leg["leg"], leg["frames_source"], leg["log_source"] or NA, wtxt, note, issue))
    lines.append("")
    lines.append("--- ce que le mécanisme prouve ---")
    lines.extend("· " + p for p in proof)
    return "\n".join(lines)


# --------------------------------------------------------------------- main

def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Mécanisme par famille d'une ou plusieurs manches Xbox "
                    "(pipelines, flip/finish, uploads, timer, totaux).")
    ap.add_argument("legs", nargs="*", help="dossiers de manche (log + frames.bin)")
    ap.add_argument("--compare", nargs=2, metavar=("FROID", "CHAUD"),
                    help="paire froid→chaud pour le bloc de preuve")
    ap.add_argument("--json", action="store_true", help="sortie JSON au lieu du texte")
    args = ap.parse_args(argv)

    leg_paths = list(args.legs)
    pair = None
    if args.compare:
        cold, warm = args.compare
        for p in (cold, warm):
            if os.path.abspath(p) not in [os.path.abspath(x) for x in leg_paths]:
                leg_paths.append(p)
        pair_paths = (os.path.abspath(cold), os.path.abspath(warm))
    else:
        pair_paths = None
    if not leg_paths:
        leg_paths = ["."]

    legs = []
    for p in leg_paths:
        try:
            legs.append(analyze_leg(p))
        except Exception as exc:  # filet par manche
            legs.append({"leg": os.path.basename(os.path.abspath(p)) or "leg",
                         "path": p, "present": False, "log_source": None,
                         "frames_source": NA, "window": None, "images": None,
                         "duration_s": None, "notes": [],
                         "issues": ["erreur interne (%s)" % exc],
                         "pipelines": {}, "flip": {}, "uploads": {},
                         "timer": {}, "totals": {}})
    # étiquettes uniques si même basename (ex. --compare X/A X/A impossible, mais sûr)
    seen = {}
    for leg in legs:
        base = leg["leg"]
        if base in seen:
            seen[base] += 1
            leg["leg"] = "%s#%d" % (base, seen[base])
        else:
            seen[base] = 1

    if pair_paths:
        idx = {}
        for k, leg in enumerate(legs):
            idx.setdefault(os.path.abspath(leg["path"]), k)
        pair = (idx.get(pair_paths[0], 0), idx.get(pair_paths[1], 1 if len(legs) > 1 else 0))
    elif len(legs) >= 2:
        pair = (0, 1)

    try:
        proof = proof_lines(legs, pair)
    except Exception as exc:
        proof = ["mécanisme : preuve indisponible (%s)" % exc]

    if args.json:
        payload = {
            "legs": legs,
            "compare": ({"cold": legs[pair[0]]["leg"], "warm": legs[pair[1]]["leg"]}
                        if pair and len(legs) >= 2 else None),
            "window_protocol": "ly- +5,2 -> +62,2 s (t_ly+at+5,0 .. t_ly+at+for), identique tous bras",
            "proof": proof,
        }
        print(json.dumps(payload, indent=2, ensure_ascii=False, default=str))
        return 0
    print(render_text(legs, proof))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # filet ultime : n/a, jamais de traceback
        print("mécanisme : n/a (%s)" % exc)
        sys.exit(0)
