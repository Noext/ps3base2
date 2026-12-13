#!/usr/bin/env python3
"""Verdict on/off d'une session live Xbox en phases — 3 lignes superviseur.

Usage : xbox-live-phases.py SESSION [--short] [--json] [--bootstrap N]
        [--phases off:60,on:60,off:60,on:60]
SESSION = dossier d'une session vivante (--phases off:60,on:60,off:60,on:60,
caméra fixe) : ps3base.log, fixe-anchor.txt, live-phases.txt, segments.json
(optionnel), phase-N-mode.log (optionnel), frames.bin (optionnel).
Produit, dans l'ordre :
  1. `spikes/min on vs off` : images >50 ms/min (compteurs blocs si pas de
     frames.bin), on contre off (moyenne des phases valides), Δ et %.
  2. `p99 on vs off`        : p99 des gaps, on contre off (Δ et %).
  3. `conclusion`           : gain/perte/neutre/mitigé/indéterminée.
Puis (sauf --short) le tableau par phase. --json : même contenu en JSON.

Attribution image→phase (même patron que live_extract de
xbox-live-ab-session.sh) : bascules `live: mode=` du log, fenêtre utile
[t_i+5, t_{i+1}-5) ; phase 1 ancrée à l'amorçage/[t_1-R_1+5, t_1-5).
Amorçage = premier `mode=off` au boot, retiré seulement si le compte
colle exactement aux phases attendues. Images : frames.bin GFRM1 si
présent (gap + wait_ms si apparié, sinon gap), sinon intervalles entre
lignes `rsx: flip` (Δt/Δcompteur) ; attentes flip = lignes
`framebudget: wait_ms=` si présentes, distribution des gaps sinon.
Cohérence (invalidante par phase) : une bascule `live: mode=` du mode
attendu doit exister dans ±2 s du début de phase attendu = amorçage
(premier `live:`) + durées nominales cumulées ; phase 1 ancrée à
l'amorçage. Une phase sans bascule loguée ou hors ±2 s est exclue
(partielle), jamais comptée dans l'autre bras.
Par phase valide : images, durée, p50/p95/p99/p99.9/max, spikes/min,
attentes ≥5/10/20/50 ms (n et % des images de la phase).
On vs off : phase par phase (Δ des phases appariées adjacentes) et en
moyenne sur les phases valides ; IC95 bootstrap (blocs circulaires L=10,
graine fixe) sur Δspikes/min et Δp99 moyens. Conclusion : Δspikes/min
≤-20 % → gain ; ≥+20 % → perte ; sinon neutre ; p99 contradictoire →
mitigé ; phase manquante/bascule absente signalée ; bras sans donnée →
indéterminée. Tolérant : absent/corrompu → n/a ou invalide, jamais de
traceback. Stdlib uniquement. Lecture seule.
"""
from __future__ import annotations
import argparse, json, math, os, random, re, struct, sys

NA = "n/a"
SEED = 20261213
BLOCK = 10
GAIN_PCT = 20.0
TOL_S = 2.0
TRIM_S = 5.0
GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")
REC_SIZE = 80

RE_TS = re.compile(r"^([A-Za-z])\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_TS_BR = re.compile(r"^\[\s*([0-9]+(?:\.[0-9]+)?)\s*\]")
RE_LIVE = re.compile(r"live:\s*mode=(on|off)\b", re.I)
RE_FLIP = re.compile(r"\brsx:\s*flip\s+(\d+)\b", re.I)
RE_WORST = re.compile(r"\bworst\s+([0-9]+(?:\.[0-9]+)?)\s*ms\b", re.I)
RE_GE50 = re.compile(r">50ms\s+(\d+)", re.I)
RE_GE100 = re.compile(r">100ms\s+(\d+)", re.I)
RE_FB_WAIT = re.compile(r"\bwait_ms=([0-9]+(?:\.[0-9]+)?)")
RE_LOST = re.compile(r"DEVICE\s+LOST", re.I)
BUCKET_MS = (5.0, 10.0, 20.0, 50.0)


def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def fmt_s(v, nd=2):
    return NA if v is None else ("%+.*f" % (nd, float(v)))


def quantile(sorted_vals, q):
    if not sorted_vals:
        return None
    if len(sorted_vals) == 1:
        return sorted_vals[0]
    pos = q * (len(sorted_vals) - 1)
    lo, hi = int(pos), min(int(pos) + 1, len(sorted_vals) - 1)
    return sorted_vals[lo] + (pos - lo) * (sorted_vals[hi] - sorted_vals[lo])


def rel_delta(a, b):
    if a is None or b is None:
        return None, None
    if a == 0:
        return round(b - a, 4), None
    return round(b - a, 4), round(100.0 * (b - a) / a, 3)


def t_of(line):
    m = RE_TS.match(line)
    if m:
        return float(m.group(2))
    m = RE_TS_BR.match(line)
    return float(m.group(1)) if m else None


def parse_phases(raw):
    spec = []
    for e in (raw or "").split(","):
        e = e.strip()
        if not e or ":" not in e:
            continue
        mode, secs = e.split(":", 1)
        mode = mode.strip().lower()
        try:
            secs = float(secs.strip())
        except ValueError:
            continue
        if mode in ("on", "off") and secs > 0:
            spec.append((mode, secs))
    return spec


def read_anchor(session):
    p = os.path.join(session, "fixe-anchor.txt")
    try:
        return float(open(p, encoding="utf-8", errors="replace").read().strip().splitlines()[0])
    except Exception:
        return None


def scan_log(path):
    """Mono-passe : bascules live:, flips-blocs, framebudget wait_ms, pertes."""
    out = {"live": [], "flips": [], "waits": [], "lost": 0, "last_t": None}
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return out
    with fh:
        for line in fh:
            t = t_of(line)
            if t is None:
                continue
            if out["last_t"] is None or t > out["last_t"]:
                out["last_t"] = t
            ml = RE_LIVE.search(line)
            if ml:
                out["live"].append((t, ml.group(1).lower()))
                continue
            mf = RE_FLIP.search(line)
            if mf:
                w = RE_WORST.search(line)
                g50 = RE_GE50.search(line)
                g100 = RE_GE100.search(line)
                out["flips"].append((t, int(mf.group(1)),
                                      float(w.group(1)) if w else None,
                                      int(g50.group(1)) if g50 else None,
                                      int(g100.group(1)) if g100 else None))
                continue
            mw = RE_FB_WAIT.search(line)
            if mw and "framebudget" in line:
                out["waits"].append((t, float(mw.group(1))))
            if RE_LOST.search(line):
                out["lost"] += 1
    return out


def parse_frames_bin(session):
    """Gaps GFRM1 de LocalState\\session (frames.bin), sinon None."""
    path = os.path.join(session, "frames.bin")
    if not os.path.isfile(path):
        return None
    try:
        data = open(path, "rb").read()
    except Exception:
        return None
    if len(data) < REC_SIZE + 8 or data[:8] != GFRM_MAGIC:
        return None
    body = data[8:]
    recs = []
    for i in range(len(body) // REC_SIZE):
        row = GFRM_REC.unpack(body[i * REC_SIZE:(i + 1) * REC_SIZE])
        t, gap = float(row[0]), float(row[1])
        if math.isfinite(t) and math.isfinite(gap) and gap >= 0:
            recs.append((t, gap))
    return recs if len(recs) >= 2 else None


def resolve_phases(session, scan, spec_arg):
    """Spec phases : --phases > live-phases.txt > segments.json > défaut."""
    raw = spec_arg or ""
    if not raw:
        p = os.path.join(session, "live-phases.txt")
        try:
            raw = open(p, encoding="utf-8", errors="replace").read().strip().splitlines()[0]
        except Exception:
            raw = ""
    spec = parse_phases(raw)
    if spec:
        return spec, raw
    seg = {}
    try:
        seg = json.load(open(os.path.join(session, "segments.json"), encoding="utf-8"))
    except Exception:
        seg = {}
    phs = seg.get("phases") or []
    spec = []
    for p in phs:
        m = str(p.get("mode") or "").lower()
        try:
            s = float(p.get("seconds"))
        except Exception:
            s = 60.0
        if m in ("on", "off"):
            spec.append((m, s))
    if spec:
        joined = ",".join("%s:%g" % (m, s) for m, s in spec)
        return spec, joined
    return [("off", 60.0), ("on", 60.0), ("off", 60.0)], "off:60,on:60,off:60"


def windows_for(spec, live, scan):
    """Fenêtres utiles + bascule utile par phase (patron live_extract :
    amorçage retiré seulement si le compte colle aux phases attendues)."""
    events = list(live)
    exp = [m for m, _s in spec]
    ev_modes = [m for _t, m in events]
    useful = events
    if len(events) == len(spec) + 1 and ev_modes[:1] == ["off"] and ev_modes[1:] == exp:
        useful = events[1:]
    elif len(events) >= 2 and ev_modes[:1] == ["off"] and ev_modes[1:2] == ["on"] \
            and len(spec) == len(events) - 1:
        useful = events[1:]
    starts = [t for t, _m in useful]
    t_seed = events[0][0] if events else None
    flips = scan["flips"]
    first_flip_t = flips[0][0] if flips else None
    last_t = scan["last_t"]
    wins, bascule = [], []
    for i, (_mode, sec) in enumerate(spec):
        if i >= len(starts):
            wins.append(None)
            bascule.append(None)
            continue
        ts = starts[i]
        bascule.append((ts, useful[i][1]))
        if i == 0:
            lo = ts - sec + TRIM_S
            if t_seed is not None:
                lo = max(lo, t_seed)
            if first_flip_t is not None:
                lo = max(lo, first_flip_t)
            hi = ts - TRIM_S
            if t_seed is not None and abs(ts - t_seed) < 1e-9 and len(starts) > 1:
                # amorçage confondu avec la phase 1 off : la fenêtre utile
                # commence aux flips et se termine à la bascule suivante.
                lo = first_flip_t if first_flip_t is not None else lo
                hi = starts[1] - TRIM_S
        else:
            lo = ts + TRIM_S
            hi = (starts[i + 1] - TRIM_S) if i + 1 < len(starts) else last_t
        if lo is not None and hi is not None and lo > hi:
            lo, hi = hi, lo
        wins.append([lo, hi])
    return wins, bascule, useful


def intervals_in(flips, w):
    """Intervalles par image (ms) des transitions d'arrivée dans w."""
    if w is None or not flips:
        return []
    lo, hi = w
    vals = []
    for i in range(1, len(flips)):
        t, c = flips[i][0], flips[i][1]
        if lo is None or hi is None or not (lo <= t <= hi):
            continue
        pt, pc = flips[i - 1][0], flips[i - 1][1]
        dt, dc = t - pt, c - pc
        if dc > 0 and dt > 0:
            vals.append(dt / dc * 1000.0)
    return vals


def blocks_in(flips, w):
    """Blocs (Δflips, ge50, ge100, worst) d'arrivée dans w."""
    if w is None or not flips:
        return []
    lo, hi = w
    out = []
    for i in range(1, len(flips)):
        t, c, wv, g50, g100 = flips[i]
        if lo is None or hi is None or not (lo <= t <= hi):
            continue
        pt, pc = flips[i - 1][0], flips[i - 1][1]
        dc = c - pc
        if dc <= 0:
            dc = c
        if dc > 0:
            out.append((dc, g50, g100, wv))
    return out


def stats_of(vals):
    """p50/p95/p99/p99.9/max + buckets d'attente (n, % des images)."""
    if not vals:
        return {"images": 0, "p50_ms": None, "p95_ms": None, "p99_ms": None,
                "p999_ms": None, "max_ms": None, "mean_ms": None, "waits": {}}
    s = sorted(vals)
    waits = {}
    for th in BUCKET_MS:
        n = sum(1 for v in vals if v >= th)
        waits[">=%gms" % th] = {"n": n, "pct": round(100.0 * n / len(vals), 3)}
    return {"images": len(vals),
            "p50_ms": round(quantile(s, 0.50), 3),
            "p95_ms": round(quantile(s, 0.95), 3),
            "p99_ms": round(quantile(s, 0.99), 3),
            "p999_ms": round(quantile(s, 0.999), 3),
            "max_ms": round(s[-1], 3),
            "mean_ms": round(sum(vals) / len(vals), 3),
            "waits": waits}


def analyze(session, spec_arg=None, bootstrap=2000):
    sess = os.path.basename(os.path.abspath(session))
    scan = scan_log(os.path.join(session, "ps3base.log"))
    frames = parse_frames_bin(session)
    spec, raw = resolve_phases(session, scan, spec_arg)
    anchor = read_anchor(session)
    wins, bascule, useful = windows_for(spec, scan["live"], scan)
    exp_starts_wall = None
    issues = []
    if scan["lost"]:
        issues.append("DEVICE LOST (%d)" % scan["lost"])
        issues.append("ce verdict ignore les pertes ? non: session marquée invalide")
    phases = []
    for i, (mode, sec) in enumerate(spec):
        name = "phase-%d-%s" % (i + 1, mode)
        d = {"index": i + 1, "name": name, "mode": mode, "seconds": sec,
             "window": wins[i], "valid": True, "invalid_reasons": [],
             "images": None, "duration_s": None, "spikes_per_min": None,
             "gaps": [], "waits_ms": [], "source": NA}
        b = bascule[i]
        d["bascul_t"] = b[0] if b else None
        d["bascul_mode"] = b[1] if b else None
        # --- cohérence : bascule loguée dans ±2 s du début de phase attendu.
        # Début attendu (temps log) : AMORCAGE (premier live:) + durées
        # nominales cumulées des phases précédentes. L'ancre fixe-anchor
        # est un temps chaise (epoch), incomparable aux t log : elle ne
        # sert pas au ±2 s (la bascule phase 1 = amorçage ou 1re bascule).
        exp_t = None
        if scan["live"]:
            t0_log = scan["live"][0][0]
            exp_t = t0_log + sum(spec[k][1] for k in range(i))
        if i == 0:
            # phase 1 : l'amorçage (premier live:) EST le début attendu.
            if b is None and not scan["live"]:
                d["invalid_reasons"].append("phase 1 sans bascule loguée")
                d["valid"] = False
            elif b is not None and b[1] != mode:
                d["invalid_reasons"].append(
                    "bascule phase 1 mode=%s ≠ attendu %s" % (b[1], mode))
                d["valid"] = False
            # amorçage confondu (phase 1 off = premier live:) : la bascule
            # utile de la phase 1 est le 1er live: ; cohérent par construction.
        else:
            if b is None:
                d["invalid_reasons"].append("phase %d sans bascule loguée" % (i + 1))
                d["valid"] = False
            else:
                if exp_t is not None and abs(b[0] - exp_t) > TOL_S:
                    d["invalid_reasons"].append(
                        "bascule %s à %.2fs, attendue %.2fs (±%.0fs : amorçage %.2fs + durées nominales)"
                        % (b[1], b[0], exp_t, TOL_S, scan["live"][0][0]))
                    d["valid"] = False
                if b[1] != mode:
                    d["invalid_reasons"].append(
                        "bascule phase %d mode=%s ≠ attendu %s" % (i + 1, b[1], mode))
                    d["valid"] = False
        d["expected_start_t"] = exp_t
        # --- images de la phase
        w = wins[i]
        gaps, waits_v, source = [], [], NA
        if w is not None:
            if frames:
                lo, hi = w
                gaps = [g for t, g in frames if lo <= t <= hi]
                source = "frames.bin GFRM1 (gap)"
            else:
                gaps = intervals_in(scan["flips"], w)
                source = "intervalles flips log" if gaps else NA
                if not gaps:
                    # repli : logs par phase déjà extraits (phase-N-mode.log)
                    ppath = os.path.join(session, name + ".log")
                    if os.path.isfile(ppath):
                        sub = scan_log(ppath)
                        gaps = intervals_in(sub["flips"], [sub["flips"][0][0] if sub["flips"] else None,
                                                          sub["flips"][-1][0] if sub["flips"] else None]) \
                            if sub["flips"] else []
                        source = "%s.log (repli)" % name if gaps else NA
            if w is not None:
                lo, hi = w
                if lo is not None and hi is not None:
                    waits_v = [v for t2, v in scan["waits"] if lo <= t2 <= hi]
                else:
                    waits_v = []
        elif frames:
            source = NA
        d["gaps"] = gaps
        d["waits_ms"] = waits_v
        d["source"] = source
        if w is not None:
            d["duration_s"] = round(w[1] - w[0], 3) if (w[0] is not None and w[1] is not None) else None
        d["images"] = len(gaps) if gaps else None
        if gaps and d["duration_s"]:
            spk = sum(1 for g in gaps if g > 50.0)
            if not frames:
                bl = blocks_in(scan["flips"], w)
                spk = sum(b[1] for b in bl if b[1] is not None) \
                    if bl and all(b[1] is not None for b in bl) else spk
            d["spikes_per_min"] = round(spk * 60.0 / d["duration_s"], 4)
        st = stats_of(gaps) if gaps else stats_of([])
        d["stats"] = st
        d["wait_stats"] = stats_of(waits_v) if waits_v else None
        if not gaps and d["valid"]:
            d["invalid_reasons"].append("aucune image exploitable dans la fenêtre")
            d["valid"] = False
        phases.append(d)
    if issues:
        issues = ["session: " + i for i in issues]
    return {"session": sess, "phases_raw": raw, "anchor_wall": anchor,
            "scan_lost": scan["lost"], "frames_bin": bool(frames),
            "live_events": [{"t": t, "mode": m} for t, m in scan["live"]],
            "useful_events": [{"t": t, "mode": m} for t, m in useful],
            "phases": phases, "issues": issues}


def circ_blocks(vals, block=BLOCK):
    """Blocs circulaires (listes) recouvrant vals, démarrés à chaque index."""
    n = len(vals)
    if n == 0:
        return []
    out = []
    for s in range(0, n, block):
        out.append([vals[(s + k) % n] for k in range(min(block, n))])
    return out


def boot_mean_ci(vals, n_iter, seed=SEED):
    """IC95 bootstrap (moyenne) sur blocs circulaires L=10."""
    n = len(vals)
    if n < 2 or n_iter < 50:
        return None
    blocks = circ_blocks(vals)
    nb = len(blocks)
    if nb < 2:
        return None
    rng = random.Random(seed)
    means = []
    for _ in range(n_iter):
        s, c = 0.0, 0
        for _i in range(nb):
            for v in blocks[rng.randrange(nb)]:
                s += v
                c += 1
        if c:
            means.append(s / c)
    if len(means) < 50:
        return None
    means.sort()
    return [round(quantile(means, 0.025), 4), round(quantile(means, 0.975), 4)]


def boot_delta_ci(a_vals, b_vals, stat, n_iter, seed=SEED):
    """IC95 bootstrap indépendant de stat(B)-stat(A) (blocs circulaires)."""
    if len(a_vals) < 2 or len(b_vals) < 2 or n_iter < 50:
        return None
    ab, bb = circ_blocks(a_vals), circ_blocks(b_vals)
    na, nbb = len(ab), len(bb)
    rng = random.Random(seed)

    def pick(blocks):
        return [v for _i in range(len(blocks)) for v in blocks[rng.randrange(len(blocks))]]

    diffs = []
    for _ in range(n_iter):
        sa, sb = pick(ab), pick(bb)
        va, vb = stat(sa), stat(sb)
        if va is not None and vb is not None:
            diffs.append(vb - va)
    if len(diffs) < 50:
        return None
    diffs.sort()
    return [round(quantile(diffs, 0.025), 4), round(quantile(diffs, 0.975), 4)]


def mean_of(vals):
    vals = [v for v in vals if v is not None]
    return round(sum(vals) / len(vals), 6) if vals else None


def arm_agg(phases, mode):
    used = [p for p in phases if p["mode"] == mode and p["valid"] and p["gaps"]]
    allg = [g for p in used for g in p["gaps"]]
    waits = [w for p in used for w in p["waits_ms"]]
    tot_dur = sum(p["duration_s"] for p in used if p["duration_s"])
    spk_min = None
    if used and tot_dur:
        spk_min = round(mean_of([p["spikes_per_min"] for p in used]) or 0.0, 4)
    return {"mode": mode, "phases_used": [p["name"] for p in used],
            "phases_total": sum(1 for p in phases if p["mode"] == mode),
            "images": len(allg) or None,
            "duration_s": round(tot_dur, 3) if tot_dur else None,
            "spikes_per_min": spk_min,
            "p50_ms": round(quantile(sorted(allg), 0.50), 3) if allg else None,
            "p95_ms": round(quantile(sorted(allg), 0.95), 3) if allg else None,
            "p99_ms": round(quantile(sorted(allg), 0.99), 3) if allg else None,
            "p999_ms": round(quantile(sorted(allg), 0.999), 3) if allg else None,
            "max_ms": round(max(allg), 3) if allg else None,
            "waits": ([{"bucket": ">=%gms" % th,
                        "n": sum(1 for v in waits if v >= th),
                        "pct": round(100.0 * sum(1 for v in waits if v >= th) / len(waits), 3)}
                       for th in BUCKET_MS] if waits else None),
            "_gaps": allg, "_waits": waits,
            "per_phase": {p["name"]: {"spikes_per_min": p["spikes_per_min"],
                                       "p99_ms": p["stats"]["p99_ms"],
                                       "images": p["images"],
                                       "valid": p["valid"]} for p in used}}


def paired_deltas(phases):
    """Δ par paire adjacente (on - off voisin), phases valides seulement."""
    out = []
    for i in range(len(phases) - 1):
        a, b = phases[i], phases[i + 1]
        if not (a["valid"] and b["valid"] and a["gaps"] and b["gaps"]):
            continue
        off, on = (a, b) if a["mode"] == "off" else (b, a)
        d, r = rel_delta(off["spikes_per_min"], on["spikes_per_min"])
        d99, r99 = rel_delta(off["stats"]["p99_ms"], on["stats"]["p99_ms"])
        out.append({"pair": "%s/%s" % (off["name"], on["name"]),
                    "delta_spikes_per_min": d, "delta_spikes_pct": r,
                    "delta_p99_ms": d99, "delta_p99_pct": r99})
    return out


def comparable(res, n_iter):
    off, on = res["arms"]["off"], res["arms"]["on"]
    spk_ci = boot_delta_ci(off["_gaps"], on["_gaps"],
                            lambda vs: sum(1 for v in vs if v > 50.0) * 60.0 /
                            max(1e-9, sum(vs) / 1000.0), n_iter) \
        if (off["images"] and on["images"] and off["duration_s"] and on["duration_s"]) else None
    p99_ci = boot_delta_ci(off["_gaps"], on["_gaps"],
                           lambda vs: quantile(sorted(vs), 0.99), n_iter) \
        if (off["images"] and on["images"]) else None
    mean_ci_on = boot_mean_ci(on["_gaps"], n_iter)
    mean_ci_off = boot_mean_ci(off["_gaps"], n_iter)
    return {"spikes_per_min": spk_ci, "p99_ms": p99_ci,
            "mean_ms_on": mean_ci_on, "mean_ms_off": mean_ci_off}


def build_lines(res):
    off, on = res["arms"]["off"], res["arms"]["on"]
    ci = res["bootstrap"]
    d_spk, r_spk = rel_delta(off["spikes_per_min"], on["spikes_per_min"])
    line1 = "spikes/min on vs off : on %s/min vs off %s/min" % (
        fmt(on["spikes_per_min"], 2), fmt(off["spikes_per_min"], 2))
    if d_spk is not None:
        line1 += " — Δ %s/min (%s%%)" % (fmt_s(d_spk, 2),
            fmt_s(r_spk, 1) if r_spk is not None else NA)
    if ci.get("spikes_per_min"):
        line1 += " [IC95 Δ/min %s..%s]" % (fmt(ci["spikes_per_min"][0], 2), fmt(ci["spikes_per_min"][1], 2))
    d99, r99 = rel_delta(off["p99_ms"], on["p99_ms"])
    line2 = "p99 on vs off : on %s ms vs off %s ms" % (fmt(on["p99_ms"], 2), fmt(off["p99_ms"], 2))
    if d99 is not None:
        line2 += " — Δ %s ms (%s%%)" % (fmt_s(d99, 2), fmt_s(r99, 1) if r99 is not None else NA)
    if ci.get("p99_ms"):
        line2 += " [IC95 Δms %s..%s]" % (fmt(ci["p99_ms"][0], 2), fmt(ci["p99_ms"][1], 2))
    # --- conclusion
    invalid = [p["name"] for p in res["phases"] if not p["valid"]]
    both_zero = (off["spikes_per_min"] == 0 and on["spikes_per_min"] == 0)
    if off["spikes_per_min"] is None or on["spikes_per_min"] is None:
        miss = [m for m, v in (("on", on["spikes_per_min"]), ("off", off["spikes_per_min"])) if v is None]
        line3 = "conclusion : indéterminée — spikes/min inconnu bras %s" % ", ".join(miss)
    else:
        if both_zero:
            head = "neutre — aucun spike >50 ms des deux côtés"
        elif r_spk is not None and r_spk <= -GAIN_PCT:
            head = "gain — on réduit les spikes de %.1f%%" % abs(r_spk)
        elif r_spk is not None and r_spk >= GAIN_PCT:
            head = "perte — on augmente les spikes de %.1f%%" % r_spk
        elif off["spikes_per_min"] == 0:
            head = "perte — off à 0 spike/min, on à %s/min" % fmt(on["spikes_per_min"], 2)
        elif on["spikes_per_min"] == 0:
            head = "gain — on à 0 spike/min, off à %s/min" % fmt(off["spikes_per_min"], 2)
        else:
            head = "neutre — Δspikes/min %s%% sous le seuil de %.0f%%" % (fmt_s(r_spk, 1), GAIN_PCT)
        if off["p99_ms"] is not None and on["p99_ms"] is not None:
            gain_spk = head.startswith("gain")
            perte_spk = head.startswith("perte")
            if d99 is not None and ((gain_spk and d99 > 0) or (perte_spk and d99 < 0)):
                head += ", mais p99 %s (%s ms) → mitigé" % (
                    "en hausse" if d99 > 0 else "en baisse", fmt_s(d99, 2))
            elif gain_spk:
                head += ", p99 en baisse"
            elif perte_spk:
                head += ", p99 en hausse"
        line3 = "conclusion : " + head
    if invalid or res["issues"]:
        note = "phase(s) invalide(s) exclue(s) : %s" % ", ".join(invalid) if invalid else ""
        for p in res["phases"]:
            if not p["valid"]:
                note += (" " if note else "") + "[%s: %s]" % (p["name"], "; ".join(p["invalid_reasons"]))
        if res["issues"]:
            note += (" ; " if note else "") + "; ".join(res["issues"])
        body = line3[len("conclusion : "):] if line3.startswith("conclusion : ") else line3
        line3 = "conclusion : partielle (%s) — %s" % (note, body)
    return [line1, line2, line3]


def table_lines(res):
    out = ["| phase | mode | images | durée s | p50 ms | p95 ms | p99 ms | p99.9 ms | max ms | spikes/min | ≥5/10/20/50 ms (n) | valide |",
           "|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---|---|"]
    for p in res["phases"]:
        st = p["stats"]
        w5 = st.get("waits") or {}
        buck = "/".join(str((w5.get(">=%gms" % th) or {}).get("n", NA)) for th in BUCKET_MS)
        waits_src = p["wait_stats"]
        if waits_src:
            ww = waits_src.get("waits") or {}
            buck = "/".join(str((ww.get(">=%gms" % th) or {}).get("n", NA)) for th in BUCKET_MS) + " (wait_ms)"
        out.append("| %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |" % (
            p["name"], p["mode"],
            p["images"] if p["images"] is not None else NA,
            fmt(p["duration_s"], 1),
            fmt(st.get("p50_ms"), 2), fmt(st.get("p95_ms"), 2),
            fmt(st.get("p99_ms"), 2), fmt(st.get("p999_ms"), 2),
            fmt(st.get("max_ms"), 2), fmt(p["spikes_per_min"], 2), buck,
            "oui" if p["valid"] else "NON"))
    return out


def proof_lines(res):
    out = ["--- preuve détaillée ---", "session : %s" % res["session"],
           "phases (--phases/live-phases.txt/segments.json) : %s" % res["phases_raw"]]
    out.append("événements live : %s" % (", ".join("%s@%.2fs" % (e["mode"], e["t"]) for e in res["live_events"]) or NA))
    srcs = sorted({p["source"] for p in res["phases"]})
    out.append("source images : %s" % (" / ".join(srcs) if srcs else NA))
    out.append("bascule attendue ±%.0fs du début nominal (amorçage + durées cumulées) ; "
               "fenêtre utile [t_i+5, t_{i+1}-5) ; phase 1 ancrée à l'amorçage" % TOL_S)
    for p in res["phases"]:
        w = p["window"]
        wtxt = "[%.2f..%.2f]" % (w[0], w[1]) if w and w[0] is not None and w[1] is not None else "n/a"
        extra = ""
        if not p["valid"]:
            extra = " | INVALIDE : " + "; ".join(p["invalid_reasons"])
        out.append("%s [%s] fenêtre %s bascule=%s attendu=%s | %s%s" % (
            p["name"], p["source"], wtxt,
            ("%.2fs %s" % (p["bascul_t"], p["bascul_mode"])) if p["bascul_t"] is not None else NA,
            fmt(p["expected_start_t"], 2), "", extra))
    for lab in ("off", "on"):
        a = res["arms"][lab]
        out.append("moyenne %s (phases valides %s) : spikes/min %s p99 %sms p99.9 %sms max %sms images %s" % (
            lab, ",".join(a["phases_used"]) or NA, fmt(a["spikes_per_min"], 2),
            fmt(a["p99_ms"], 2), fmt(a["p999_ms"], 2), fmt(a["max_ms"], 2),
            a["images"] if a["images"] is not None else NA))
    for pd in res["paired"]:
        out.append("paire %s : Δspikes/min %s (%s%%) Δp99 %s ms (%s%%)" % (
            pd["pair"], fmt_s(pd["delta_spikes_per_min"], 2),
            fmt_s(pd["delta_spikes_pct"], 1), fmt_s(pd["delta_p99_ms"], 2),
            fmt_s(pd["delta_p99_pct"], 1)))
    ci = res["bootstrap"]
    out.append("IC95 bootstrap Δspikes/min %s Δp99 %s (blocs circulaires L=%d, graine fixe %d)"
               % (ci.get("spikes_per_min") or NA, ci.get("p99_ms") or NA, BLOCK, SEED))
    return out


def analyze_full(session, spec_arg=None, bootstrap=2000):
    res = analyze(session, spec_arg, bootstrap)
    res["arms"] = {"off": arm_agg(res["phases"], "off"), "on": arm_agg(res["phases"], "on")}
    res["paired"] = paired_deltas(res["phases"])
    res["bootstrap"] = comparable(res, bootstrap)
    res["lines"] = build_lines(res)
    return res


def public(res):
    arms = {}
    for k, a in res["arms"].items():
        arms[k] = {kk: vv for kk, vv in a.items() if not kk.startswith("_")}
    phs = []
    for p in res["phases"]:
        q = {kk: vv for kk, vv in p.items() if kk not in ("gaps", "waits_ms")}
        q["stats"] = p["stats"]
        phs.append(q)
    return {"session": res["session"], "phases_raw": res["phases_raw"],
            "anchor_wall": res["anchor_wall"], "scan_lost": res["scan_lost"],
            "frames_bin": res["frames_bin"], "live_events": res["live_events"],
            "useful_events": res["useful_events"], "phases": phs,
            "arms": arms, "paired": res["paired"], "bootstrap": res["bootstrap"],
            "issues": res["issues"], "lines": res["lines"],
            "table": table_lines(res), "proof": proof_lines(res)}


def main(argv=None):
    ap = argparse.ArgumentParser(description="Verdict on/off d'une session live Xbox en phases.")
    ap.add_argument("session", help="dossier de session vivante (phase-*/)")
    ap.add_argument("--short", action="store_true", help="imprimer seulement les 3 lignes")
    ap.add_argument("--json", action="store_true", help="sortie JSON")
    ap.add_argument("--bootstrap", type=int, default=2000, help="itérations bootstrap (défaut 2000)")
    ap.add_argument("--phases", default=None, help="off:60,on:60,off:60,on:60 (prioritaire sur live-phases.txt/segments.json)")
    args = ap.parse_args(argv)
    try:
        res = analyze_full(args.session, args.phases, max(0, args.bootstrap))
    except Exception as exc:
        res = {"session": os.path.basename(os.path.abspath(args.session)) if args.session else "?",
               "phases_raw": "", "anchor_wall": None, "scan_lost": 0, "frames_bin": False,
               "live_events": [], "useful_events": [], "phases": [],
               "arms": {"off": {"mode": "off", "spikes_per_min": None, "p99_ms": None},
                        "on": {"mode": "on", "spikes_per_min": None, "p99_ms": None}},
               "paired": [], "bootstrap": {},
               "issues": ["erreur interne: %s" % exc],
               "lines": ["spikes/min on vs off : n/a vs n/a", "p99 on vs off : n/a",
                         "conclusion : indéterminée (erreur interne: %s)" % exc]}
    if args.json:
        try:
            payload = public(res)
        except Exception:
            payload = {"session": res.get("session"), "lines": res.get("lines", []),
                       "issues": res.get("issues", [])}
        print(json.dumps(payload, indent=2, ensure_ascii=False))
        return 0
    for line in res["lines"]:
        print(line)
    invalid = [p for p in res.get("phases", []) if not p.get("valid", True)]
    if invalid:
        for p in invalid:
            print("  INVALIDE %s : %s" % (p["name"], "; ".join(p.get("invalid_reasons") or [])))
    if not args.short:
        print("")
        print("\n".join(table_lines(res)))
        print("")
        print("\n".join(proof_lines(res)))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print("spikes/min on vs off : n/a vs n/a")
        print("p99 on vs off : n/a")
        print("conclusion : indéterminée (%s)" % exc)
        sys.exit(0)
