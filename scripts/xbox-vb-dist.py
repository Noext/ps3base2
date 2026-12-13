#!/usr/bin/env python3
"""Distribution des vblanks par image, par bras et par manche — aucun run.

Usage :
  xbox-vb-dist.py SESSION [--window marche|conduite|all] [--source auto|
      gvbs|log|gap|csv] [--impair N] [--json]
  xbox-vb-dist.py MANCHE [MANCHE2] [...]        (bras unique ou A puis B)

SESSION contient A1/ B1/ B2/ A2/ (ABBA) ou A/ B/. MANCHE est un dossier de
manche (frames.bin + ps3base.log [+ frametimeline.csv]), ou un chemin
frames.bin/frametimeline.csv direct (bras unique, span complet).

Sources des vb par image, par priorité (auto) — jamais mélangées en silence :
  1. `gvbs`  : frames.bin GFRM1 apparié GVBS1 (`<4q3q2Q2I`, nb_vb exact) —
     cohérence vérifiée comme xbox-spike-verdict.py ; les flips sans
     flip_done (t=-1) sont exclus et comptés.
  2. `log`   : lignes `framebudget: ... vb=N` du log de manche (tick exact,
     ps3base.log sinon nav.log) — source de la distribution de référence
     framebudget-hist-0117/B (fenêtre marche, n=1 187).
  3. `gap`   : frames.bin GFRM1 seul, vb estimé = round(gap / 16,6667 ms).
     Écart mesuré sur B vs tick log : 26 % d'images mal classées, 3 vb
     23,1 % estimé contre 29,2 % exact — étiqueté « estimé », jamais exact.
  4. `csv`   : frametimeline.csv, colonne gap_ms, même estimation round().
     Pas d'horloge commune avec le log : span complet seulement, étiquetée.

Fenêtres (ancrées sur la dernière injection `vpad file:` du log, comme
xbox-objective-gate.py) : marche `ly-` [t+at+5,0 ; t+at+for] ; conduite `r2`
[t+at+5,2 ; t+at+for] si détectée ; `all` = span observé. Sans injection
exploitable : span complet, signalé. La source `csv` ignore la fenêtre
(span complet, signalé).

Statistiques (stdlib uniquement) :
  - fractions 2 vb / 3 vb / ≥4 vb / ≥3 vb avec IC95 de Wilson (z=1,959964) ;
  - comparaison A/B sur les fractions ≥3 vb et ≥4 vb : différence B−A, IC95
    de Newcombe (score hybride) et test z à deux proportions (SE poolée,
    p bilatéral, sur ≥3 vb).
  - En tête de sortie (--json : champ `vb_lines`), trois lignes standard
    (docs/perf/VERDICT-VB.md) : `% ≥3 vb` puis `% ≥4 vb` par bras (k/n,
    fenêtre), Δ B−A en points avec IC95 de Newcombe, puis le verdict vb
    (objectif final ≥3 vb ≈ 0 ; jalon 0 ≥4 vb, jamais présenté comme
    objectif atteint). Δ refusé si les sources diffèrent entre bras ;
    la source est étiquetée sur la ligne (`source=estimée` si non exacte).
    `--markdown` ajoute un tableau seuils A/B.
  - Verdict : `amélioration` si l'IC95 Newcombe de Δ(≥3 vb) est < 0,
    `dégradation` s'il est > 0, `neutre` s'il contient 0 — le seuil est
    l'exclusion de 0 par l'IC95, calculé des effectifs et de p̂ (à
    n≈1 200/bras, p̂≈0,56 : ≈ ±4 pts), pas une règle fixe. Bras poolés
    par somme des comptes. `indéterminée` si sources incomparables
    (exact vs estimé, ou ids différents hors classe exacte), effectif
    poolé < 100/bras, ou manche sans vb exploitable.

Cohérence `hist_*` : les buckets déclarés (hist_lt16_7, hist_16_7_33_4,
hist_33_4_50, hist_50_66_7, hist_ge66_7 — buckets de gap en ms, pas des vb)
sont relus dans les *.txt de la manche et revérifiés par recount des gaps
GFRM1 au même périmètre (fenêtre si hist_total == n fenêtre, sinon span) ;
tout écart est signalé bucket par bucket. Lecture seule.

Exit : 0 = distribution/verdict rendus, 1 = usage/IO, 3 = indéterminée.
"""

from __future__ import annotations

import argparse
import collections
import csv
import json
import math
import os
import re
import struct
import sys

NA = "n/a"
Z95 = 1.959963984540054          # quantile 97,5 % de la loi normale
VB_MS = 1000.0 / 60.0            # période vblank (60 Hz)
MIN_POOL = 100                   # effectif poolé minimal par bras (garde-fou)
WALK_GUARD_S = 5.0               # ly- : +at+5,0 (standard +5,2 → +62,2 s)
DRIVE_GUARD_S = 5.2              # r2 : +at+5,2 (DRIVE-PROTOCOL)
ABBA = ("A1", "B1", "B2", "A2")
SIMPLE = ("A", "B")
LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")
HIST_KEYS = ("lt16_7", "16_7_33_4", "33_4_50", "50_66_7", "ge66_7")
HIST_BOUNDS = (16.7, 33.4, 50.0, 66.7)

GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")   # t, gap, draw, ..., draws@13 (80 o)
GVBS_REC = struct.Struct("<4q3q2Q2I")  # ... nb_vb@56, vb_seq@64 (80 o)
REC_SIZE = 80

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_VPAD = re.compile(
    r"vpad file:\s*(\S+)\s+at\s+([0-9]+(?:\.[0-9]+)?)s\s+for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_FB_VB = re.compile(r"framebudget:\s*f=(\d+).*?\bvb=(\d+)\s+total_ms=")
RE_HIST = re.compile(
    r"hist_(lt16_7|16_7_33_4|33_4_50|50_66_7|ge66_7)\s*=\s*(\d+)")
RE_HIST_TOTAL = re.compile(r"hist_total\s*=\s*(\d+)")


def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


def pct(k, n):
    return round(100.0 * k / n, 4) if n else None


# -------------------------------------------------------------- statistiques

def wilson(k, n, z=Z95):
    """IC de Wilson (score) d'une proportion k/n. None si n=0."""
    if not n:
        return None
    p = k / n
    denom = 1.0 + z * z / n
    centre = (p + z * z / (2.0 * n)) / denom
    half = z * math.sqrt(p * (1.0 - p) / n + z * z / (4.0 * n * n)) / denom
    return (max(0.0, centre - half), min(1.0, centre + half))


def newcombe_diff(k_a, n_a, k_b, n_b, z=Z95):
    """Différence p_B − p_A : IC95 de Newcombe (score hybride, méthode 10).

    Retourne (delta, lo, hi) ou None si un effectif est nul.
    """
    if not n_a or not n_b:
        return None
    pa, pb = k_a / n_a, k_b / n_b
    wa, wb = wilson(k_a, n_a, z), wilson(k_b, n_b, z)
    d = pb - pa
    lo = d - math.sqrt((pb - wb[0]) ** 2 + (wa[1] - pa) ** 2)
    hi = d + math.sqrt((wb[1] - pb) ** 2 + (pa - wa[0]) ** 2)
    return (d, lo, hi)


def two_prop_z(k_a, n_a, k_b, n_b):
    """Test z à deux proportions (SE poolée) : (z, p bilatéral) ou None."""
    if not n_a or not n_b:
        return None
    pa, pb = k_a / n_a, k_b / n_b
    p_pool = (k_a + k_b) / (n_a + n_b)
    var = p_pool * (1.0 - p_pool) * (1.0 / n_a + 1.0 / n_b)
    if var <= 0:
        return (0.0, 1.0) if pa == pb else (math.inf, 0.0)
    z = (pb - pa) / math.sqrt(var)
    return (z, math.erfc(abs(z) / math.sqrt(2.0)))


def frac_row(k, n):
    """{n, k, pct, ic95:[lo,hi] en %} d'une fraction binomiale."""
    ci = wilson(k, n) if n else None
    return {"k": k, "n": n, "pct": pct(k, n) if n else None,
            "ic95_pct": [rnd(100.0 * ci[0]) if ci else None,
                         rnd(100.0 * ci[1]) if ci else None]}


def dist_summary(counter):
    """Distribution complète + fractions seuillées avec IC de Wilson."""
    n = sum(counter.values())
    def ge(thr):
        return sum(v for kk, v in counter.items() if kk >= thr)
    out = {"n": n,
           "counts": {str(k): counter.get(k, 0) for k in range(0, 7)},
           "count_ge6": ge(6),
           "counts_detail": {str(k): v for k, v in sorted(counter.items())}}
    for label, k in (("vb2", counter.get(2, 0)), ("vb3", counter.get(3, 0)),
                     ("ge4vb", ge(4)), ("ge3vb", ge(3))):
        out[label] = frac_row(k, n) if n else {"k": 0, "n": 0, "pct": None,
                                               "ic95_pct": [None, None]}
    return out


# ------------------------------------------------------------------- sources

def parse_frames_bin(path):
    """GFRM1 (+GVBS1 apparié cohérent) → (records, info).

    records = [(t, gap_ms, nb_vb|None)] ; None si en-tête absent/illisible.
    Même logique d'appariement que xbox-spike-verdict.py.
    """
    info = {"paired": False, "holes": 0, "orphan": False,
            "partial_bytes": 0, "bad": 0, "notes": []}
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
    info["partial_bytes"] = len(body) % REC_SIZE
    if info["partial_bytes"]:
        info["notes"].append("queue partielle de %d o ignorée"
                             % info["partial_bytes"])
    if nblocks < 2:
        info["notes"].append("frames.bin tronqué (%d enregistrement(s))"
                             % nblocks)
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
        info["holes"] = sum(1 for c in gvbs if c[2] == -1)
        if info["holes"]:
            info["notes"].append("%d flip(s) GVBS1 sans flip_done (t=-1) "
                                 "exclus des vb" % info["holes"])
        if nblocks % 2 == 1:
            info["orphan"] = True
            info["notes"].append("dernier GFRM1 orphelin sans GVBS1 "
                                 "(run coupé en paire)")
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
        nb_vb = None
        if paired and idx < len(gvbs) and gvbs[idx][2] != -1:
            nb_vb = gvbs[idx][0]
        records.append((t, gap, nb_vb))
    info["bad"] = bad
    if bad:
        info["notes"].append("%d enregistrement(s) non finis/négatifs exclus"
                             % bad)
    return records, info


def scan_log(path):
    """Injections vpad + lignes framebudget (t, f, vb) d'un log. Tolérant."""
    s = {"vpads": [], "fb": []}
    if not path or not os.path.isfile(path):
        return s
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return s
    with fh:
        for line in fh:
            m_ts = RE_TS.match(line)
            if not m_ts:
                continue
            t = float(m_ts.group(1))
            mv = RE_VPAD.search(line)
            if mv:
                s["vpads"].append((t, mv.group(1), float(mv.group(2)),
                                   float(mv.group(3))))
                continue
            mf = RE_FB_VB.search(line)
            if mf:
                s["fb"].append((t, int(mf.group(1)), int(mf.group(2))))
    return s


def leg_window(injections, window_kind):
    """Fenêtre marche/conduite depuis la dernière injection ; None si absente."""
    if window_kind == "all":
        return None
    name, guard = (("ly-", WALK_GUARD_S) if window_kind == "marche"
                   else ("r2", DRIVE_GUARD_S))
    cand = [v for v in injections if v[1] == name]
    if not cand:
        return None
    t_line, _n, at_s, for_s = cand[-1]
    return {"kind": window_kind,
            "lo": round(t_line + at_s + guard, 6),
            "hi": round(t_line + at_s + for_s, 6),
            "source": "%s t=%.3f at=%.2fs for=%.2fs" % (name, t_line, at_s, for_s)}


def in_window(t, window):
    return window is None or window["lo"] <= t <= window["hi"]


def read_hist_declared(legdir):
    """Buckets hist_* déclarés dans les *.txt de la manche (1er fichier complet).

    Retourne [{fichier, total, buckets{clé:n}}] — tous les fichiers porteurs,
    dans l'ordre alphabétique (frametimeline-summary.txt avant
    precreate-extract.txt). Vide si aucun hist_* lisible.
    """
    out = []
    try:
        names = sorted(os.listdir(legdir))
    except OSError:
        return out
    for name in names:
        if not name.lower().endswith(".txt"):
            continue
        path = os.path.join(legdir, name)
        if not os.path.isfile(path):
            continue
        try:
            with open(path, encoding="utf-8", errors="replace") as fh:
                text = fh.read()
        except Exception:
            continue
        # une ligne hist_* complète par ligne de texte (les fichiers
        # portent deux périmètres : buckets 5 clés, puis sous-ensemble)
        for line in text.splitlines():
            buckets = {k: int(v) for k, v in RE_HIST.findall(line)}
            m_tot = RE_HIST_TOTAL.search(line)
            if len(buckets) == len(HIST_KEYS) and m_tot:
                out.append({"fichier": name, "total": int(m_tot.group(1)),
                            "buckets": buckets})
    return out


def gap_buckets(gaps):
    """Recount des buckets hist_* (seuils 16,7 / 33,4 / 50 / 66,7 ms)."""
    b = {k: 0 for k in HIST_KEYS}
    for g in gaps:
        if g < HIST_BOUNDS[0]:
            b["lt16_7"] += 1
        elif g < HIST_BOUNDS[1]:
            b["16_7_33_4"] += 1
        elif g < HIST_BOUNDS[2]:
            b["33_4_50"] += 1
        elif g < HIST_BOUNDS[3]:
            b["50_66_7"] += 1
        else:
            b["ge66_7"] += 1
    return b


def hist_coherence(legdir, gaps_window, gaps_span):
    """Compare hist_* déclarés au recount GFRM1 (fenêtre ou span selon total)."""
    checks = []
    for decl in read_hist_declared(legdir):
        total = decl["total"]
        if gaps_window is not None and total == len(gaps_window):
            scope, gaps = "fenêtre", gaps_window
        elif gaps_span is not None and total == len(gaps_span):
            scope, gaps = "span", gaps_span
        else:
            scope, gaps = "périmètre inconnu", None
        row = {"fichier": decl["fichier"], "total_declare": total,
               "scope": scope, "conforme": None, "ecarts": []}
        if gaps is not None:
            recount = gap_buckets(gaps)
            for k in HIST_KEYS:
                delta = recount[k] - decl["buckets"][k]
                if delta:
                    row["ecarts"].append({"bucket": k,
                                          "declare": decl["buckets"][k],
                                          "recount": recount[k], "delta": delta})
            row["conforme"] = not row["ecarts"]
            row["recount"] = recount
        checks.append(row)
    return checks


# --------------------------------------------------------------------- manche

def pick_source(records, fb_rows, csv_gaps, window, want):
    """Sélection de source → (source_id, exact_bool, [(t|None, vb)], notes).

    Ordre auto : gvbs > log > gap > csv. `csv` ignore la fenêtre (span).
    """
    notes = []
    order = ["gvbs", "log", "gap", "csv"] if want == "auto" else [want]
    for src in order:
        if src == "gvbs" and records:
            rows = [(t, nb) for (t, _g, nb) in records
                    if nb is not None and in_window(t, window)]
            if rows:
                return ("gvbs", True, rows, notes)
        elif src == "log" and fb_rows:
            rows = [(t, vb) for (t, _f, vb) in fb_rows if in_window(t, window)]
            if rows:
                return ("log", True, rows, notes)
        elif src == "gap" and records:
            rows = [(t, int(round(g / VB_MS)))
                    for (t, g, _nb) in records if in_window(t, window)]
            if rows:
                notes.append("vb ESTIMÉ = round(gap/16,6667 ms) : écart vs tick "
                             "exact mesuré sur la référence (26 % d'images mal "
                             "classées, 3 vb −6,1 pts) — jamais présenté comme exact")
                return ("gap", False, rows, notes)
        elif src == "csv" and csv_gaps:
            rows = [(None, int(round(g / VB_MS))) for g in csv_gaps]
            notes.append("csv : span complet (pas d'horloge commune avec le log), "
                         "vb ESTIMÉ = round(gap_ms/16,6667 ms)")
            return ("csv", False, rows, notes)
    return (None, False, [], notes)


def analyze_leg(legdir, window_kind, source_want):
    """Distribution vb d'une manche : source, fenêtre, comptes, hist_*."""
    label = os.path.basename(os.path.abspath(legdir)) or "manche"
    d = {"label": label, "path": os.path.abspath(legdir), "present": False,
         "source": None, "exact": False, "window": None, "notes": [],
         "dist": None, "hist_checks": []}
    if os.path.isfile(legdir) and os.path.basename(legdir) in ("frames.bin",
                                                               "frametimeline.csv"):
        legdir = os.path.dirname(os.path.abspath(legdir))
        d["path"] = legdir
    if not os.path.isdir(legdir):
        d["notes"].append("manche absente : %s" % legdir)
        return d
    d["present"] = True

    injections, fb_by_file = [], {}
    for name in LOG_CANDIDATES:
        p = os.path.join(legdir, name)
        if os.path.isfile(p):
            s = scan_log(p)
            injections.extend(s["vpads"])
            if s["fb"]:
                fb_by_file[name] = s["fb"]
    seen, uniq = set(), []
    for v in sorted(injections):
        if v not in seen:
            seen.add(v)
            uniq.append(v)
    injections = uniq
    # log : un seul fichier source (ps3base.log prioritaire) — nav.log peut
    # doubler ps3base.log ; ne jamais concaténer.
    fb_rows = []
    for name in LOG_CANDIDATES:
        if name in fb_by_file:
            fb_rows = fb_by_file[name]
            break

    window = leg_window(injections, window_kind)
    if window_kind != "all" and window is None:
        d["notes"].append("fenêtre %s indéterminée (aucune injection exploitable) "
                          ": span complet" % window_kind)
    d["window"] = window

    records, finfo = None, None
    fpath = os.path.join(legdir, "frames.bin")
    if os.path.isfile(fpath):
        records, finfo = parse_frames_bin(fpath)
        d["notes"].extend(finfo["notes"])
    else:
        d["notes"].append("frames.bin absent")
    if records is None and os.path.isfile(fpath):
        records = []
        d["notes"].append("frames.bin illisible/sans en-tête GFRM1")

    csv_gaps = []
    cpath = os.path.join(legdir, "frametimeline.csv")
    if os.path.isfile(cpath):
        try:
            with open(cpath, encoding="utf-8", errors="replace", newline="") as fh:
                for row in csv.DictReader(fh):
                    try:
                        g = float(row.get("gap_ms"))
                    except (TypeError, ValueError):
                        continue
                    if math.isfinite(g) and g >= 0:
                        csv_gaps.append(g)
        except Exception as exc:
            d["notes"].append("frametimeline.csv illisible (%s)" % exc)

    src, exact, rows, src_notes = pick_source(records or [], fb_rows, csv_gaps,
                                              window, source_want)
    d["notes"].extend(src_notes)
    if src is None:
        d["notes"].append("aucun vb exploitable (ni GVBS1, ni log vb=, "
                          "ni gap frames.bin/csv)")
        return d
    d["source"], d["exact"] = src, exact
    counter = collections.Counter(vb for _t, vb in rows)
    d["dist"] = dist_summary(counter)

    if records:
        gaps_span = [g for (_t, g, _nb) in records]
        gaps_win = ([g for (t, g, _nb) in records if in_window(t, window)]
                    if window is not None else None)
        d["hist_checks"] = hist_coherence(legdir, gaps_win, gaps_span)
    return d


# ------------------------------------------------------------------- bras

def arm_pool(legs, names):
    """Pool d'un bras (somme des comptes) + sources des manches utilisées."""
    counter = collections.Counter()
    srcs, exacts, used, notes = [], [], [], []
    for nm in names:
        lg = legs.get(nm)
        if lg is None or lg["dist"] is None:
            continue
        used.append(nm)
        srcs.append(lg["source"])
        exacts.append(lg["exact"])
        for k, v in lg["dist"]["counts_detail"].items():
            counter[int(k)] += int(v)
    pool = dist_summary(counter) if used else None
    return {"counter": counter, "legs_used": used,
            "sources": srcs, "exact_flags": exacts, "dist": pool,
            "exact": all(exacts) if exacts else False,
            "source_id": srcs[0] if srcs and len(set(srcs)) == 1 else
                         ("mixte-exact" if exacts and all(exacts) else
                          ("mixte" if srcs else None)),
            "notes": notes}


def comparable(pool_a, pool_b):
    """(bool, raison) : comparabilité A/B des sources poolées."""
    if pool_a["dist"] is None or pool_b["dist"] is None:
        return False, "bras sans distribution vb exploitable"
    if pool_a["exact"] and pool_b["exact"]:
        return True, ""
    if pool_a["source_id"] is not None and pool_a["source_id"] == pool_b["source_id"]:
        return True, ""
    return False, ("sources incomparables (%s vs %s : exact vs estimé ou ids "
                   "différents) — verdict refusé plutôt qu'inventé"
                   % (pool_a["source_id"], pool_b["source_id"]))


def _diff_block(pool_a, pool_b, key):
    """Delta Newcombe (B−A, points) d'une fraction + IC95 ; None si n nul."""
    ga, gb = pool_a["dist"][key], pool_b["dist"][key]
    if not ga["n"] or not gb["n"]:
        return None
    d, lo, hi = newcombe_diff(ga["k"], ga["n"], gb["k"], gb["n"])
    return {"delta_pct": rnd(100.0 * d),
            "ic95_pct": [rnd(100.0 * lo), rnd(100.0 * hi)],
            "seuil_pts": rnd(100.0 * min(abs(lo), abs(hi))) if lo * hi > 0
             else 0.0}


def compare_arms(pool_a, pool_b):
    """Test A/B sur ≥3 vb (verdict) et ≥4 vb : Δ Newcombe + z (≥3 vb).

    Verdict par exclusion de 0 de l'IC95 de Δ(≥3 vb). Δ refusé si les
    sources des bras diffèrent (exact vs estimé, ids hors classe exacte).
    """
    out = {"comparable": False, "raison": None, "diff": None, "diff_ge4": None,
           "z": None, "p_value": None, "verdict": "indéterminée"}
    ok, raison = comparable(pool_a, pool_b)
    if not ok:
        out["raison"] = raison
        return out
    out["comparable"] = True
    ga, gb = pool_a["dist"]["ge3vb"], pool_b["dist"]["ge3vb"]
    if ga["n"] < MIN_POOL or gb["n"] < MIN_POOL:
        out["raison"] = ("effectif poolé insuffisant (%d vs %d < %d/bras)"
                         % (ga["n"], gb["n"], MIN_POOL))
        return out
    diff = _diff_block(pool_a, pool_b, "ge3vb")
    zt = two_prop_z(ga["k"], ga["n"], gb["k"], gb["n"])
    _d, lo, hi = newcombe_diff(ga["k"], ga["n"], gb["k"], gb["n"])
    out["diff"] = diff
    out["diff_ge4"] = _diff_block(pool_a, pool_b, "ge4vb")
    if zt:
        out["z"], out["p_value"] = rnd(zt[0]), rnd(zt[1], 6)
    if hi < 0:
        out["verdict"] = "amélioration"
    elif lo > 0:
        out["verdict"] = "dégradation"
    else:
        out["verdict"] = "neutre"
    return out


# --------------------------------------------------------------------- rendu

def src_tag(pool, leg=None):
    """Étiquette de source d'un bras poolé (ou d'une manche si pool absent)."""
    if pool is not None and pool.get("dist") is not None:
        if not pool["exact"]:
            return "source=estimée"
        return "source=%s" % (pool["source_id"] or "exacte")
    if leg is not None and leg.get("dist") is not None:
        return "source=estimée" if not leg["exact"] else "source=%s" % (leg["source"] or "exacte")
    return "source=n/a"


def win_txt(legs, pools, window_kind):
    """Fenêtre affichée (1re manche du bras ayant une fenêtre) ; sinon span."""
    for leg in legs.values():
        w = leg.get("window")
        if w:
            return "fenêtre %s [%s..%s]" % (w["kind"], fmt(w["lo"], 2), fmt(w["hi"], 2))
    if window_kind == "all":
        return "span complet"
    return "span complet (fenêtre %s indéterminée)" % window_kind


def _pct1(fr):
    return NA if fr is None or fr["pct"] is None else "%.1f%% (%d/%d)" % (fr["pct"], fr["k"], fr["n"])


def _delta_txt(diff):
    if diff is None:
        return " — Δ refusé (sources incomparables/n)"
    lo, hi = diff["ic95_pct"]
    return " — Δ=%s pts IC95 [%s ; %s]" % (fmt(diff["delta_pct"], 1), fmt(lo, 1), fmt(hi, 1))


def vb_head_lines(legs, pools, comp, window_kind):
    """3 lignes standard (docs/perf/VERDICT-VB.md) : ≥3 vb, ≥4 vb, verdict."""
    wtxt = win_txt(legs, pools, window_kind)
    pa, pb = pools.get("A"), pools.get("B")
    da = pa["dist"] if pa and pa["dist"] else None
    db = pb["dist"] if pb and pb["dist"] else None
    lines = []
    if da is None and db is None:
        # manche unique : chiffres du bras disponible, sans Δ
        leg = next((legs[n] for n in legs if legs[n].get("dist")), None)
        if leg is None:
            return ["vb : ≥3 vb A=n/a vs B=n/a — Δ=refusé (source=n/a) ; %s, n=0" % wtxt,
                    "vb : ≥4 vb A=n/a vs B=n/a — Δ=refusé (source=n/a) ; %s, n=0" % wtxt,
                    "verdict : indéterminée — aucun vb exploitable (objectif final ≥3 vb ≈ 0 ; jalon 0 ≥4 vb, jamais présenté comme objectif atteint)"]
        dist, tag = leg["dist"], src_tag(None, leg)
        lines.append("vb : ≥3 vb [%s] %s — Δ=n/a (bras unique) ; %s, n=%d"
                     % (tag, _pct1(dist["ge3vb"]), wtxt, dist["n"]))
        lines.append("vb : ≥4 vb [%s] %s — Δ=n/a (bras unique) ; %s, n=%d"
                     % (tag, _pct1(dist["ge4vb"]), wtxt, dist["n"]))
        lines.append("verdict : indéterminée (bras unique, pas de comparaison) — objectif final ≥3 vb ≈ 0 ; jalon 0 ≥4 vb, jamais présenté comme objectif atteint")
        return lines
    diff3 = comp["diff"] if comp and comp.get("diff") else None
    diff4 = comp["diff_ge4"] if comp and comp.get("diff_ge4") else None
    ga3 = da["ge3vb"] if da else None
    gb3 = db["ge3vb"] if db else None
    ga4 = da["ge4vb"] if da else None
    gb4 = db["ge4vb"] if db else None
    na = ga3["n"] if ga3 else 0
    nb = gb3["n"] if gb3 else 0
    lines.append("vb : ≥3 vb A=%s vs B=%s%s [%s vs %s] ; %s, nA=%d nB=%d"
                 % (_pct1(ga3), _pct1(gb3), _delta_txt(diff3),
                    src_tag(pa), src_tag(pb), wtxt, na, nb))
    lines.append("vb : ≥4 vb A=%s vs B=%s%s [%s vs %s] ; %s, nA=%d nB=%d"
                 % (_pct1(ga4), _pct1(gb4), _delta_txt(diff4),
                    src_tag(pa), src_tag(pb), wtxt, na, nb))
    verdict_txt = (comp or {}).get("verdict", "indéterminée")
    if comp and comp.get("diff") is None and comp.get("raison"):
        extra = " — Δ refusé : %s" % comp["raison"]
    else:
        extra = ""
    lines.append("verdict : %s%s — objectif final ≥3 vb ≈ 0 ; jalon 0 ≥4 vb, "
                 "jamais présenté comme objectif atteint" % (verdict_txt, extra))
    return lines


def markdown_table(pools, window_kind):
    """Tableau markdown des seuils ≥3 vb / ≥4 vb par bras."""
    pa, pb = pools.get("A"), pools.get("B")
    da = pa["dist"] if pa and pa["dist"] else None
    db = pb["dist"] if pb and pb["dist"] else None
    def cell(fr):
        return NA if fr is None or fr["pct"] is None else "%.1f%% (%d/%d)" % (fr["pct"], fr["k"], fr["n"])
    lines = ["| seuil | A | B | source A | source B | fenêtre |",
             "|---|---|---|---|---|---|"]
    for label, key in (("≥3 vb", "ge3vb"), ("≥4 vb", "ge4vb")):
        lines.append("| %s | %s | %s | %s | %s | %s |"
                     % (label, cell(da[key] if da else None), cell(db[key] if db else None),
                        src_tag(pa), src_tag(pb), window_kind))
    return "\n".join(lines)


def fmt_frac(fr):
    if fr is None or fr["pct"] is None:
        return NA
    lo, hi = fr["ic95_pct"]
    return "%s%% (k=%d/%d, IC95 [%s ; %s])" % (fmt(fr["pct"], 1), fr["k"],
                                              fr["n"], fmt(lo, 1), fmt(hi, 1))


def leg_lines(d):
    lines = []
    if not d["present"]:
        return ["%s : ABSENTE (%s)" % (d["label"], "; ".join(d["notes"]))]
    w = d["window"]
    wtxt = ("fenêtre %s [%s..%s] (%s)" % (w["kind"], fmt(w["lo"]), fmt(w["hi"]),
                                         w["source"]) if w
            else "span complet")
    src = d["source"] or NA
    tag = "exact" if d["exact"] else ("estimé" if src else "aucune")
    lines.append("%s [%s, %s] %s" % (d["label"], src, tag, wtxt))
    if d["dist"] is None:
        lines.append("  distribution : n/a — %s" % "; ".join(d["notes"]))
        return lines
    dist = d["dist"]
    detail = " ".join("%dvb=%d (%.1f%%)" % (k, dist["counts"][str(k)],
                                            100.0 * dist["counts"][str(k)] / dist["n"]
                                            if dist["n"] else 0)
                      for k in range(0, 7))
    lines.append("  n=%d | %s | ≥6vb=%d (%.1f%%)"
                 % (dist["n"], detail, dist["count_ge6"],
                    100.0 * dist["count_ge6"] / dist["n"] if dist["n"] else 0))
    lines.append("  2 vb : %s | 3 vb : %s" % (fmt_frac(dist["vb2"]),
                                              fmt_frac(dist["vb3"])))
    lines.append("  ≥4 vb : %s | ≥3 vb : %s" % (fmt_frac(dist["ge4vb"]),
                                                fmt_frac(dist["ge3vb"])))
    for chk in d["hist_checks"]:
        if chk["scope"] == "périmètre inconnu":
            lines.append("  hist_* %s (total=%d) : périmètre inconnu "
                         "(≠ fenêtre/span recount) — écart signalé"
                         % (chk["fichier"], chk["total_declare"]))
        elif chk["conforme"]:
            lines.append("  hist_* %s (total=%d, %s) : conforme "
                         "(recount GFRM1 identique)" % (chk["fichier"],
                                                        chk["total_declare"],
                                                        chk["scope"]))
        else:
            parts = ["%s Δ%+d (déclaré %d, recount %d)"
                     % (e["bucket"], e["delta"], e["declare"], e["recount"])
                     for e in chk["ecarts"]]
            lines.append("  hist_* %s (total=%d, %s) : ÉCARTS — %s"
                         % (chk["fichier"], chk["total_declare"], chk["scope"],
                            "; ".join(parts)))
    for note in d["notes"]:
        lines.append("  note : " + note)
    return lines


def render_text(legs, pools, comp, expected, window_kind="marche"):
    lines = ["xbox-vb-dist — distribution des vblanks/image"]
    lines.extend(vb_head_lines(legs, pools, comp, window_kind))
    for nm in expected:
        lines.extend(leg_lines(legs[nm]))
    for arm in ("A", "B"):
        pool = pools.get(arm)
        if pool is None or pool["dist"] is None:
            continue
        dist = pool["dist"]
        lines.append("bras %s poolé [%s] (manches %s) : n=%d | 2 vb %s | "
                     "3 vb %s | ≥4 vb %s | ≥3 vb %s"
                     % (arm, pool["source_id"], ", ".join(pool["legs_used"]),
                        dist["n"], fmt_frac(dist["vb2"]), fmt_frac(dist["vb3"]),
                        fmt_frac(dist["ge4vb"]), fmt_frac(dist["ge3vb"])))
    if comp is not None:
        if comp["diff"] is not None:
            dd = comp["diff"]
            lines.append("Δ≥3 vb (B−A) : %s pts, IC95 Newcombe [%s ; %s], "
                         "z=%s, p=%s — seuil calculé (IC95 excluant 0) : "
                         "%s pts à ces effectifs"
                         % (fmt(dd["delta_pct"], 1), fmt(dd["ic95_pct"][0], 1),
                            fmt(dd["ic95_pct"][1], 1), fmt(comp["z"]), 
                            fmt(comp["p_value"], 4), fmt(dd["seuil_pts"], 1)))
        elif comp["raison"]:
            lines.append("Δ≥4 vb (B−A) : refusé — %s" % comp["raison"])
            lines.append("comparaison A/B : %s" % comp["raison"])
        lines.append("verdict : %s" % comp["verdict"])
    return "\n".join(lines)


def leg_json(d):
    return {"label": d["label"], "path": d["path"], "present": d["present"],
            "source": d["source"], "exact": d["exact"], "window": d["window"],
            "notes": d["notes"], "dist": d["dist"],
            "hist_checks": d["hist_checks"]}


# ---------------------------------------------------------------------- main

def resolve_mode(args):
    """(mode, [(nom, chemin), ...]) : session ABBA/AB | jambes explicites."""
    paths = args.paths
    if len(paths) == 1:
        root = paths[0]
        if os.path.isdir(root):
            present = {n for n in ABBA if os.path.isdir(os.path.join(root, n))}
            if present:
                expected = list(ABBA)
                return "session", [(n, os.path.join(root, n)) for n in expected]
            present = {n for n in SIMPLE if os.path.isdir(os.path.join(root, n))}
            if present:
                return "session", [(n, os.path.join(root, n)) for n in SIMPLE]
        return "single", [(os.path.basename(os.path.abspath(root)) or "manche",
                            root)]
    if len(paths) == 2:
        a, b = paths
        return "pair", [("A", a), ("B", b)]
    return None, []


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Distribution des vblanks/image (2/3/≥4/≥3 vb, IC Wilson) "
                    "et comparaison A/B de ≥3 vb (Newcombe).")
    ap.add_argument("paths", nargs="*", metavar="SESSION|MANCHE",
                    help="session (A1/B1/B2/A2 ou A/B), une manche, ou A B")
    ap.add_argument("--window", choices=("marche", "conduite", "all"),
                    default="marche", help="fenêtre (défaut marche ly-)")
    ap.add_argument("--source", choices=("auto", "gvbs", "log", "gap", "csv"),
                    default="auto", help="source des vb (défaut auto)")
    ap.add_argument("--json", action="store_true", help="sortie JSON")
    ap.add_argument("--markdown", action="store_true",
                    help="ajouter un tableau markdown des seuils ≥3 vb/≥4 vb")
    args = ap.parse_args(argv)

    if not args.paths:
        ap.print_usage(sys.stderr)
        return 1
    mode, pairs = resolve_mode(args)
    if mode is None:
        print("il faut une session, une manche, ou deux manches A B",
              file=sys.stderr)
        return 1
    try:
        legs = {}
        for name, path in pairs:
            d = analyze_leg(path, args.window, args.source)
            if name != d["label"] and mode in ("session", "pair"):
                d["label"] = name
            legs[name] = d
        expected = [n for n, _p in pairs]
        pools, comp = {}, None
        if mode == "session":
            names_a = ("A1", "A2") if "A1" in legs else ("A",)
            names_b = ("B1", "B2") if "B1" in legs else ("B",)
            pools = {"A": arm_pool(legs, names_a), "B": arm_pool(legs, names_b)}
            comp = compare_arms(pools["A"], pools["B"])
        elif mode == "pair":
            pools = {"A": arm_pool(legs, ("A",)), "B": arm_pool(legs, ("B",))}
            comp = compare_arms(pools["A"], pools["B"])
    except Exception as exc:  # jamais de traceback : indéterminée
        if args.json:
            print(json.dumps({"tool": "xbox-vb-dist", "verdict": "indéterminée",
                              "erreur": str(exc),
                              "legs": {}, "bras": {}, "comparaison": None},
                             indent=2, ensure_ascii=False))
        else:
            print("xbox-vb-dist : indéterminée (erreur interne: %s)" % exc)
        return 3

    if comp is None:
        verdict_txt, code = "indéterminée (bras unique, pas de comparaison)", 0
    else:
        verdict_txt = comp["verdict"]
        code = 0 if verdict_txt in ("amélioration", "neutre", "dégradation") else 3

    if args.json:
        payload = {"tool": "xbox-vb-dist", "mode": mode,
                   "window_kind": args.window, "source_want": args.source,
                   "verdict": verdict_txt,
                   "vb_lines": vb_head_lines(legs, pools, comp, args.window),
                   "legs": {n: leg_json(legs[n]) for n in expected},
                   "bras": {a: {"source_id": pools[a]["source_id"],
                                "exact": pools[a]["exact"],
                                "legs_used": pools[a]["legs_used"],
                                "dist": pools[a]["dist"]}
                            for a in pools},
                   "comparaison": comp}
        print(json.dumps(payload, indent=2, ensure_ascii=False))
    else:
        print(render_text(legs, pools, comp, expected, args.window))
        if args.markdown and pools:
            print("\n" + markdown_table(pools, args.window))
    return code


if __name__ == "__main__":
    raise SystemExit(main())
