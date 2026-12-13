#!/usr/bin/env python3
"""Contrôle de fenêtre AVANT conclusion — `valide` seulement si exploitable.

Usage :
  xbox-window-check.py SESSION [--fix-suggest] [--json] [--tol-s 0.5]
                               [--arms-pct 10] [--min-n 300] [--min-late 100]
      SESSION [--fix-suggest] [--json] …   (manche unique)

Une session ABBA (A1/B1/B2/A2) ou AB (A/B) contient des manches
(A1/B1/B2/A2 ou A/B), chacune avec `frames.bin` GFRM1 (+GVBS1 apparié)
et `ps3base.log`. Sans frames.bin : repli `game clear` (Δdraws/ΔN par
intervalle, daté en fin d'intervalle) — comptages étiquetés, jamais
mélangés aux comptages frames.bin.

Fenêtre demandée du protocole : `[t_inj+5,20 ; t_inj+25,20]` (20 s,
`ly-@0.20:25`, t_inj = horodatage de la dernière injection `ly-`).
Couverte si la dernière image arrive à ≤ tolérance (--tol-s, déf. 0,5 s)
de la fin demandée ; les données présentes au-delà comptent pour la
couverture mais jamais pour le périmètre des métriques.

Par manche (`manche / span / n / n_tardif / OK|KO`) :
  (a) fenêtre demandée couverte (t_last ≥ t_inj+25,20 − tolérance) ;
  (b) n ≥ 300 images dans la fenêtre demandée (--min-n) ;
  (c) n_tardif ≥ 100 images dans la moitié tardive (--min-late) =
      seconde moitié de la fenêtre demandée (rel ≥ 10 s sur [t_inj+5,20 ;
      t_inj+25,20] — CHARGE-WINDOW-FIX.md, même définition que
      `charge_post_check`/`xbox-regime-check.py` ; l'ancien rel ≥15 s ne
      laissait que ~5 s / 66–98 images sur mirror-lite-0452).
  span = dernier−premier timestamp dans la fenêtre (s) ; si la sonde
  s'arrête tôt, span < 20 s le signale.
(d) les deux bras ont des fenêtres comparables : spans moyens et n
  moyens par bras à ≤10 % (--arms-pct, sens écart = |B−A|/A×100, A de
  référence ; n/a si un bras n'a aucune manche exploitable).

Verdict de session : `fenêtre exploitable` seulement si (a)(b)(c)
tiennent pour CHAQUE manche présente et (d) tient ; sinon
`fenêtre non exploitable` avec la raison par manche / par bras.
Codes retour : 0 exploitable, 1 non exploitable, 2 usage/IO.

`--fix-suggest` : fenêtre maximale exploitable compte tenu des données
présentes — `[t_inj+5,20 ; t_last]` limitée par la manche la plus courte
du bras (rel_min), avec ses n/n_tardif recalculés ; plus la fenêtre
commune aux bras si les bras divergent. Si la manche la plus courte ne
peut pas porter les minima, la fenêtre tronquée qui les porte quand
même (demi-fenêtre tardive ≥ la moitié de la fenêtre proposée) est
signalée, sans jamais inventer d'image.

Copies durable + `xbox-proof/scripts/`. Stdlib uniquement. Lecture seule,
aucun run, aucune console. Jamais de traceback.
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
WIN_LO_S = 5.20     # protocole : fenêtre ouverte à t_inj+5,20
WIN_HI_S = 25.20    # protocole : fenêtre fermée à t_inj+25,20 (20 s)
REQ_SPAN_S = WIN_HI_S - WIN_LO_S
LATE_REL_S = 10.0   # moitié tardive : 2ᵉ moitié de la fenêtre 20 s (CHARGE-WINDOW-FIX)
DEF_TOL_S = 0.5
DEF_ARMS_PCT = 10.0
DEF_MIN_N = 300
DEF_MIN_LATE = 100

GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")   # t, gap, draw, …, draws@13 (80 o)
GVBS_REC = struct.Struct("<4q3q2Q2I")
REC_SIZE = 80
LOG_CANDIDATES = ("ps3base.log", "ps3base-session.log", "nav.log")
LEG_ORDER = ("A1", "B1", "B2", "A2", "A", "B")
ARM_OF = {"A1": "A", "A2": "A", "A": "A", "B1": "B", "B2": "B", "B": "B"}

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_LY = re.compile(
    r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_CLEAR = re.compile(r"game clear #(\d+).*\(draws\s+(\d+)\)")


def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


# ------------------------------------------------------------ sources

def parse_frames_bin(path):
    """(temps triés, apparié GVBS1, notes) ou (None, False, notes)."""
    notes = []
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except Exception as exc:
        return None, False, ["frames.bin illisible (%s)" % exc]
    if len(data) < 8 or data[:8] != GFRM_MAGIC:
        return None, False, ["frames.bin sans en-tête GFRM1 (lu %r)" % data[:8]]
    body = data[8:]
    nblocks = len(body) // REC_SIZE
    if len(body) % REC_SIZE:
        notes.append("queue partielle de %d o ignorée (lecture en cours ?)"
                     % (len(body) % REC_SIZE))
    if nblocks < 1:
        return [], False, notes + ["frames.bin tronqué (0 enregistrement)"]
    blocks = [body[i * REC_SIZE:(i + 1) * REC_SIZE] for i in range(nblocks)]
    paired = False
    if nblocks >= 2:
        ok, seqs = True, []
        for i in range(0, nblocks - 1, 2):
            v = GVBS_REC.unpack(blocks[i + 1])
            if v[0] <= 0 or (v[3] != -1 and v[3] < v[0]) or v[7] > 10000:
                ok = False
                break
            seqs.append(v[8])
        if ok and seqs and all(seqs[i] <= seqs[i + 1]
                              for i in range(len(seqs) - 1)):
            paired = True
    notes.append("frames.bin GFRM1%s" % ("+GVBS1" if paired else ""))
    ts, bad = [], 0
    for blk in (blocks[0::2] if paired else blocks):
        t = float(GFRM_REC.unpack(blk)[0])
        if not math.isfinite(t) or t < 0:
            bad += 1
            continue
        ts.append(t)
    if bad:
        notes.append("%d enregistrement(s) non fini(s) exclus" % bad)
    ts.sort()
    return ts, paired, notes


def scan_log(path):
    """(origines ly-, intervalles `game clear`) d'un log ; ([], []) si absent."""
    lys, clears = [], []
    if not path or not os.path.isfile(path):
        return lys, clears
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except Exception:
        return lys, clears
    with fh:
        for line in fh:
            m = RE_TS.match(line)
            if not m:
                continue
            t = float(m.group(1))
            ml = RE_LY.search(line)
            if ml:
                lys.append((t, float(ml.group(1)), float(ml.group(2))))
                continue
            mc = RE_CLEAR.search(line)
            if mc:
                clears.append((t, int(mc.group(1)), int(mc.group(2))))
    return lys, clears


def clear_times(clears):
    """Temps des intervalles Δdraws/ΔN>0 (fin d'intervalle), triés."""
    clears = sorted(clears)
    return [t1 for (t0, n0, d0), (t1, n1, d1) in zip(clears, clears[1:])
            if n1 > n0 and d1 >= d0]


def leg_times(legdir):
    """(times, source, notes, lys) : frames.bin sinon repli `game clear`."""
    notes = []
    bin_path = os.path.join(legdir, "frames.bin")
    lys, clears = [], []
    for name in LOG_CANDIDATES:
        l2, c2 = scan_log(os.path.join(legdir, name))
        lys.extend(l2)
        clears.extend(c2)
    ts, source = None, None
    if os.path.isfile(bin_path):
        ts, _paired, bnotes = parse_frames_bin(bin_path)
        notes.extend(bnotes)
        if ts:
            source = "frames.bin"
    if not ts:
        ct = clear_times(clears)
        if ct:
            ts, source = ct, "log (game clear)"
            notes.append("source log : Δdraws/ΔN par intervalle "
                         "(comptages étiquetés, comparables entre manches "
                         "de même source seulement)")
    if not ts:
        return None, None, notes, lys
    return ts, source, notes, lys


# ------------------------------------------------------------ calcul

def counts_in(ts, lo, hi, late_rel=LATE_REL_S):
    """(n, n_tardif, span) dans [lo, hi], tardif = t ≥ lo+late_rel."""
    win = [t for t in ts if lo <= t <= hi]
    n = len(win)
    late = sum(1 for t in win if t >= lo + late_rel)
    span = (win[-1] - win[0]) if n >= 2 else 0.0
    return n, late, span


def analyse_leg(session_dir, leg, opts):
    legdir = os.path.join(session_dir, leg)
    arm = ARM_OF[leg]
    row = {"leg": leg, "arm": arm, "present": os.path.isdir(legdir),
           "source": None, "t_inj": None, "t_last": None, "t_last_rel": None,
           "req_lo": None, "req_hi": None, "req_span_s": REQ_SPAN_S,
           "span_s": None, "n": None, "n_tardif": None,
           "covered": None, "ok": False, "reasons": [], "notes": []}
    if not row["present"]:
        row["reasons"].append("manche absente")
        return row
    ts, source, notes, lys = leg_times(legdir)
    row["source"] = source
    row["notes"] = list(notes)
    if not lys:
        row["reasons"].append("aucune injection ly- (t_inj indéterminé)")
        return row
    if not ts:
        row["reasons"].append("aucune donnée (frames.bin absent/tronqué "
                              "et log sans `game clear`)")
        return row
    lys_sorted = sorted(lys)
    t_inj = lys_sorted[-1][0]
    lo, hi = t_inj + WIN_LO_S, t_inj + WIN_HI_S
    row["t_inj"] = round(t_inj, 3)
    row["req_lo"] = round(lo, 3)
    row["req_hi"] = round(hi, 3)
    row["t_last"] = round(ts[-1], 3)
    row["t_last_rel"] = round(ts[-1] - lo, 3)
    n, late, span = counts_in(ts, lo, hi)
    row["n"], row["n_tardif"] = n, late
    row["span_s"] = round(span, 3)
    covered = ts[-1] >= hi - opts["tol_s"] \
        if REQ_SPAN_S <= 25.0 else ts[-1] >= hi - opts["tol_s"] * 2.5
    row["covered"] = bool(covered)
    if not covered:
        row["reasons"].append(
            "fenêtre demandée non couverte : t_last rel %.2f s < %.2f s "
            "(−%.2f s, sonde arrêtée avant t_inj+25,20 ?)"
            % (ts[-1] - lo, REQ_SPAN_S, hi - ts[-1]))
    if n < opts["min_n"]:
        row["reasons"].append("n=%d < %d images dans la fenêtre"
                              % (n, opts["min_n"]))
    if late < opts["min_late"]:
        row["reasons"].append("n_tardif=%d < %d images en moitié tardive "
                              "(2ᵉ moitié, rel ≥%g s)" % (late, opts["min_late"],
                                                         LATE_REL_S))
    row["ok"] = covered and n >= opts["min_n"] and late >= opts["min_late"]
    row["late_rel_s"] = LATE_REL_S
    return row


def arm_mean(rows, key):
    vals = [r[key] for r in rows if r.get(key) is not None]
    return (sum(vals) / len(vals)) if vals else None


def pct_delta(a, b):
    """|b−a|/a×100 (% ; a = bras A de référence)."""
    if a is None or b is None or a == 0:
        return None
    return abs(b - a) / abs(a) * 100.0


def suggest_fix(rows, opts):
    """Fenêtre maximale exploitable : [t_inj+5,20 ; t_inj+5,20+rel_min].

    rel_min = t_last_rel de la manche la plus courte (par bras, puis
    commune aux bras si les bras divergent). Troncature à l'**intérieur**
    de la fenêtre demandée quand la manche la plus courte ne porte pas
    les minima : on garde la fenêtre atteignable la plus large dont la
    moitié tardive (seconde moitié de la fenêtre proposée) porte encore
    ≥ min-late — jamais d'image inventée, jamais de borne au-delà de
    t_last. Retourne (texte, détail) ou (None, None)."""
    usable = [r for r in rows if r.get("t_last_rel") is not None
              and r.get("n") is not None]
    if not usable:
        return None, None
    by_arm = {}
    for arm in ("A", "B"):
        sub = [r for r in usable if r["arm"] == arm]
        if sub:
            shortest = min(sub, key=lambda r: r["t_last_rel"])
            by_arm[arm] = shortest
    detail = {"mode": None, "rel_s": None, "win_lo_rel_s": WIN_LO_S,
              "win_hi_rel_s": None, "par_bras": {}, "commune": None,
              "legs": {}}
    lines = []

    def window_for(sub, label):
        """(rel_hi_atteignable, détail) pour un sous-ensemble de manches.

        Borne = manche la plus courte, plafonnée à la fin demandée
        (rel 20 s) : au-delà, la fenêtre demandée est déjà couverte —
        proposer plus long changerait de protocole."""
        shortest = min(sub, key=lambda r: r["t_last_rel"])
        rel_min = min(shortest["t_last_rel"], REQ_SPAN_S)
        legs = {}
        for r in sub:
            legs[r["leg"]] = {"t_last_rel": r["t_last_rel"]}
        return rel_min, shortest, legs

    def eval_window(rel_hi, sub):
        """n / n_tardif (moitié tardive = seconde moitié) à borne rel_hi."""
        half = rel_hi / 2.0
        out = {}
        ok = True
        for r in sub:
            t_inj = r["t_inj"]
            if t_inj is None:
                ok = False
                out[r["leg"]] = {"n": None, "n_tardif": None}
                continue
            lo = t_inj + WIN_LO_S
            hi = lo + rel_hi
            ts = r.get("_ts")
            if ts is None:
                # recompter depuis les temps chargés (conservés en mémoire)
                ts = r.get("_times") or []
            n, late, _span = counts_in(ts, lo, hi, late_rel=half)
            out[r["leg"]] = {"n": n, "n_tardif": late}
            if n < opts["min_n"] or late < opts["min_late"]:
                ok = False
        return out, ok

    # Recharge les temps (déjà lus par analyse_leg via cache ci-dessous).
    for r in rows:
        r["_times"] = r.pop("_cache_ts", None) or []

    # Fenêtre par bras : borne = manche la plus courte du bras.
    for arm in ("A", "B"):
        sub = [r for r in usable if r["arm"] == arm]
        if not sub:
            continue
        rel_min, shortest, _legs = window_for(sub, arm)
        counts, ok = eval_window(rel_min, sub)
        cand = {"rel_s": rel_min, "borne_par": shortest["leg"],
                "ok": ok, "legs": counts}
        detail["par_bras"][arm] = cand
        if ok:
            lines.append(
                "bras %s : [t_inj+5,20 ; t_inj+5,20+%.2f] "
                "(t_last de %s) — n/n_tardif ≥ minima (%d/%d) pour "
                "toutes ses manches"
                % (arm, rel_min, shortest["leg"],
                   opts["min_n"], opts["min_late"]))
        else:
            # La manche la plus courte ne porte pas les minima à sa borne :
            # on cherche la plus grande borne ≤ rel_min dont la moitié
            # tardive porte encore ≥ min-late (et n ≥ min-n).
            best = None
            for k in range(200, 0, -1):
                rel_try = rel_min * k / 200.0
                if rel_try < 1.0:
                    break
                c2, ok2 = eval_window(rel_try, sub)
                if ok2:
                    best = (rel_try, c2)
                    break
            if best is not None:
                cand["rel_suggestion"] = round(best[0], 2)
                cand["legs_suggestion"] = best[1]
                lines.append(
                    "bras %s : borne atteignable %.2f s (t_last de %s) "
                    "insuffisante pour les minima ; fenêtre tronquée "
                    "proposée [t_inj+5,20 ; t_inj+5,20+%.2f] "
                    "(moitié tardive ≥%.2f s) — minima tenus, à confirmer"
                    % (arm, rel_min, shortest["leg"], best[0], best[0] / 2.0))
            else:
                lines.append(
                    "bras %s : aucune fenêtre exploitable dans les données "
                    "présentes (manche %s : t_last rel %.2f s, n/n_tardif "
                    "insuffisants même tronquée) — relancer la manche"
                    % (arm, shortest["leg"], rel_min))

    # Fenêtre commune aux bras (comparaison A/B à fenêtre relative égale).
    all_sub = usable
    rel_all, shortest_all, _l = window_for(all_sub, "tous")
    counts_all, ok_all = eval_window(rel_all, all_sub)
    detail["commune"] = {"rel_s": rel_all, "borne_par": shortest_all["leg"],
                         "ok": ok_all, "legs": counts_all}
    if ok_all:
        detail["mode"] = "commune"
        lines.append(
            "commun A/B : [t_inj+5,20 ; t_inj+5,20+%.2f] "
            "(t_last de %s, manche la plus courte des deux bras) — "
            "comparaison à fenêtre relative égale, minima tenus"
            % (rel_all, shortest_all["leg"]))
    elif len(by_arm) == 2:
        detail["mode"] = "par_bras_seulement"
        lines.append(
            "commun A/B : [%s] — manche %s (rel %.2f s) trop courte pour "
            "les minima à fenêtre commune ; comparaison par bras seulement "
            "possible (fenêtres non comparables entre bras)"
            % (", ".join("%s n=%s/n_tardif=%s" % (k, v["n"], v["n_tardif"])
                         for k, v in sorted(counts_all.items())),
               shortest_all["leg"], rel_all))
    text = "\n".join("  " + ln for ln in lines) if lines else None
    for r in rows:
        r.pop("_times", None)
    return text, detail


def analyse_session(session_dir, opts):
    legs_present = [leg for leg in LEG_ORDER
                    if os.path.isdir(os.path.join(session_dir, leg))]
    rows = []
    for leg in legs_present:
        ts, source, notes, lys = leg_times(os.path.join(session_dir, leg))
        row = analyse_leg(session_dir, leg, opts)
        # Conserve les temps pour --fix-suggest (recomptage exact).
        row["_cache_ts"] = ts or []
        rows.append(row)
    for r in rows:
        r.pop("_cache_ts", None)
    # Relecture pour fix-suggest : on relit les temps à la demande.
    arms = {}
    for arm in ("A", "B"):
        sub = [r for r in rows if r["arm"] == arm]
        arms[arm] = {"legs": [r["leg"] for r in sub],
                     "span_moyen": arm_mean(sub, "span_s"),
                     "n_moyen": arm_mean(sub, "n"),
                     "n_tardif_moyen": arm_mean(sub, "n_tardif"),
                     "toutes_ok": all(r["ok"] for r in sub) if sub else False}
    d_span = pct_delta(arms["A"]["span_moyen"], arms["B"]["span_moyen"])
    d_n = pct_delta(arms["A"]["n_moyen"], arms["B"]["n_moyen"])
    arms_cmp = (d_span is not None and d_n is not None
                and d_span <= opts["arms_pct"] and d_n <= opts["arms_pct"])
    reasons = []
    for r in rows:
        if not r["ok"]:
            reasons.append("%s KO (%s)" % (r["leg"], "; ".join(r["reasons"])))
    if not rows:
        reasons.append("aucune manche (A1/B1/B2/A2 ou A/B) trouvée sous %s"
                       % session_dir)
    elif arms["A"]["legs"] and arms["B"]["legs"]:
        if not arms_cmp:
            reasons.append(
                "bras non comparables : Δspan %.2f %% / Δn %.2f %% "
                "(seuil ≤%.0f %%) — A span=%s/n=%s, B span=%s/n=%s"
                % (d_span if d_span is not None else float("nan"),
                   d_n if d_n is not None else float("nan"),
                   opts["arms_pct"],
                   fmt(arms["A"]["span_moyen"]), fmt(arms["A"]["n_moyen"]),
                   fmt(arms["B"]["span_moyen"]), fmt(arms["B"]["n_moyen"])))
    elif len(rows) == 1:
        # manche unique : (d) sans objet, signalé mais non bloquant.
        pass
    else:
        reasons.append("un seul bras présent "
                       "(A=%s, B=%s) — (d) incalculable"
                       % (arms["A"]["legs"], arms["B"]["legs"]))
    exploitable = (bool(rows) and all(r["ok"] for r in rows) and arms_cmp) \
        if len({r["arm"] for r in rows}) == 2 else \
        (bool(rows) and all(r["ok"] for r in rows))
    if len(rows) == 1:
        exploitable = rows[0]["ok"]
    verdict = "fenêtre exploitable" if exploitable else \
        "fenêtre non exploitable"
    return {"session": os.path.basename(os.path.normpath(
                os.path.abspath(session_dir))),
            "opts": opts, "legs": rows, "arms": arms,
            "delta_span_pct": (round(d_span, 3) if d_span is not None else None),
            "delta_n_pct": (round(d_n, 3) if d_n is not None else None),
            "arms_comparable": bool(arms_cmp), "exploitable": bool(exploitable),
            "verdict": verdict, "reasons": reasons}


def render_text(res, fix_text):
    out = ["session       : %s" % res["session"],
           "fenêtre       : [t_inj+5,20 ; t_inj+25,20] (20 s demandées, "
           "tolérance couverture %.2f s)" % res["opts"]["tol_s"],
           "critères      : (a) couverte (b) n ≥ %d (c) n_tardif ≥ %d "
           "(2ᵉ moitié, rel ≥%g s) (d) bras ≤%.0f %%"
           % (res["opts"]["min_n"], res["opts"]["min_late"], LATE_REL_S,
              res["opts"]["arms_pct"]),
           ""]
    out.append("%-8s %8s %6s %9s  %s" % ("manche", "span", "n", "n_tardif",
                                         "OK|KO"))
    for r in res["legs"]:
        src = ("*" if (r.get("source") or "").startswith("log") else "")
        out.append("%-8s %8s %6s %9s  %s"
                   % (r["leg"], fmt(r["span_s"]),
                      (str(r["n"]) if r["n"] is not None else NA),
                      (str(r["n_tardif"]) if r["n_tardif"] is not None else NA),
                      ("OK" if r["ok"] else "KO") + src))
        if not r["ok"]:
            for why in r["reasons"]:
                out.append("         ↳ %s" % why)
    out.append("")
    a, b = res["arms"].get("A"), res["arms"].get("B")
    if a and a["legs"] and b and b["legs"]:
        out.append("bras A (%s) : span moy %s s, n moy %s, n_tardif moy %s"
                   % (",".join(a["legs"]), fmt(a["span_moyen"]),
                      fmt(a["n_moyen"], 0), fmt(a["n_tardif_moyen"], 0)))
        out.append("bras B (%s) : span moy %s s, n moy %s, n_tardif moy %s"
                   % (",".join(b["legs"]), fmt(b["span_moyen"]),
                      fmt(b["n_moyen"], 0), fmt(b["n_tardif_moyen"], 0)))
        out.append("(d) Δspan %s %% / Δn %s %% (seuil ≤%.0f %%) : %s"
                   % (fmt(res["delta_span_pct"]), fmt(res["delta_n_pct"]),
                      res["opts"]["arms_pct"],
                      "comparables" if res["arms_comparable"]
                      else "NON comparables"))
    out.append("verdict       : %s" % res["verdict"])
    if any((r.get("source") or "").startswith("log") for r in res["legs"]):
        out.append("note          : * source log (`game clear`, Δdraws/ΔN) — "
                   "comptages étiquetés, jamais mélangés à frames.bin")
    for why in res["reasons"]:
        out.append("  - %s" % why)
    if fix_text:
        out.append("")
        out.append("--fix-suggest (fenêtre maximale exploitable) :")
        out.append(fix_text)
    return "\n".join(out)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Contrôle de fenêtre avant conclusion : couverture, "
                    "n ≥300, n_tardif ≥100, bras comparables "
                    "(lecture seule, aucun run).")
    ap.add_argument("path", help="session (A1/B1/B2/A2 ou A/B) ou manche unique")
    ap.add_argument("--fix-suggest", action="store_true",
                    help="proposer la fenêtre maximale exploitable "
                         "([t_inj+5,20 ; t_last]) compte tenu des données")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--tol-s", type=float, default=DEF_TOL_S,
                    help="tolérance de couverture (s, défaut %.2f)" % DEF_TOL_S)
    ap.add_argument("--arms-pct", type=float, default=DEF_ARMS_PCT,
                    help="écart maximal entre bras (pourcent, défaut %.0f)"
                         % DEF_ARMS_PCT)
    ap.add_argument("--min-n", type=int, default=DEF_MIN_N,
                    help="images min. par manche (défaut %d)" % DEF_MIN_N)
    ap.add_argument("--min-late", type=int, default=DEF_MIN_LATE,
                    help="images min. en moitié tardive (défaut %d)"
                         % DEF_MIN_LATE)
    args = ap.parse_args(argv)
    opts = {"tol_s": args.tol_s, "arms_pct": args.arms_pct,
            "min_n": args.min_n, "min_late": args.min_late}
    if args.tol_s < 0 or args.arms_pct < 0 or args.min_n < 0 \
            or args.min_late < 0:
        print("erreur : seuils négatifs refusés", file=sys.stderr)
        return 2
    path = args.path
    # Manche unique (répertoire avec frames.bin/log, sans sous-manches) :
    # on la traite comme une session à une manche via un faux parent.
    if os.path.isfile(path) or (os.path.isdir(path) and not any(
            os.path.isdir(os.path.join(path, leg)) for leg in LEG_ORDER)
            and (os.path.isfile(os.path.join(path, "frames.bin"))
                 or any(os.path.isfile(os.path.join(path, n))
                        for n in LOG_CANDIDATES))):
        # Répertoire de manche : session = son parent, manche = son nom si
        # reconnu (A/B/A1…) sinon on analyse le répertoire directement.
        base = os.path.basename(os.path.normpath(os.path.abspath(path)))
        parent = os.path.dirname(os.path.normpath(os.path.abspath(path)))
        if base in LEG_ORDER and os.path.isdir(parent):
            res = analyse_session(parent, opts)
            # restreindre à cette manche pour le verdict (a)(b)(c)
            res["legs"] = [r for r in res["legs"] if r["leg"] == base]
            arms_sub = {}
            for arm in ("A", "B"):
                sub = [r for r in res["legs"] if r["arm"] == arm]
                arms_sub[arm] = {"legs": [r["leg"] for r in sub],
                                 "span_moyen": arm_mean(sub, "span_s"),
                                 "n_moyen": arm_mean(sub, "n"),
                                 "n_tardif_moyen": arm_mean(sub, "n_tardif"),
                                 "toutes_ok": all(r["ok"] for r in sub)
                                 if sub else False}
            res["arms"] = arms_sub
            res["exploitable"] = bool(res["legs"]) and \
                res["legs"][0]["ok"]
            res["verdict"] = ("fenêtre exploitable" if res["exploitable"]
                              else "fenêtre non exploitable")
            res["arms_comparable"] = False
            res["delta_span_pct"] = res["delta_n_pct"] = None
            res["session"] = "%s/%s" % (os.path.basename(parent), base)
            res["reasons"] = (["%s KO (%s)" % (base, "; ".join(
                res["legs"][0]["reasons"]))] if res["legs"]
                and not res["legs"][0]["ok"] else [])
        elif os.path.isdir(path):
            # Manche hors nommage A/B : analyse directe, (d) sans objet.
            row = analyse_leg(os.path.dirname(os.path.normpath(
                os.path.abspath(path))), base, opts) \
                if os.path.isdir(os.path.join(
                    os.path.dirname(os.path.normpath(os.path.abspath(path))),
                    base)) else None
            if row is None:
                print("erreur : manche illisible : %s" % path,
                      file=sys.stderr)
                return 2
            res = {"session": base, "opts": opts, "legs": [row],
                   "arms": {"A": {"legs": [], "span_moyen": None,
                                  "n_moyen": None, "n_tardif_moyen": None,
                                  "toutes_ok": False},
                            "B": {"legs": [], "span_moyen": None,
                                  "n_moyen": None, "n_tardif_moyen": None,
                                  "toutes_ok": False}},
                   "delta_span_pct": None, "delta_n_pct": None,
                   "arms_comparable": False,
                   "exploitable": bool(row["ok"]),
                   "verdict": ("fenêtre exploitable" if row["ok"]
                               else "fenêtre non exploitable"),
                   "reasons": (["%s KO (%s)" % (base, "; ".join(row["reasons"]))]
                               if not row["ok"] else [])}
        else:
            print("erreur : chemin illisible : %s" % path, file=sys.stderr)
            return 2
    elif os.path.isdir(path):
        res = analyse_session(path, opts)
    else:
        print("erreur : session introuvable : %s" % path, file=sys.stderr)
        return 2

    fix_text, fix_detail = (None, None)
    if args.fix_suggest:
        # Recharge les temps pour le recomptage (analyse_leg ne les expose pas).
        for r in res["legs"]:
            legdir = os.path.join(path, r["leg"]) \
                if os.path.isdir(os.path.join(path, r["leg"])) \
                else os.path.join(os.path.dirname(
                    os.path.normpath(os.path.abspath(path))), r["leg"])
            if not os.path.isdir(legdir):
                legdir = path
            ts, _src, _notes, _lys = leg_times(legdir)
            r["_cache_ts"] = ts or []
        fix_text, fix_detail = suggest_fix(res["legs"], opts)
        for r in res["legs"]:
            r.pop("_cache_ts", None)

    if args.json:
        out = dict(res)
        if fix_detail is not None:
            out["fix_suggest"] = fix_detail
        # Retire tout état interne.
        for r in out.get("legs", []):
            r.pop("_cache_ts", None)
            r.pop("_ts", None)
            r.pop("_times", None)
        print(json.dumps(out, ensure_ascii=False, indent=2, default=str))
    else:
        print(render_text(res, fix_text))
    return 0 if res["exploitable"] else 1


if __name__ == "__main__":
    try:
        sys.exit(main())
    except BrokenPipeError:
        sys.exit(1)
    except Exception as exc:  # jamais de traceback
        print("n/a (%s)" % exc, file=sys.stderr)
        sys.exit(2)
