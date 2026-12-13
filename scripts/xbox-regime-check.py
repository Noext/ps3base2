#!/usr/bin/env python3
"""Régime de charge d'une manche — `draws/image` tardif.

REGIMES.md (0bde05a6) : même DLL, deux trajectoires tardives —
BAS ≈999 draws/image (976–1019 observés) contre HAUT ≈1154
(1150–1158) sur fenêtres longues (marche 60 s), discriminant net
≥20 s, bascule progressive dès 15–25 s. Fenêtre courante ly-@0.20:25 :
[t_inj+5,20 ; t_inj+25,20] = 20 s (DETERMINISTIC-WINDOW). Une route
plus lourde fausse la manche d'avance : ce outil classe la charge
mesurée et rend un verdict d'usage.

Usage :
  xbox-regime-check.py MANCHE [--expected BAS|HAUT] [--json]
  xbox-regime-check.py MANCHE --pre [--expected BAS|HAUT] [`--json`]

MANCHE : répertoire de manche (frames.bin + log), un `frames.bin`
GFRM1, ou un log ps3base. Fenêtre marche `ly-` = [t_inj+5,20 ;
t_inj+25,20] (dernière injection ly-, conformément au protocole ;
l'ancien ancrage t_ly+at+5,0..t_ly+at+for donnait la même borne pour
at=0,20/for=25 mais un `rel` décalé de 0,2 s), tronquée à la fin
réelle de la sonde si `frames.bin` s'arrête avant ; sans ly-, span
observé, signalé. Source log de repli : lignes
`game clear #N … (draws D)` (compteur cumulé → ΔD/ΔN par intervalle).

Métrique : moyenne des draws/image (draws>0) sur le tardif relatif
à la fenêtre demandée — 2ᵉ moitié (rel ≥ span/2 : ≥10 s sur 20 s ;
fenêtre longue >25 s : ≥20 s historique), même définition que
`charge_post_check` (CHARGE-WINDOW-FIX.md). L'ancien ≥15 s sur 20 s
ne laissait que ~5 s / 66–98 images tardives (<300 exigées) —
ajustement impossible systématique (mirror-lite-0452). Seuil images
tardives : n ≥100 (fenêtre entière ≥300 au verdict équité) ; n <100
signalé (`n_late_suffisant=false`), métrique toujours affichée.
Jamais d'image inventée : si la 2ᵉ moitié est vide ou que la fenêtre
couverte fait < moitié, métrique n/a (code 2). Tranches de 5 s
affichées (0–5, 5–10, …). Classes :
  BAS   ≈999  ±5 %  [949,0 ; 1048,9]
  HAUT  ≈1154 ±5 %  [1096,3 ; 1211,7]
  AUTRE sinon (zone intermédiaire 1049–1096 incluse ; sur fenêtre
  20 s la métrique mi-fenêtre vaut typiquement 880–985 — classe
  informative seulement, l'ajustabilité vit dans [850, 1200], cf.
  charge_post_check).

Verdict d'usage (référence --expected, défaut BAS = route ly- standard) :
  charge conforme                        — classe == bande attendue
  charge atypique — verdict non comparable — classe ≠ attendue ou AUTRE,
                                           écart en % vs centre attendu.
Codes retour : 0 conforme, 1 atypique, 2 inexploitable.

Mode --pre (pendant la session) : lecture tolérante du log/bin
partiel (queue tronquée ignorée). Si la couverture < moitié de la
fenêtre demandée, la moyenne disponible est provisoire : ALERTE dès
qu'elle sort de la bande attendue (±5 %), avec la dernière tranche
de 5 s complète en tête.
Stdlib uniquement. Lecture seule, aucun run.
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
GFRM_MAGIC = b"GFRM1\x00\x00\x00"
GFRM_REC = struct.Struct("<d12f6I")   # t, gap, draw, …, draws@13 (80 o)
GVBS_REC = struct.Struct("<4q3q2Q2I")
REC_SIZE = 80
LOG_CANDIDATES = ("ps3base.log", "nav.log", "ps3base-session.log")

CENTRES = {"BAS": 999.0, "HAUT": 1154.0}
TOL = 0.05
LATE_S = 20.0       # tardif historique sur fenêtre longue (>25 s)
LATE_WIN_S = 10.0   # tardif sur fenêtre 20 s (2ᵉ moitié, CHARGE-WINDOW-FIX)
N_LATE_MIN = 100    # images tardives min. (fenêtre entière ≥300 au verdict)
WIN_LO_S = 5.20     # protocole : fenêtre ouverte à t_inj+5,20
WIN_HI_S = 25.20    # protocole : fenêtre fermée à t_inj+25,20 (20 s)
SLICE_S = 5.0

RE_TS = re.compile(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[")
RE_LY = re.compile(
    r"vpad file:\s*ly-\s*at\s+([0-9]+(?:\.[0-9]+)?)s\s*for\s+([0-9]+(?:\.[0-9]+)?)s")
RE_CLEAR = re.compile(r"game clear #(\d+).*\(draws\s+(\d+)\)")


def fmt(v, nd=1):
    return NA if v is None else ("%.*f" % (nd, float(v)))


# ------------------------------------------------------------ sources

def parse_frames_bin(path):
    """GFRM1 (+GVBS1 apparié) → records {t, draws}. Queue partielle ignorée."""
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
        notes.append("queue partielle de %d o ignorée (lecture en cours ?)"
                     % (len(body) % REC_SIZE))
    if nblocks < 1:
        return [], notes + ["frames.bin tronqué (%d enregistrement(s))" % nblocks]
    blocks = [body[i * REC_SIZE:(i + 1) * REC_SIZE] for i in range(nblocks)]
    paired = False
    if nblocks >= 2:
        ok, cand = True, []
        for i in range(0, nblocks - 1, 2):
            v = GVBS_REC.unpack(blocks[i + 1])
            if v[0] <= 0 or (v[3] != -1 and v[3] < v[0]) or v[7] > 10000:
                ok = False
                break
            cand.append(v[8])
        if ok and cand and all(cand[i] <= cand[i + 1] for i in range(len(cand) - 1)):
            paired = True
    notes.append("frames.bin GFRM1%s" % ("+GVBS1" if paired else ""))
    recs, bad = [], 0
    for blk in (blocks[0::2] if paired else blocks):
        row = GFRM_REC.unpack(blk)
        t, draws = float(row[0]), int(row[13])
        if not math.isfinite(t) or t < 0:
            bad += 1
            continue
        recs.append({"t": t, "draws": draws})
    if bad:
        notes.append("%d enregistrement(s) non fini(s) exclus" % bad)
    return recs, notes


def scan_log(path):
    """(origines ly-, intervalles `game clear` Δdraws/ΔN) d'un log."""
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
            mc = RE_CLEAR.search(line)
            if mc:
                clears.append((t, int(mc.group(1)), int(mc.group(2))))
    return lys, clears


def window(lys, span_lo, span_hi):
    # Fenêtre demandée du protocole : [t_inj+5,20 ; t_inj+25,20], ancrée
    # sur l'horodatage de la ligne ly- (t_inj = t_line). L'ancien ancrage
    # t_line+at+5,0 .. t_line+at+for coïncidait pour at=0,20/for=25 mais
    # décalait `rel` de 0,2 s ; l'ancrage protocole est uniforme entre
    # manches (comparaison sur la même fenêtre temporelle relative).
    if lys:
        lys = sorted(lys)
        t_line, at_s, for_s = lys[-1]
        return (t_line + WIN_LO_S, t_line + WIN_HI_S,
                "ly- t=%.3f at=%.2fs for=%.2fs "
                "([t_inj+5,20 ; t_inj+25,20], 20 s demandées)"
                % (t_line, at_s, for_s))
    if span_lo is not None:
        return span_lo, span_hi, "span observé (pas de ly-)"
    return None


def resolve(path):
    """Chemin → (label, bin_path, log_paths)."""
    if os.path.isdir(path):
        logs = [os.path.join(path, n) for n in LOG_CANDIDATES]
        label = os.path.basename(os.path.normpath(os.path.abspath(path)))
        parent = os.path.basename(os.path.dirname(os.path.normpath(os.path.abspath(path))))
        if parent.startswith("fair-session-"):
            label = "%s/%s" % (parent[len("fair-session-"):], label)
        return (label or "manche", os.path.join(path, "frames.bin"), logs)
    if os.path.isfile(path):
        with open(path, "rb") as fh:
            magic = fh.read(8)
        if magic == GFRM_MAGIC:
            return os.path.basename(path), path, []
        return os.path.basename(path), None, [path]
    return os.path.basename(path) or "manche", None, []


def load(path):
    """Records relatifs {rel, draws} (t=0 à l'ouverture de la fenêtre)."""
    label, bin_path, log_paths = resolve(path)
    lys, clears = [], []
    for lp in log_paths:
        l2, c2 = scan_log(lp)
        lys.extend(l2)
        clears.extend(c2)
    notes, issues = [], []
    recs, source = None, None
    if bin_path and os.path.isfile(bin_path):
        recs, notes = parse_frames_bin(bin_path)
        if recs:
            source = "frames.bin"
    if not recs:
        # Repli log : Δdraws/Δ# entre clears consécutifs, daté en fin d'intervalle.
        clears.sort()
        recs = []
        for (t0, n0, d0), (t1, n1, d1) in zip(clears, clears[1:]):
            if n1 > n0 and d1 >= d0:
                recs.append({"t": t1, "draws": (d1 - d0) / float(n1 - n0)})
        if recs:
            source = "log (game clear)"
            notes.append("source log : Δdraws/Δ# par intervalle")
    if not recs:
        return {"label": label, "source": None, "window": None, "recs": [],
                "notes": notes, "issues": issues + ["aucune donnée exploitable "
                "(frames.bin absent/tronqué et log sans `game clear`)"]}
    lo_hi = window(lys, recs[0]["t"], recs[-1]["t"])
    lo, hi, wsrc = lo_hi
    req_span = hi - lo
    # Couverture réelle : la sonde peut s'arrêter avant la fin demandée
    # (copie pendant la manche). On ne compare alors que la fenêtre
    # couverte, mais on le signale — jamais de tardif inventé.
    t_last = recs[-1]["t"]
    covered_hi = min(hi, t_last)
    if lys and t_last < hi:
        notes.append("frames.bin s'arrête à rel=%.1fs (< %.1fs demandées) : "
                     "fenêtre couverte tronquée, tardif sur couverture réelle"
                     % (t_last - lo, req_span))
    rel = [{"rel": r["t"] - lo, "draws": float(r["draws"])}
           for r in recs if lo <= r["t"] <= covered_hi]
    if "span observé" in wsrc:
        issues.append("fenêtre = span observé (pas de ly-)")
    return {"label": label, "source": source, "window": wsrc, "orig_lo": lo,
            "req_lo": lo, "req_hi": hi, "req_span_s": req_span,
            "covered_span_s": (covered_hi - lo) if rel else None,
            "recs": rel, "notes": notes, "issues": issues}


# ------------------------------------------------------------ calcul

def mean(vals):
    return sum(vals) / len(vals) if vals else None


def slices(recs):
    """Moyenne draws/image (draws>0) par tranche de 5 s relatives."""
    if not recs:
        return []
    span = max(r["rel"] for r in recs)
    out = []
    k = 0
    while k * SLICE_S <= span:
        vals = [r["draws"] for r in recs
                if k * SLICE_S <= r["rel"] < (k + 1) * SLICE_S and r["draws"] > 0]
        out.append({"a": k * SLICE_S, "b": (k + 1) * SLICE_S,
                    "n": len(vals), "mean": mean(vals)})
        k += 1
    return out


def classify(value):
    if value is None:
        return "AUTRE"
    for name, centre in CENTRES.items():
        if centre * (1 - TOL) <= value <= centre * (1 + TOL):
            return name
    return "AUTRE"


def analyse(data, expected, pre):
    recs = data["recs"]
    sl = slices(recs)
    full_span = max((r["rel"] for r in recs), default=None)
    req_span = data.get("req_span_s")
    # Tardif relatif à la fenêtre demandée (CHARGE-WINDOW-FIX, même
    # définition que charge_post_check) : fenêtre longue (>25 s
    # demandées) → rel ≥20 s (historique REGIMES) ; sinon 2ᵉ moitié de
    # la fenêtre demandée (≥10 s sur 20 s). L'ancien `rel ≥15 s` sur
    # 20 s ne laissait que ~5 s / 66–98 images (<300) ; `rel ≥20 s`
    # était vide par construction sur 20 s.
    if req_span is not None and req_span > WIN_HI_S - WIN_LO_S + 5.0:
        late_s, late_label = LATE_S, "tardif (≥20 s, fenêtre longue)"
    elif req_span is not None and req_span > 0:
        late_s = req_span / 2.0
        late_label = "tardif (≥%.1f s, 2ᵉ moitié de la fenêtre demandée)" % late_s
    else:
        late_s, late_label = LATE_WIN_S, "tardif (≥10 s sur [t_inj+5,20 ; t_inj+25,20])"
    late = [r["draws"] for r in recs if r["rel"] >= late_s and r["draws"] > 0]
    # Sans couverture ≥ tardif (ex. sonde tronquée avant la moitié :
    # métrique calculable mais fragile), on reste explicite via
    # n_late/n_late_suffisant/notes ; <moitié couverte ou aucun tardif
    # → inexploitable (pas d'invention). En --pre seulement, repli
    # provisoire sur le disponible.
    provisional = full_span is None or full_span < late_s
    metric = mean(late) if late else None
    metric_kind = late_label
    if metric is None and pre and recs:
        avail = [r["draws"] for r in recs if r["draws"] > 0]
        metric = mean(avail)
        metric_kind = "provisoire (<%gs, disponible)" % late_s
    cls = classify(metric) if metric is not None else "AUTRE"
    centre = CENTRES[expected]
    ecart = (metric - centre) / centre * 100.0 if metric is not None else None
    conforme = (metric is not None and cls == expected
                and not (pre and provisional) or
                (metric is not None and cls == expected and not pre))
    # En --pre avant la moitié de la fenêtre, jamais « conforme »
    # définitif : seulement pas d'alerte.
    if pre and provisional:
        conforme = False
    alerte = pre and metric is not None and cls != expected
    last_slice = None
    for s in reversed(sl):
        if s["mean"] is not None:
            last_slice = s
            break
    return {"label": data["label"], "source": data["source"],
            "window": data["window"], "n": len(recs),
            "span_s": round(full_span, 3) if full_span is not None else None,
            "req_span_s": round(req_span, 3) if req_span else None,
            "covered_span_s": (round(data["covered_span_s"], 3)
                               if data.get("covered_span_s") is not None else None),
            "late_s": late_s,
            "n_late": len(late), "n_late_min": N_LATE_MIN,
            "n_late_suffisant": len(late) >= N_LATE_MIN,
            "metric_kind": metric_kind,
            "metric": metric, "classe": cls, "expected": expected,
            "centre_attendu": centre, "ecart_pct": ecart,
            "conforme": conforme, "alerte": bool(alerte),
            "provisoire": bool(pre and provisional),
            "tranches": sl, "derniere_tranche": last_slice,
            "notes": data["notes"], "issues": data["issues"]}


def verdict_text(r):
    if r["metric"] is None:
        late_s = r.get("late_s", LATE_WIN_S)
        if r.get("span_s") is not None and r["span_s"] < late_s:
            return ("inexploitable — fenêtre couverte %.1f s < tardif ≥%g s "
                    "(sonde arrêtée avant la fin demandée ?)"
                    % (r["span_s"], late_s))
        return "inexploitable — aucune image tardive"
    if r["conforme"]:
        return "charge conforme (bande %s)" % r["expected"]
    if r["provisoire"]:
        late_s = r.get("late_s", LATE_WIN_S)
        return ("ALERTE précoce — charge provisoire hors bande %s "
                "(à reconfirmer ≥%g s)" % (r["expected"], late_s)) if r["alerte"] else \
               "provisoire — dans la bande %s, tardif non encore mesuré" % r["expected"]
    return "charge atypique — verdict non comparable"


# ------------------------------------------------------------ sortie

def render_text(r):
    out = ["manche        : %s" % r["label"],
           "source        : %s" % (r["source"] or NA),
           "fenêtre       : %s" % (r["window"] or NA),
           "images        : %d (span %.1f s)" % (r["n"], r["span_s"] or 0.0)]
    out.append("")
    out.append("charge par tranche de 5 s (draws/image moyen, n) :")
    cells = []
    for s in r["tranches"]:
        cells.append("%g–%g: %s (n=%d)" % (s["a"], s["b"],
                                           fmt(s["mean"], 0), s["n"]))
    for i in range(0, len(cells), 4):
        out.append("  " + "  ".join(cells[i:i + 4]))
    out.append("")
    if r["metric"] is not None:
        out.append("draws/image %s : %s (n=%d tardif, seuil ≥%d%s)"
                   % (r["metric_kind"], fmt(r["metric"], 1), r["n_late"],
                      N_LATE_MIN,
                      "" if r.get("n_late_suffisant", True) else " — INSUFFISANT"))
        out.append("classe        : %s (BAS≈999±5%%, HAUT≈1154±5%%)" % r["classe"])
        out.append("attendu       : %s (centre %.0f)  écart : %s%%"
                   % (r["expected"], r["centre_attendu"], fmt(r["ecart_pct"], 1)))
    else:
        out.append("classe        : AUTRE (aucune image tardive ≥%g s)"
                   % r.get("late_s", LATE_WIN_S))
    out.append("verdict       : %s" % verdict_text(r))
    if r["derniere_tranche"] is not None and r["provisoire"]:
        d = r["derniere_tranche"]
        out.append("dernière tranche complète : %g–%g s = %s draws/image (n=%d)"
                   % (d["a"], d["b"], fmt(d["mean"], 1), d["n"]))
    for n in r["notes"] + r["issues"]:
        out.append("note          : %s" % n)
    return "\n".join(out)


def main(argv=None):
    ap = argparse.ArgumentParser(
        description="Classe le régime de charge (draws/image tardif : "
                    "≥10 s (2ᵉ moitié) sur fenêtre 20 s, ≥20 s sur "
                    "fenêtre longue) d'une manche : BAS ≈999±5%%, "
                    "HAUT ≈1154±5%%, AUTRE.")
    ap.add_argument("path", help="manche (répertoire), frames.bin ou log")
    ap.add_argument("--expected", choices=("BAS", "HAUT"), default="BAS",
                    help="bande attendue / route déclarée (défaut BAS)")
    ap.add_argument("--pre", action="store_true",
                    help="lecture d'un log/bin partiel pendant la session : "
                         "alerte précoce, moyenne provisoire si <moitié fenêtre")
    ap.add_argument("--json", action="store_true")
    args = ap.parse_args(argv)

    try:
        data = load(args.path)
    except Exception as exc:  # jamais de traceback
        data = {"label": args.path, "source": None, "window": None, "recs": [],
                "notes": [], "issues": ["lecture impossible (%s)" % exc]}
    r = analyse(data, args.expected, args.pre)
    if args.json:
        r2 = dict(r)
        r2["verdict"] = verdict_text(r)
        r2["tranches"] = [{"debut_s": s["a"], "fin_s": s["b"], "n": s["n"],
                           "draws_par_image": (round(s["mean"], 4)
                                                if s["mean"] is not None else None)}
                          for s in r["tranches"]]
        print(json.dumps(r2, ensure_ascii=False, indent=2))
    else:
        print(render_text(r))
    if r["metric"] is None:
        return 2
    if r["alerte"]:
        return 1
    return 0 if r["conforme"] else 1


if __name__ == "__main__":
    sys.exit(main())
