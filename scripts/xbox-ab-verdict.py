#!/usr/bin/env python3
"""xbox-ab-verdict.py — tranche A (code PPU trop lent) vs B (privé de CPU)
sur les lignes `stall:` du run stallprobe3.

Usage :
  xbox-ab-verdict.py LOG [LOG2 ...] [--json] [--min-lentes 20]
                          [--seuil-a 0.8] [--seuil-b 0.5]
                          [--concurrence 1.3] [--top 5] [--short]

Entrée : une ou plusieurs journaux (ps3base.log, log de session) contenant
des lignes de la forme :

  stall: gap_ms=87.4 t=153.2 sample=0 rsx_silence_ms=22.1 rsx_wait=fifo_empty
         unblocked_by=MainThread unblocked_tid=3
         cpu=[MainThread:31.2;RSX FIFO:6.0;term:0.0]
         calls=[MainThread:u0,y2;term:u140,y140]
         threads=[MainThread:running pc=0x...; ...]

`gap_ms` = durée de l'image (flip à flip), `cpu=[Nom:ms]` = temps CPU
user+kernel consommé par chaque thread PPU pendant cette image,
`sample=1` = image normale échantillonnée (une sur 30), `sample=0` ou
absent = image lente (> 50 ms). `threads=[...]` donne l'état du thread
(`running pc=`, ou `blocked sys=N since=ms`) ; à défaut, `calls=[...]`
(u=usleep, y=yield) sert de repli pour repérer une attente.

Par image lente : `rM = cpu_MainThread / gap_ms` et
`rS = Σ cpu_threads / gap_ms`. Agrégats par classe (lentes / normales,
`sample=1`) : médiane et p90 de `rM` et `rS`, IQR de `rM` sur les lentes,
part des lentes dont `rS > 1,3` (compétition entre threads).

Verdict (règle de docs/perf/AB-DECISION.md, appliquée à la médiane `rM`
des images lentes) :
  A      — `rM ≥ 0,8` : le code PPU consomme l'image, il est trop lent.
  B      — `rM ≤ 0,5` et MainThread non bloqué : le thread veut tourner
           mais n'a pas de CPU (privation).
  mixte  — `0,5 < rM < 0,8` : trancher sur l'IQR / les échantillons.
  sommeil demandé — `rM ≤ 0,5` mais MainThread majoritairement `blocked`
           (`sys=N`/`since=`) : ni A ni B (attente demandée).

Aucune conclusion (`refus`) si :
  - moins de 20 images lentes exploitables (`rM` calculable) ;
  - `cpu=[...]` absent (aucune ligne ne le porte) ;
  - aucun échantillon normal (`sample=1`).
Sortie : tableau des classes, top des threads par CPU cumulé (images
lentes) et verdict. `--json` : même contenu structuré.
Code retour : 0 si un verdict est rendu, 1 si `refus`.
Lecture seule, stdlib uniquement, aucun run, aucune console.
"""

from __future__ import annotations

import argparse
import json
import math
import re
import sys

NA = "n/a"
MAIN = "MainThread"

SEUIL_A = 0.80          # rM ≥ 0,8 → A
SEUIL_B = 0.50          # rM ≤ 0,5 → B (si MainThread non bloqué)
SEUIL_CONCURRENCE = 1.30  # Σcpu/gap > 1,3 → compétition entre threads
MIN_LENTES = 20         # sous ce nombre d'images lentes : refus
GAP_LENTE_MS = 50.0     # seuil d'émission des lignes lentes (rsx.cpp)
TOP_N = 5

RE_STALL = re.compile(r"stall:")
RE_KV = re.compile(r"(\w+)=([^\s\]]+)")
RE_BRACKET = r"\b%s=\[([^\]]*)\]"
RE_MAIN_BLOCKED = re.compile(r"(?<![\w.])MainThread:blocked")
RE_MAIN_RUNNING = re.compile(r"(?<![\w.])MainThread:running")


def fmt(v, nd=2):
    return NA if v is None else ("%.*f" % (nd, float(v)))


def rnd(v, nd=4):
    return None if v is None else round(float(v), nd)


def pct(part, total):
    return None if not total else 100.0 * part / float(total)


# ---------------------------------------------------------------- parsing

def bracket(body, key):
    """Contenu de `key=[...]` (None si absent ou tronqué)."""
    m = re.search(RE_BRACKET % key, body)
    return m.group(1) if m else None


def parse_cpu(raw):
    """`MainThread:31.2;RSX FIFO:6.0` → {"MainThread": 31.2, "RSX FIFO": 6.0}."""
    out = {}
    if not raw:
        return out
    for part in raw.split(";"):
        part = part.strip()
        if not part or part in ("...", "…"):
            continue
        name, sep, val = part.rpartition(":")
        if not sep:
            continue
        try:
            out[name.strip()] = float(val)
        except ValueError:
            continue
    return out


def parse_calls(raw):
    """`MainThread:u0,y2;term:u140,y140` → {"MainThread": (0, 2), ...}."""
    out = {}
    if not raw:
        return out
    for part in raw.split(";"):
        name, sep, val = part.strip().rpartition(":")
        if not sep:
            continue
        m = re.fullmatch(r"u(\d+),y(\d+)", val.strip())
        if m:
            out[name.strip()] = (int(m.group(1)), int(m.group(2)))
    return out


def parse_line(line):
    """Une ligne `stall:` → dict, ou None si elle ne porte pas gap_ms."""
    if "stall:" not in line:
        return None
    body = line.split("stall:", 1)[1]
    cpu_raw = bracket(body, "cpu")
    calls_raw = bracket(body, "calls")
    threads_raw = bracket(body, "threads")
    rest = re.sub(r"\b(cpu|calls|threads)=\[[^\]]*\]", " ", body)
    kv = dict(RE_KV.findall(rest))
    if "gap_ms" not in kv:
        return None
    try:
        gap = float(kv["gap_ms"])
    except ValueError:
        return None
    if not math.isfinite(gap) or gap <= 0.0:
        return None
    sample_raw = kv.get("sample")
    try:
        sample = int(sample_raw) if sample_raw is not None else None
    except ValueError:
        sample = None
    cpu = parse_cpu(cpu_raw)
    calls = parse_calls(calls_raw)
    rM = (cpu[MAIN] / gap) if MAIN in cpu else None
    rS = (sum(cpu.values()) / gap) if cpu else None

    blocked = None
    if threads_raw is not None:
        if RE_MAIN_BLOCKED.search(threads_raw):
            blocked = True
        elif RE_MAIN_RUNNING.search(threads_raw):
            blocked = False
    if blocked is None and MAIN in calls:
        usleep, yield_ = calls[MAIN]
        # u>0/y>0 avec cpu ~nul : le thread attend, il ne travaille pas.
        if (usleep or yield_) and rM is not None and rM < 0.1:
            blocked = True
        else:
            blocked = False

    return {
        "gap_ms": gap,
        "t": _float(kv.get("t")),
        "sample": sample,
        "lente": sample != 1,
        "rsx_silence_ms": _float(kv.get("rsx_silence_ms")),
        "rsx_wait": kv.get("rsx_wait"),
        "unblocked_by": kv.get("unblocked_by"),
        "cpu": cpu,
        "cpu_present": cpu_raw is not None,
        "calls": calls,
        "threads_present": threads_raw is not None,
        "main_blocked": blocked,
        "rM": rnd(rM, 6),
        "rS": rnd(rS, 6),
        "raw": line.strip(),
    }


def _float(raw):
    try:
        v = float(raw)
    except (TypeError, ValueError):
        return None
    return v if math.isfinite(v) else None


def parse_logs(paths):
    images, missing_cpu, partial = [], 0, 0
    for path in paths:
        try:
            fh = open(path, encoding="utf-8", errors="replace")
        except OSError:
            continue
        with fh:
            for line in fh:
                im = parse_line(line)
                if im is None:
                    if "stall:" in line:
                        partial += 1
                    continue
                images.append(im)
                if not im["cpu_present"]:
                    missing_cpu += 1
    return images, missing_cpu, partial


# -------------------------------------------------------------- agrégats

def q(values, frac):
    """Quantile nearest-rank sur une liste triée (None si vide)."""
    if not values:
        return None
    vals = sorted(values)
    idx = min(len(vals) - 1, max(0, int(frac * (len(vals) - 1) + 0.5)))
    return vals[idx]


def stats(images):
    rM = [im["rM"] for im in images if im["rM"] is not None]
    rS = [im["rS"] for im in images if im["rS"] is not None]
    blocked = [im["main_blocked"] for im in images
               if im["main_blocked"] is not None]
    return {
        "n": len(images),
        "n_rM": len(rM),
        "n_rS": len(rS),
        "rM_median": rnd(_median(rM), 6),
        "rM_p90": rnd(q(rM, 0.90), 6),
        "rM_q1": rnd(q(rM, 0.25), 6),
        "rM_q3": rnd(q(rM, 0.75), 6),
        "rS_median": rnd(_median(rS), 6),
        "rS_p90": rnd(q(rS, 0.90), 6),
        "n_bloquees": sum(1 for b in blocked if b),
        "n_etat_connu": len(blocked),
        "n_concurrence": sum(1 for v in rS if v > SEUIL_CONCURRENCE),
        "gap_median": rnd(_median([im["gap_ms"] for im in images]), 3),
    }


def _median(values):
    if not values:
        return None
    vals = sorted(values)
    mid = len(vals) // 2
    if len(vals) % 2:
        return vals[mid]
    return 0.5 * (vals[mid - 1] + vals[mid])


def top_threads(images, n=TOP_N):
    totals = {}
    for im in images:
        for name, ms in im["cpu"].items():
            totals[name] = totals.get(name, 0.0) + ms
    grand = sum(totals.values())
    rows = [(name, ms) for name, ms in
            sorted(totals.items(), key=lambda kv: (-kv[1], kv[0]))
            if ms > 0.0][:n]
    return [{"thread": name, "cpu_ms": rnd(ms, 3),
             "share_pct": rnd(pct(ms, grand), 3)}
            for name, ms in rows], rnd(grand, 3)


def bucket_of(rM, blocked):
    """Classe d'une image lente selon la règle."""
    if rM is None:
        return "sans_cpu"
    if rM >= SEUIL_A:
        return "A"
    if rM <= SEUIL_B:
        return "sommeil" if blocked else "B"
    return "mixte"


def verdict_of(lentes, norms, missing_cpu, partial):
    """Verdict global + refus documenté (cf. docstring)."""
    refus = []
    if not lentes:
        refus.append("aucune image lente (sample≠1) dans les journaux")
    elif len(lentes) < MIN_LENTES:
        refus.append("moins de %d images lentes (%d)" % (MIN_LENTES, len(lentes)))
    usable = [im for im in lentes if im["rM"] is not None]
    if len(usable) < MIN_LENTES:
        refus.append("moins de %d images lentes avec cpu_MainThread "
                     "exploitable (%d)" % (MIN_LENTES, len(usable)))
    if not any(im["cpu_present"] for im in lentes + norms):
        refus.append("cpu=[...] absent : aucune ligne ne porte le temps CPU "
                     "par thread")
    if not norms:
        refus.append("aucun échantillon normal (sample=1)")

    sl = stats(lentes)
    sn = stats(norms)
    blocks = {}
    for im in usable:
        blocks[bucket_of(im["rM"], im["main_blocked"])] = \
            blocks.get(bucket_of(im["rM"], im["main_blocked"]), 0) + 1
    # n'importe quel refus bloque la conclusion
    if refus:
        return "refus", refus, sl, sn, blocks

    med = sl["rM_median"]
    if med is None:
        return "refus", ["rM incalculable"], sl, sn, blocks
    if med >= SEUIL_A:
        raison = ("rM médiane %.3f ≥ %.2f : le code PPU consomme l'image, "
                  "il est trop lent" % (med, SEUIL_A))
        return "A", raison, sl, sn, blocks
    if med <= SEUIL_B:
        cand = [im for im in usable if im["rM"] is not None and im["rM"] <= SEUIL_B]
        known = [im for im in cand if im["main_blocked"] is not None]
        blocked = [im for im in known if im["main_blocked"]]
        if known and len(blocked) * 2 >= len(known):
            raison = ("rM médiane %.3f ≤ %.2f mais MainThread bloqué sur %d/%d "
                      "images : sommeil demandé, ni A ni B"
                      % (med, SEUIL_B, len(blocked), len(known)))
            return "sommeil", raison, sl, sn, blocks
        note = "" if known else " (threads= absent : running non attesté)"
        raison = ("rM médiane %.3f ≤ %.2f et MainThread non bloqué : privé de "
                  "CPU%s" % (med, SEUIL_B, note))
        return "B", raison, sl, sn, blocks
    raison = ("rM médiane %.3f entre %.2f et %.2f : trancher sur l'IQR "
              "(q1 %.3f, q3 %.3f) ou les échantillons"
              % (med, SEUIL_B, SEUIL_A, sl["rM_q1"] or 0.0, sl["rM_q3"] or 0.0))
    return "mixte", raison, sl, sn, blocks


LABELS = {
    "A": "A — code PPU trop lent",
    "B": "B — privé de CPU",
    "mixte": "mixte — entre les deux seuils",
    "sommeil": "sommeil demandé — ni A ni B",
    "refus": "refus de conclure",
}


def build_report(paths, top_n=TOP_N):
    images, missing_cpu, partial = parse_logs(paths)
    lentes = [im for im in images if im["lente"]]
    norms = [im for im in images if not im["lente"]]
    verdict, raison, sl, sn, blocks = verdict_of(lentes, norms, missing_cpu,
                                                 partial)
    top, cpu_total = top_threads(lentes, top_n)
    conc = (sl["rS_median"] is not None and sl["rS_median"] > SEUIL_CONCURRENCE)
    return {
        "jours": list(paths),
        "images": len(images), "lentes": len(lentes), "normales": len(norms),
        "lignes_sans_cpu": missing_cpu, "lignes_partielles": partial,
        "seuils": {"a": SEUIL_A, "b": SEUIL_B, "concurrence": SEUIL_CONCURRENCE,
                   "min_lentes": MIN_LENTES, "gap_lente_ms": GAP_LENTE_MS},
        "lentes_stats": sl, "normales_stats": sn,
        "classes_lentes": blocks, "top_threads": top,
        "cpu_total_lentes_ms": cpu_total,
        "concurrence": bool(conc),
        "verdict": verdict, "libelle": LABELS.get(verdict, verdict),
        "raison": raison,
    }


# ----------------------------------------------------------------- rendu

def render(res, short=False):
    ls, ns = res["lentes_stats"], res["normales_stats"]
    lines = ["xbox-ab-verdict — %d image(s) : %d lente(s), %d normale(s) "
             "(sample=1)%s"
             % (res["images"], res["lentes"], res["normales"],
                "" if res["lignes_sans_cpu"] == 0 else
                ", %d ligne(s) sans cpu=" % res["lignes_sans_cpu"])]
    for label, st in (("lentes", ls), ("normales", ns)):
        if st["n"] == 0:
            lines.append("%s : aucune image" % label)
            continue
        lines.append("%s (n=%d, gap méd. %s ms) : rM méd. %s p90 %s "
                     "(q1 %s ; q3 %s) ; rS méd. %s p90 %s ; bloquées %d/%d ; "
                     "rS>%.2f %d/%d"
                     % (label, st["n"], fmt(st["gap_median"], 1),
                        fmt(st["rM_median"], 3), fmt(st["rM_p90"], 3),
                        fmt(st["rM_q1"], 3), fmt(st["rM_q3"], 3),
                        fmt(st["rS_median"], 3), fmt(st["rS_p90"], 3),
                        st["n_bloquees"], st["n_etat_connu"],
                        SEUIL_CONCURRENCE, st["n_concurrence"], st["n_rS"]))
    if not short:
        lines.append("top threads par CPU cumulé (images lentes, total %s ms) :"
                     % fmt(res["cpu_total_lentes_ms"], 1))
        if not res["top_threads"]:
            lines.append("  %s" % NA)
        for i, row in enumerate(res["top_threads"], 1):
            lines.append("  %d. %-24s %9s ms  %6s %%"
                         % (i, row["thread"][:24], fmt(row["cpu_ms"], 1),
                            fmt(row["share_pct"], 1)))
        if res["concurrence"]:
            lines.append("compétition entre threads : rS médian des lentes %s "
                         "> %.2f (Σcpu/gap) — plus d'un cœur consommé par image"
                         % (fmt(ls["rS_median"], 3), SEUIL_CONCURRENCE))
    if isinstance(res["raison"], list):
        lines.append("verdict : %s" % res["libelle"])
        for r in res["raison"]:
            lines.append("  refus : " + r)
    else:
        lines.append("verdict : %s — %s" % (res["libelle"], res["raison"]))
    if res["lignes_partielles"]:
        lines.append("note : %d ligne(s) stall: partielle(s) ignorée(s)"
                     % res["lignes_partielles"])
    return "\n".join(lines)


def main(argv=None):
    global SEUIL_A, SEUIL_B, SEUIL_CONCURRENCE, MIN_LENTES
    ap = argparse.ArgumentParser(
        description="Tranche A (PPU lent) vs B (privé de CPU) sur les lignes "
                    "`stall:` du run stallprobe3.")
    ap.add_argument("logs", nargs="+", metavar="LOG",
                    help="journal(aux) contenant des lignes stall: (ps3base.log…)")
    ap.add_argument("--json", action="store_true", help="sortie JSON")
    ap.add_argument("--short", action="store_true",
                    help="sans le top des threads")
    ap.add_argument("--min-lentes", type=int, default=MIN_LENTES,
                    help="images lentes minimales (défaut %d)" % MIN_LENTES)
    ap.add_argument("--seuil-a", type=float, default=SEUIL_A,
                    help="rM ≥ seuil → A (défaut %.2f)" % SEUIL_A)
    ap.add_argument("--seuil-b", type=float, default=SEUIL_B,
                    help="rM ≤ seuil → B (défaut %.2f)" % SEUIL_B)
    ap.add_argument("--concurrence", type=float, default=SEUIL_CONCURRENCE,
                    help="Σcpu/gap signalant une compétition (défaut %.2f)"
                         % SEUIL_CONCURRENCE)
    ap.add_argument("--top", type=int, default=TOP_N,
                    help="threads affichés (défaut %d)" % TOP_N)
    args = ap.parse_args(argv)

    SEUIL_A = args.seuil_a
    SEUIL_B = args.seuil_b
    SEUIL_CONCURRENCE = args.concurrence
    MIN_LENTES = args.min_lentes

    try:
        res = build_report(list(args.logs), max(1, args.top))
    except Exception as exc:  # jamais de traceback
        res = {"jours": list(args.logs), "images": 0, "lentes": 0,
               "normales": 0, "lignes_sans_cpu": 0, "lignes_partielles": 0,
               "lentes_stats": stats([]), "normales_stats": stats([]),
               "classes_lentes": {}, "top_threads": [],
               "cpu_total_lentes_ms": 0.0, "concurrence": False,
               "verdict": "refus", "libelle": LABELS["refus"],
               "raison": ["erreur de lecture (%s)" % exc],
               "seuils": {"a": SEUIL_A, "b": SEUIL_B,
                          "concurrence": SEUIL_CONCURRENCE}}
    if args.json:
        print(json.dumps({"tool": "xbox-ab-verdict", **res},
                         indent=2, ensure_ascii=False))
    else:
        print(render(res, short=args.short))
    return 1 if res["verdict"] == "refus" else 0


if __name__ == "__main__":
    sys.exit(main())
