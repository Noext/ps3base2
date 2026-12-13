#!/usr/bin/env python3
"""Δ `draw` B−A (ms/image) + décomposition `record` — aucun run, lecture seule.

Usage :
  xbox-record-delta.py SESSION [--exclude NOM ...] [--json] [--bootstrap N] [--block L]
  xbox-record-delta.py --arms DIR_A DIR_B [--json] ...

Critère des leviers de `record` (RECORD-PLAN) : `Δ draw ms` (mécanisme) —
IC95 exclut 0 et ≥ 1 ms/img — à lire avec `% ≥3 vb` / `% ≥4 vb`
(xbox-vb-dist.py). Cet outil ne mesure que le Δ draw et son attribution.

Par manche (fenêtre marche `ly-` +5,2→+62,2 s, span signalé sinon) :
  - `draw` par image (frames.bin GFRM1, `draw`@2) : n, moyenne, médiane,
    IC95 bootstrap blocs circulaires L=10 (moyenne et médiane) ;
  - séries instrumentées si présentes, jamais inventées :
    `record`/`bind`/`pipeline` (lignes `phases:` du log, ms/image moyenne
    sur 60 frames, ou `timers:`), `stageu` (colonne CSV `stageu_us`,
    période CSV complète — pas d'horloge commune, jamais appariée aux
    images), `before`/`mirror` µs/draw cumulés (`drawprof2:`).
Par bras (pool ; manches concaténées dans l'ordre temporel) : mêmes
statistiques. Comparaison Δ = B−A : Δ draw (ms et %), IC95, et nombre
d'images/bras requis pour détecter 1 ms et 0,5 ms (puissance 80 %,
α=5 %, σ poolée, × facteur de blocs DEFF=1+2Σρ₁..₉).

Décomposition (si `record` des deux bras) :
  Δdraw = Δrecord + reste, part de `record` en %. `bind`/`stageu`
  restent informatifs, hors décomposition (bind ⊂ textures+ubo ≠ record).

Sortie texte : 3 lignes tête (`Δ draw`, `IC`, `conclusion mécanisme`)
puis détail. `--json` : même contenu structuré.

Tolérant : tout absent/corrompu → `n/a`, jamais de traceback. Exit 0.
Stdlib uniquement. Lecture seule, aucun run.
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import os
import random
import re
import struct
import sys

NA = "n/a"
ABBA = ("A1", "B1", "B2", "A2")
SIMPLE = ("A", "B")
BLOCK = 10            # longueur de bloc bootstrap (φ≈10, LIVE-POWER)
SEED = 20261213
Z_ALPHA = 1.959963984540054   # Φ⁻¹(0,975)
Z_POWER80 = 0.8416212335729143  # Φ⁻¹(0,80)
DETECT_MS = (1.0, 0.5)
MIN_SIGNIF_MS = 1.0   # RECORD-PLAN : IC95 exclut 0 et ≥ 1 ms/img

LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")
GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")   # t, gap, draw@2, ..., draws@13 (80 o)
GVBS_REC = struct.Struct("<4q3q2Q2I")
REC_SIZE = 80
SERIES = ("draw", "record", "bind", "pipeline", "stageu", "before", "mirror")

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_LY = re.compile(
    r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_PHASES = re.compile(r"\bphases:\s*(.*)$")
RE_PH_RECORD = re.compile(r"\brecord\s+([0-9]+(?:\.[0-9]+)?)")
RE_PH_BIND = re.compile(r"\(bind\s+([0-9]+(?:\.[0-9]+)?)\)")
RE_PH_PIPE = re.compile(r"\bpipeline\s+([0-9]+(?:\.[0-9]+)?)")
RE_TIMERS = re.compile(r"\btimers?\b\s*[:=]?\s*(.*)$", re.I)
RE_TM_KV = re.compile(r"\b(record|bind|stageu|pipeline)\s*[=:]\s*([0-9]+(?:\.[0-9]+)?)")
# drawprof2: "before mirror B us, mirror M us (per draw, N draws)" =
# moyennes cumulées depuis le boot (t_/n, source rsx_renderer.cpp) en µs/draw.
RE_DRAWPROF = re.compile(
    r"before mirror\s+([0-9]+(?:\.[0-9]+)?)\s*us,\s*mirror\s+"
    r"([0-9]+(?:\.[0-9]+)?)\s*us\s*\(per draw,\s*(\d+)\s*draws\)")


def fmt(v, nd=3):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def fmt_signed(v, nd=3):
    return NA if v is None else ("%+.*f" % (nd, float(v)))


def fmt_pct(v, nd=1):
    return NA if v is None else ("%+.*f%%" % (nd, float(v)))


def fmt_n(v):
    return NA if v is None else ("{:,}".format(int(round(float(v))))).replace(",", " ")


def quantile(sorted_vals, q):
    """Interpolation linéaire rang q*(n-1) (convention des outils)."""
    if not sorted_vals:
        return None
    if len(sorted_vals) == 1:
        return sorted_vals[0]
    pos = q * (len(sorted_vals) - 1)
    lo = int(pos)
    hi = min(lo + 1, len(sorted_vals) - 1)
    frac = pos - lo
    return sorted_vals[lo] * (1.0 - frac) + sorted_vals[hi] * frac


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


def mean_of(vals):
    return sum(vals) / len(vals) if vals else None


def sd_of(vals, mean=None):
    n = len(vals)
    if n < 2:
        return None
    m = mean if mean is not None else mean_of(vals)
    return math.sqrt(sum((v - m) ** 2 for v in vals) / (n - 1))


# ------------------------------------------------------- bootstrap par blocs

def _block_prefix(vals, block):
    n = len(vals)
    ext = vals + vals[:block - 1] if block > 1 else vals
    pref = [0.0]
    for v in ext:
        pref.append(pref[-1] + v)
    return pref


def _resample_mean(pref, n, block, rng):
    total, remaining = 0.0, n
    while remaining > 0:
        ln = block if remaining >= block else remaining
        s = rng.randrange(n)
        total += pref[s + ln] - pref[s]
        remaining -= ln
    return total / n


def _resample_vals(vals, n, block, rng):
    out, remaining = [], n
    while remaining > 0:
        ln = block if remaining >= block else remaining
        s = rng.randrange(n)
        for k in range(ln):
            out.append(vals[(s + k) % n])
        remaining -= ln
    return out


def bootstrap_ci(vals, n_iter, seed, block=BLOCK, stat="mean"):
    """IC 95 % (percentiles) de la moyenne ou de la médiane, blocs circulaires."""
    if not vals or len(vals) < 2 or n_iter < 20:
        return None
    blk = max(1, min(block, len(vals)))
    rng = random.Random(seed)
    if stat == "mean":
        pref = _block_prefix(vals, blk)
        ests = sorted(_resample_mean(pref, len(vals), blk, rng) for _ in range(n_iter))
    else:
        ests = sorted(quantile(sorted(_resample_vals(vals, len(vals), blk, rng)), 0.50)
                      for _ in range(n_iter))
    return [round(quantile(ests, 0.025), 4), round(quantile(ests, 0.975), 4)]


def bootstrap_delta_ci(a_vals, b_vals, n_iter, seed, block=BLOCK, stat="mean"):
    """IC 95 % de Δ = stat(B) − stat(A), rééchantillonnages indépendants."""
    if len(a_vals) < 2 or len(b_vals) < 2 or n_iter < 20:
        return None
    ba = max(1, min(block, len(a_vals)))
    bb = max(1, min(block, len(b_vals)))
    rng = random.Random(seed)
    diffs = []
    if stat == "mean":
        pa, pb = _block_prefix(a_vals, ba), _block_prefix(b_vals, bb)
        for _ in range(n_iter):
            diffs.append(_resample_mean(pb, len(b_vals), bb, rng)
                         - _resample_mean(pa, len(a_vals), ba, rng))
    else:
        for _ in range(n_iter):
            ma = quantile(sorted(_resample_vals(a_vals, len(a_vals), ba, rng)), 0.50)
            mb = quantile(sorted(_resample_vals(b_vals, len(b_vals), bb, rng)), 0.50)
            diffs.append(mb - ma)
    diffs.sort()
    return [round(quantile(diffs, 0.025), 4), round(quantile(diffs, 0.975), 4)]


# ------------------------------------------------------------------- sources

def parse_frames_bin(path):
    """GFRM1 (+GVBS1 apparié cohérent) → records {t, draw_ms, draws}.

    Même logique d'appariement GVBS1 que xbox-drawcost.py.
    records=None si en-tête absent/illisible, liste vide si tronqué.
    """
    notes = []
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except Exception as exc:
        return None, ["frames.bin illisible (%s)" % exc]
    if len(data) < 8 or data[:8] != GFRM_MAGIC:
        return None, ["frames.bin sans en-tête GFRM1 (lu %r)" % data[:8]]
    body = data[8:]
    nblocks = len(body) // REC_SIZE
    if len(body) % REC_SIZE:
        notes.append("queue partielle de %d o ignorée" % (len(body) % REC_SIZE))
    if nblocks < 2:
        return [], notes + ["frames.bin tronqué (%d enregistrement(s))" % nblocks]
    blocks = [body[i * REC_SIZE:(i + 1) * REC_SIZE] for i in range(nblocks)]
    paired = False
    if nblocks >= 2:
        ok, cand = True, []
        for i in range(0, nblocks - 1, 2):
            v = GVBS_REC.unpack(blocks[i + 1])
            t_now, t_flip, nb_vb, vb_seq = v[0], v[3], v[7], v[8]
            if t_now <= 0 or (t_flip != -1 and t_flip < t_now) or nb_vb > 10000:
                ok = False
                break
            cand.append(vb_seq)
        if ok and cand and all(cand[i] <= cand[i + 1] for i in range(len(cand) - 1)):
            paired = True
    notes.append("frames.bin GFRM1%s" % ("+GVBS1" if paired else ""))
    g_blocks = blocks[0::2] if paired else blocks
    recs, bad = [], 0
    for blk in g_blocks:
        row = GFRM_REC.unpack(blk)
        t, draw, draws = float(row[0]), float(row[2]), int(row[13])
        if not (math.isfinite(t) and math.isfinite(draw)) or draw < 0:
            bad += 1
            continue
        recs.append({"t": t, "draw_ms": draw, "draws": draws})
    if bad:
        notes.append("%d enregistrement(s) non finis/négatifs exclus" % bad)
    return recs, notes


def scan_log(path):
    """Mono-passe : injections ly- + lignes phases:/timers:/drawprof2:.

    Retourne {ly: [(t, at, for)], phases: [(t, record, bind, pipeline)],
    timers: [(t, {clé: val})], mirror/before: [(t, µs/draw cumulé)]}. Tolérant.
    """
    out = {"ly": [], "phases": [], "timers": [], "mirror": [], "before": []}
    if not path or not os.path.isfile(path):
        return out
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return out
    with fh:
        for line in fh:
            m_ts = RE_TS.match(line)
            if not m_ts:
                continue
            t = float(m_ts.group(1))
            ml = RE_LY.search(line)
            if ml:
                out["ly"].append((t, float(ml.group(1)), float(ml.group(2))))
                continue
            mp = RE_PHASES.search(line)
            if mp:
                tail = mp.group(1)
                mr = RE_PH_RECORD.search(tail)
                if mr:
                    mb = RE_PH_BIND.search(tail)
                    mpi = RE_PH_PIPE.search(tail)
                    out["phases"].append((t, float(mr.group(1)),
                                          float(mb.group(1)) if mb else None,
                                          float(mpi.group(1)) if mpi else None))
                continue
            md = RE_DRAWPROF.search(line)
            if md and "drawprof" in line:
                # valeurs µs/draw cumulées depuis le boot, arrondies à l'entier :
                # la différentielle entre lignes serait illisible après draw ~1000.
                out["before"].append((t, float(md.group(1))))
                out["mirror"].append((t, float(md.group(2))))
                continue
            mt = RE_TIMERS.search(line)
            if mt:
                kv = {k: float(v) for k, v in RE_TM_KV.findall(mt.group(1))}
                if kv:
                    out["timers"].append((t, kv))
    return out


def leg_window(ly_list, span_lo, span_hi):
    if ly_list:
        t_line, at_s, for_s = ly_list[-1]
        return {"lo": round(t_line + at_s + 5.0, 6),
                "hi": round(t_line + at_s + for_s, 6),
                "source": "ly- t=%.3f at=%.2fs for=%.2fs (+5,2..+62,2 s)"
                          % (t_line, at_s, for_s)}
    if span_lo is not None:
        return {"lo": span_lo, "hi": span_hi, "source": "span observé (pas de ly-)"}
    return None


def parse_stageu_csv(path):
    """Colonne stageu_us (µs) de frametimeline.csv → liste en ms. Tolérant."""
    vals = []
    if not path or not os.path.isfile(path):
        return vals
    try:
        with open(path, encoding="utf-8", errors="replace", newline="") as fh:
            for row in csv.DictReader(fh):
                try:
                    v = float(row.get("stageu_us"))
                except (TypeError, ValueError):
                    continue
                if math.isfinite(v) and v >= 0:
                    vals.append(v / 1000.0)
    except Exception:
        return []
    return vals


def analyze_leg(legdir, n_iter, block, seed):
    """Séries utilisables d'une manche : draw fenêtré + instrumentées."""
    label = os.path.basename(os.path.abspath(legdir)) or "leg"
    d = {"leg": label, "path": os.path.abspath(legdir),
         "present": os.path.isdir(legdir), "window": None,
         "n_records_window": None, "series": {s: [] for s in SERIES},
         "series_source": {}, "notes": [], "issues": []}
    if not d["present"]:
        d["issues"].append("manche absente")
        return d
    scans = {}
    for name in LOG_CANDIDATES:
        p = os.path.join(legdir, name)
        if os.path.isfile(p):
            scans[name] = scan_log(p)
    ly_all = sorted([x for s in scans.values() for x in s["ly"]], key=lambda x: x[0])
    # phases:/timers:/drawprof : un seul fichier source (ps3base.log prioritaire,
    # jamais concaténer des logs qui se doublent).
    log_src = None
    for name in LOG_CANDIDATES:
        s = scans.get(name)
        if s and (s["phases"] or s["timers"] or s["mirror"]):
            log_src = s
            d["series_source"]["log_file"] = name
            break
    if log_src is None and scans:
        log_src = scans[LOG_CANDIDATES[0]] if LOG_CANDIDATES[0] in scans \
            else next(iter(scans.values()))
    fpath = os.path.join(legdir, "frames.bin")
    if not os.path.isfile(fpath):
        d["issues"].append("frames.bin absent")
        return d
    recs, notes = parse_frames_bin(fpath)
    d["notes"].extend(notes)
    if recs is None:
        d["issues"].append("frames.bin inexploitable")
        return d
    if not recs:
        d["issues"].append("frames.bin tronqué/vide")
        return d
    win = leg_window(ly_all, recs[0]["t"], recs[-1]["t"])
    d["window"] = win
    if win is None:
        d["issues"].append("fenêtre indéterminable (pas de ly-, pas de données)")
        return d
    if "pas de ly-" in win["source"]:
        d["issues"].append("fenêtre = span observé (pas de ly-)")
    lo, hi = win["lo"], win["hi"]

    def inwin(t):
        return lo <= t <= hi

    win_recs = [r for r in recs if inwin(r["t"])]
    d["n_records_window"] = len(win_recs)
    zeros = sum(1 for r in win_recs if r["draws"] <= 0)
    if zeros:
        d["notes"].append("%d image(s) draws=0 conservées dans draw (total)" % zeros)
    d["series"]["draw"] = [r["draw_ms"] for r in win_recs]
    if not d["series"]["draw"]:
        d["issues"].append("aucune image dans la fenêtre")

    tagged = []
    if log_src is not None:
        ph = [(t, r, b, p) for (t, r, b, p) in log_src["phases"] if inwin(t)]
        if ph:
            tagged.append(("phases", ph))
        tm = [(t, kv) for (t, kv) in log_src["timers"] if inwin(t)]
        if tm:
            tagged.append(("timers", tm))
    for kind, rows in tagged:
        if kind == "phases":
            d["series"]["record"] = [r for _t, r, _b, _p in rows]
            d["series"]["bind"] = [b for _t, _r, b, _p in rows if b is not None]
            d["series"]["pipeline"] = [p for _t, _r, _b, p in rows if p is not None]
            d["series_source"]["record"] = "phases: (%d lignes fenêtre)" % len(rows)
        else:
            for key in ("record", "bind", "pipeline"):
                vals = [kv[key] for _t, kv in rows if key in kv]
                if vals and not d["series"][key]:
                    d["series"][key] = vals
                    d["series_source"][key] = "timers: (%d lignes fenêtre)" % len(rows)
            if not d["series"]["stageu"]:
                vals = [kv["stageu"] for _t, kv in rows if "stageu" in kv]
                if vals:
                    d["series"]["stageu"] = vals
                    d["series_source"]["stageu"] = "timers: (%d lignes fenêtre)" % len(rows)
    if log_src is not None:
        befo = [v for (t, v) in log_src["before"] if inwin(t)]
        mir = [v for (t, v) in log_src["mirror"] if inwin(t)]
        if befo:
            d["series"]["before"] = befo
            d["series_source"]["before"] = ("drawprof2: before mirror µs/draw "
                                            "cumulé boot (%d lignes)" % len(befo))
        if mir:
            d["series"]["mirror"] = mir
            d["series_source"]["mirror"] = ("drawprof2: mirror µs/draw "
                                            "cumulé boot (%d lignes)" % len(mir))
    stageu_csv = parse_stageu_csv(os.path.join(legdir, "frametimeline.csv"))
    if stageu_csv and not d["series"]["stageu"]:
        d["series"]["stageu"] = stageu_csv
        d["series_source"]["stageu"] = ("frametimeline.csv stageu_us — période CSV "
                                        "complète, NON apparié aux images (pas "
                                        "d'horloge commune)")
    return d


# ------------------------------------------------------------------ analyse

UNITS = {"draw": "ms/image", "record": "ms/image", "bind": "ms/image",
         "pipeline": "ms/image", "stageu": "ms/image",
         "before": "µs/draw cum.", "mirror": "µs/draw cum."}


def describe(vals, n_iter, seed, block, with_median_ci=True):
    """n, moyenne, médiane, σ, IC95 bootstrap blocs (moyenne [+ médiane])."""
    if not vals:
        return {"n": 0, "mean": None, "median": None, "sd": None,
                "mean_ci95": None, "median_ci95": None}
    sv = sorted(vals)
    n = len(vals)
    mean = mean_of(vals)
    return {"n": n, "mean": rnd(mean), "median": rnd(quantile(sv, 0.50)),
            "sd": rnd(sd_of(vals, mean)),
            "mean_ci95": bootstrap_ci(vals, n_iter, seed, block, "mean"),
            "median_ci95": (bootstrap_ci(vals, n_iter, seed + 5, block, "median")
                            if with_median_ci else None)}


def design_effect(series_list, max_lag=9):
    """DEFF = 1+2Σρ₁..lag sur les séries centrées par bras (bornes respectées)."""
    num, den = 0.0, 0.0
    for vals in series_list:
        n = len(vals)
        if n < 3:
            continue
        m = mean_of(vals)
        var = sum((v - m) ** 2 for v in vals)
        if var <= 0:
            continue
        for lag in range(1, min(max_lag, n - 1) + 1):
            num += sum((vals[i] - m) * (vals[i + lag] - m) for i in range(n - lag))
            den += var
    if den <= 0:
        return 1.0
    rho_sum = num / den
    return max(1.0, 1.0 + 2.0 * rho_sum)


def n_required(sigma, delta_ms, deff):
    """Images/bras pour détecter δ (bilatéral α=5 %, puissance 80 %)."""
    if sigma is None or sigma <= 0 or delta_ms <= 0:
        return None
    n = 2.0 * (Z_ALPHA + Z_POWER80) ** 2 * sigma ** 2 / delta_ms ** 2
    return {"naif": int(math.ceil(n)), "blocs": int(math.ceil(n * deff))}


def compare(pools, seeds, n_iter, block):
    """Δ B−A par série, décomposition record, tailles d'échantillon."""
    arms, deltas = {}, {}
    for arm in ("A", "B"):
        arms[arm] = {}
        for si, s in enumerate(SERIES):
            arms[arm][s] = describe(pools[arm][s], n_iter,
                                    seeds[arm] + si * 17, block)
    for si, s in enumerate(SERIES):
        a, b = arms["A"][s], arms["B"][s]
        ma, mb, meda, medb = a["mean"], b["mean"], a["median"], b["median"]
        deltas[s] = {
            "mean_A": ma, "mean_B": mb,
            "delta_mean": rnd(mb - ma) if (ma is not None and mb is not None) else None,
            "delta_mean_pct": (rnd(100.0 * (mb - ma) / ma)
                               if (ma is not None and mb is not None and ma) else None),
            "median_A": meda, "median_B": medb,
            "delta_median": rnd(medb - meda) if (meda is not None and medb is not None) else None,
            "ci95_mean": bootstrap_delta_ci(pools["A"][s], pools["B"][s],
                                            n_iter, SEED + si * 31, block, "mean"),
            "ci95_median": bootstrap_delta_ci(pools["A"][s], pools["B"][s],
                                              n_iter, SEED + si * 37 + 3, block, "median"),
        }
    # Décomposition : Δdraw = Δrecord + reste (ms/image, mêmes unités).
    decomp = {"delta_draw_ms": deltas["draw"]["delta_mean"],
              "delta_record_ms": None, "reste_ms": None, "part_record_pct": None,
              "record_disponible": False}
    if deltas["record"]["delta_mean"] is not None and decomp["delta_draw_ms"] is not None:
        dd = decomp["delta_draw_ms"]
        dr = deltas["record"]["delta_mean"]
        decomp["delta_record_ms"] = dr
        decomp["reste_ms"] = rnd(dd - dr)
        decomp["part_record_pct"] = rnd(100.0 * dr / dd, 2) if dd else None
        decomp["record_disponible"] = True
    # Tailles d'échantillon sur le draw (σ poolée + DEFF blocs par bras).
    sa = sd_of(pools["A"]["draw"]) if pools["A"]["draw"] else None
    sb = sd_of(pools["B"]["draw"]) if pools["B"]["draw"] else None
    na, nb = len(pools["A"]["draw"]), len(pools["B"]["draw"])
    sigma = None
    if sa is not None and sb is not None and na + nb > 2:
        sigma = math.sqrt(((na - 1) * sa ** 2 + (nb - 1) * sb ** 2) / (na + nb - 2))
    deff = design_effect([pools["A"]["draw"], pools["B"]["draw"]])
    sample = {"sigma_pooled_ms": rnd(sigma), "deff": rnd(deff, 3),
              "n_A": na or None, "n_B": nb or None}
    for dms in DETECT_MS:
        sample["n_req_%gms" % dms] = n_required(sigma, dms, deff)
    mde = None
    if sigma is not None and na and nb:
        mde = (Z_ALPHA + Z_POWER80) * sigma * math.sqrt(1.0 / na + 1.0 / nb) * math.sqrt(deff)
    sample["mde_actuel_ms"] = rnd(mde)
    return arms, deltas, decomp, sample


def verdict_of(deltas, decomp, sample, pools):
    """Verdict mécanisme (1 ligne) selon RECORD-PLAN : IC95 exclut 0, ≥1 ms."""
    dd = deltas["draw"]
    delta, ci = dd["delta_mean"], dd["ci95_mean"]
    raisons = []
    if delta is None:
        return "non concluant", ["Δ draw inconnu (données insuffisantes)"]
    excl_neg = ci is not None and ci[1] < 0
    excl_pos = ci is not None and ci[0] > 0
    signif = excl_neg or excl_pos
    if not signif:
        req = sample.get("n_req_1ms") or {}
        need = req.get("blocs") or req.get("naif")
        raisons.append("IC95 Δdraw inclut 0")
        if need is not None:
            raisons.append("il faut ≈ %s images/bras pour détecter 1 ms (σ poolée %s ms, DEFF blocs %s)"
                           % (fmt_n(need), fmt(sample["sigma_pooled_ms"], 2), fmt(sample["deff"], 2)))
        elif sample["sigma_pooled_ms"] is not None:
            raisons.append("puissance insuffisante (MDE actuel %s ms)"
                           % fmt(sample["mde_actuel_ms"], 2))
        return "non concluant", raisons
    sens = "en baisse" if delta < 0 else "en hausse"
    if abs(delta) < MIN_SIGNIF_MS:
        txt = ("Δ draw %s ms significatif mais < %.1f ms/img : effet faible, "
               "sous le seuil RECORD-PLAN" % (fmt_signed(delta), MIN_SIGNIF_MS))
        if decomp["record_disponible"]:
            txt += (" ; record %s ms (%s du Δ), reste %s ms"
                    % (fmt_signed(decomp["delta_record_ms"]),
                       fmt_pct(decomp["part_record_pct"]),
                       fmt_signed(decomp["reste_ms"])))
        return "effet faible (<1 ms)", [txt]
    txt = ("Δ draw %s ms (%s) significatif (IC95 exclut 0, ≥1 ms/img)"
           % (fmt_signed(delta), sens))
    if decomp["record_disponible"]:
        part = decomp["part_record_pct"]
        dr = decomp["delta_record_ms"]
        if part is not None and dr is not None and delta != 0 and (dr > 0) == (delta > 0):
            txt += (" ; record porte %s du Δ (%s ms), reste %s ms"
                    % (fmt_pct(part), fmt_signed(dr), fmt_signed(decomp["reste_ms"])))
        else:
            txt += (" ; record ne porte pas le Δ (Δrecord %s ms, reste %s ms)"
                    % (fmt_signed(dr), fmt_signed(decomp["reste_ms"])))
    else:
        txt += " ; décomposition record n/a (pas de phases:/timers: record)"
    return "Δ draw significatif : mécanisme", [txt]


def build(sess_or_arms, n_iter, block, exclude):
    seeds = {"A": SEED, "B": SEED + 7919}
    if sess_or_arms[0] == "session":
        session = sess_or_arms[1]
        present = {n for n in ABBA if os.path.isdir(os.path.join(session, n))}
        expected_all = list(ABBA) if present else list(SIMPLE)
        legs = {}
        for i, n in enumerate(expected_all):
            legs[n] = analyze_leg(os.path.join(session, n), n_iter, block,
                                  SEED + i * 101)
        excluded = [n for n in expected_all if n in exclude]
        expected = [n for n in expected_all if n not in exclude]
        mode = "session"
        arm_dirs = None
    else:
        dir_a, dir_b = sess_or_arms[1], sess_or_arms[2]
        la = analyze_leg(dir_a, n_iter, block, SEED)
        lb = analyze_leg(dir_b, n_iter, block, SEED + 7919)
        legs = {la["leg"]: la, lb["leg"]: lb}
        expected_all = [la["leg"], lb["leg"]]
        expected = list(expected_all)
        excluded = []
        mode = "arms"
        arm_dirs = {"A": os.path.abspath(dir_a), "B": os.path.abspath(dir_b)}
    pools = {"A": {s: [] for s in SERIES}, "B": {s: [] for s in SERIES}}
    for n in expected:
        leg = legs.get(n)
        if leg is None:
            continue
        arm = "A" if n.startswith("A") else "B"
        if mode == "arms":
            arm = "A" if n == expected_all[0] else "B"
        for s in SERIES:
            pools[arm][s].extend(leg["series"][s])
    arms, deltas, decomp, sample = compare(pools, seeds, n_iter, block)
    verdict, raisons = verdict_of(deltas, decomp, sample, pools)
    issues = []
    for n in expected:
        leg = legs.get(n)
        if leg is None:
            issues.append("%s absente" % n)
        elif not leg["present"]:
            issues.append("%s absente" % n)
        elif leg["issues"]:
            issues.append("%s: %s" % (n, "; ".join(leg["issues"])))
    return {"mode": mode, "expected": expected, "expected_all": expected_all,
            "excluded": excluded, "legs": legs, "pools": pools, "arms": arms,
            "deltas": deltas, "decomposition": decomp, "sample_size": sample,
            "verdict": verdict, "verdict_reasons": raisons, "issues": issues,
            "arm_dirs": arm_dirs}


# -------------------------------------------------------------------- rendu

def fmt_ci(ci, nd=3):
    if not ci:
        return NA
    return "[%s, %s]" % (fmt(ci[0], nd), fmt(ci[1], nd))


def _nd(s_name):
    return 4 if s_name in ("mirror", "before", "pipeline") else 3


def describe_line(s_name, s, unit):
    nd = _nd(s_name)
    return ("%s : n=%s moy=%s méd=%s σ=%s IC95 moy=%s IC95 méd=%s (%s)"
            % (s_name, s["n"] if s["n"] else NA, fmt(s["mean"], nd), fmt(s["median"], nd),
               fmt(s["sd"], nd), fmt_ci(s["mean_ci95"], nd), fmt_ci(s["median_ci95"], nd), unit))


def sample_txt(sample):
    parts = []
    for dms in DETECT_MS:
        req = sample.get("n_req_%gms" % dms)
        if req:
            parts.append("détecter %g ms : %s img/bras (naïf %s ×DEFF %s)"
                         % (dms, fmt_n(req["blocs"]), fmt_n(req["naif"]),
                            fmt(sample["deff"], 2)))
        else:
            parts.append("détecter %g ms : %s" % (dms, NA))
    return "; ".join(parts)


def headline_lines(res):
    dd = res["deltas"]["draw"]
    line1 = ("Δ draw : B−A = %s ms/image (%s) — A %s ms (n=%s) vs B %s ms (n=%s)"
             % (fmt_signed(dd["delta_mean"]), fmt_pct(dd["delta_mean_pct"]),
                fmt(dd["mean_A"]), fmt_n(res["arms"]["A"]["draw"]["n"]),
                fmt(dd["mean_B"]), fmt_n(res["arms"]["B"]["draw"]["n"])))
    if dd["delta_median"] is not None:
        line1 += " ; Δ médiane %s ms" % fmt_signed(dd["delta_median"])
    line2 = ("IC : Δdraw IC95 %s ms (médiane %s) ; σ poolée %s ms, DEFF %s ; %s ; MDE actuel %s ms"
             % (fmt_ci(dd["ci95_mean"], 2), fmt_ci(dd["ci95_median"], 2),
                fmt(res["sample_size"]["sigma_pooled_ms"], 2),
                fmt(res["sample_size"]["deff"], 2), sample_txt(res["sample_size"]),
                fmt(res["sample_size"]["mde_actuel_ms"], 2)))
    line3 = "conclusion mécanisme : " + "; ".join(res["verdict_reasons"] or [res["verdict"]])
    if res["verdict"] == "Δ draw significatif : mécanisme":
        line3 = "conclusion mécanisme : " + res["verdict_reasons"][0]
    return [line1, line2, line3]


def build_text(res, n_iter, block):
    out = list(headline_lines(res))
    out.append("--- détail ---")
    cmp_txt = ("Δ = pool B − pool A" if res["mode"] == "session"
               else "Δ = %s − %s (B−A)" % (res["arm_dirs"]["B"], res["arm_dirs"]["A"]))
    if res.get("excluded"):
        cmp_txt += " (hors pool : %s)" % ", ".join(res["excluded"])
    out.append("%s ; bootstrap blocs circulaires L=%d, %d itérations, graine fixe %d"
               % (cmp_txt, block, n_iter, SEED))
    out.append("fenêtre marche ly- +5,2..+62,2 s identique tous bras (repli span signalé).")
    for n in res["expected_all"]:
        leg = res["legs"].get(n)
        if leg is None:
            out.append("%s : ABSENTE" % n)
            continue
        w = leg["window"]
        wtxt = ("fenêtre %s [%s..%s]" % (w["source"], fmt(w["lo"], 2), fmt(w["hi"], 2))
                if w else "fenêtre n/a")
        tag = " EXCLUE" if n in res.get("excluded", []) else ""
        out.append("%s %s%s | images fenêtre %s | %s"
                   % (n, "ABSENTE" if not leg["present"] else "présente", tag,
                      leg["n_records_window"] if leg["n_records_window"] is not None else NA,
                      wtxt))
        for s in SERIES:
            vals = leg["series"][s]
            if vals:
                src = leg["series_source"].get(s, "")
                out.append("  %s : n=%s moy=%s méd=%s%s"
                           % (s, len(vals), fmt(mean_of(vals), _nd(s)),
                              fmt(quantile(sorted(vals), 0.50), _nd(s)),
                              (" [%s]" % src) if src else ""))
            else:
                out.append("  %s : n/a" % s)
        if leg["notes"]:
            out.append("  notes : " + "; ".join(leg["notes"]))
    for arm in ("A", "B"):
        out.append("bras %s (pool) :" % arm)
        for s in SERIES:
            out.append("  " + describe_line(s, res["arms"][arm][s], UNITS[s]))
    out.append("Δ B−A par série :")
    for s in SERIES:
        dd = res["deltas"][s]
        nd = _nd(s)
        out.append("  %s : Δ moy=%s %s (%s) IC95=%s ; Δ méd=%s IC95=%s — A %s vs B %s"
                   % (s, fmt_signed(dd["delta_mean"], nd), UNITS[s],
                      fmt_pct(dd["delta_mean_pct"]), fmt_ci(dd["ci95_mean"], nd),
                      fmt_signed(dd["delta_median"], nd), fmt_ci(dd["ci95_median"], nd),
                      fmt(dd["mean_A"], nd), fmt(dd["mean_B"], nd)))
    dc = res["decomposition"]
    if dc["record_disponible"]:
        out.append("décomposition Δdraw : Δrecord %s ms (%s du Δ) + reste %s ms = Δdraw %s ms"
                   % (fmt_signed(dc["delta_record_ms"]), fmt_pct(dc["part_record_pct"]),
                      fmt_signed(dc["reste_ms"]), fmt_signed(dc["delta_draw_ms"])))
    else:
        out.append("décomposition Δdraw : record n/a (Δdraw %s ms, attribution impossible)"
                   % fmt_signed(dc["delta_draw_ms"]))
    out.append("échantillon : %s ; MDE aux effectifs actuels %s ms"
               % (sample_txt(res["sample_size"]),
                  fmt(res["sample_size"]["mde_actuel_ms"], 2)))
    if res["issues"]:
        out.append("problèmes : " + "; ".join(res["issues"]))
    return "\n".join(out)


def leg_json(leg):
    return {"leg": leg["leg"], "path": leg["path"], "present": leg["present"],
            "window": leg["window"], "n_records_window": leg["n_records_window"],
            "n_par_serie": {s: len(leg["series"][s]) for s in SERIES},
            "moy_par_serie": {s: (rnd(mean_of(leg["series"][s]))
                                   if leg["series"][s] else None) for s in SERIES},
            "med_par_serie": {s: (rnd(quantile(sorted(leg["series"][s]), 0.50))
                                   if leg["series"][s] else None) for s in SERIES},
            "source_par_serie": leg["series_source"],
            "notes": leg["notes"], "issues": leg["issues"]}


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Δ draw B−A (ms/image) par manche/bras, IC bootstrap blocs, "
                    "décomposition record vs reste, images requises (1 ms / 0,5 ms).")
    ap.add_argument("session", nargs="?", default=None,
                    help="dossier de session (A1/B1/B2/A2 ou A/B) ; inutile avec --arms")
    ap.add_argument("--arms", nargs=2, metavar=("DIR_A", "DIR_B"), default=None,
                    help="comparer deux manches choisies : Δ = DIR_B − DIR_A")
    ap.add_argument("--exclude", action="append", default=[], metavar="NOM",
                    help="écarter une manche du pool (répétable, ex. --exclude B2)")
    ap.add_argument("--json", action="store_true", help="sortie JSON au lieu du texte")
    ap.add_argument("--bootstrap", type=int, default=2000,
                    help="itérations bootstrap (défaut 2000)")
    ap.add_argument("--block", type=int, default=BLOCK,
                    help="longueur de bloc bootstrap (défaut 10)")
    args = ap.parse_args(argv)
    if args.arms:
        if args.session is not None:
            ap.error("SESSION et --arms sont exclusifs")
        if args.exclude:
            ap.error("--exclude est sans objet avec --arms")
    elif not args.session:
        ap.error("il faut SESSION ou --arms DIR_A DIR_B")
    n_iter = max(0, args.bootstrap)
    block = max(1, args.block)
    spec = ("arms", args.arms[0], args.arms[1]) if args.arms else ("session", args.session)
    try:
        res = build(spec, n_iter, block, tuple(args.exclude))
    except Exception as exc:  # jamais de traceback
        err = str(exc)
        if args.json:
            print(json.dumps({"tool": "xbox-record-delta", "verdict": "non concluant",
                              "error": err, "arms": {}, "deltas": {},
                              "decomposition": {}, "sample_size": {},
                              "lines": ["Δ draw : n/a (%s)" % err,
                                        "IC : n/a (%s)" % err,
                                        "conclusion mécanisme : non concluant (%s)" % err]},
                             indent=2, ensure_ascii=False))
        else:
            print("Δ draw : n/a (%s)" % err)
            print("IC : n/a (%s)" % err)
            print("conclusion mécanisme : non concluant (%s)" % err)
        return 0

    if args.json:
        legs_json = {}
        for n, leg in res["legs"].items():
            lj = leg_json(leg)
            legs_json[n] = lj
        payload = {"tool": "xbox-record-delta", "mode": res["mode"],
                   "arm_dirs": res.get("arm_dirs"), "excluded": res.get("excluded", []),
                   "bootstrap": {"iterations": n_iter, "block": block, "seed": SEED},
                   "signif_ms": MIN_SIGNIF_MS,
                   "legs": legs_json, "arms": res["arms"], "deltas": res["deltas"],
                   "decomposition": res["decomposition"],
                   "sample_size": res["sample_size"],
                   "verdict": res["verdict"], "verdict_reasons": res["verdict_reasons"],
                   "issues": res["issues"], "lines": headline_lines(res),
                   "text": build_text(res, n_iter, block)}
        print(json.dumps(payload, indent=2, ensure_ascii=False))
        return 0
    print(build_text(res, n_iter, block))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # filet ultime : n/a, jamais de traceback
        print("Δ draw : n/a (%s)" % exc)
        print("IC : n/a (%s)" % exc)
        print("conclusion mécanisme : non concluant (%s)" % exc)
        sys.exit(0)
