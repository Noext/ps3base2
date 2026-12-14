#!/usr/bin/env python3
"""Lecture de la famine du FIFO RSX : occupation, famine, cout de `draw`.

Usage :
  xbox-fifo-report.py RUN_A.log [RUN_B.log] [--label-a A] [--label-b B]
                      [--window 180] [--json]
  xbox-fifo-report.py --selftest

Le journal ne mesure PAS la famine : il donne l'occupation du thread `RSX
FIFO` en pourcentage du temps mural, comptee en TSC autour des gestionnaires
de paquets (`rsx.cpp`, stats `5s`) :

  rsx: fifo 5s: busy 77.5%, idle 22.5%, semaphore wait 0.0% (0/s), 204 idle sleeps/s, methods 75.0% (917k/s)
  rsx: fifo 5s packets: draw 63.1% (0k/s) flip 10.9% (0k/s) clear 0.6% (0k/s) bulk 0.0% (1k/s) other 0.1% (14k/s)
  rsx: fifo residu 5s: horspaquets 2.2% boucles 12k/s vides 9k/s

`idle` est le FIFO sans travail : c'est la famine. Pour la lire en ms il faut
l'intervalle d'image, pris sur les `wgpu: submit(frame): enter` de la meme
fenetre. D'ou, par identite (identite fermee : frame = busy + famine) :

  famine_ms = idle% / 100 * intervalle_ms
  draw_ms   = draw% / 100 * intervalle_ms
  fifo_busy_pct = busy%   (mediane)

Le `semaphore wait` est nul sur tous les runs du soir : `busy + idle = 100`.
Un `busy` negatif apparait parfois (-0,2 %) : c'est du bruit de compteur,
le script le lit tel quel et le signale.

Sortie : un tableau par run, puis, si deux logs sont donnes, le tableau
comparatif et l'ecart (B - A). Les valeurs sont des medianes sur la fenetre
finale (180 s par defaut), jamais un point unique.

Stdlib uniquement. Lecture seule, aucun run, aucune console, aucun build.
Codes : 0 rapport produit, 1 donnees illisibles (aucune ligne `fifo 5s`).
"""

from __future__ import annotations

import argparse
import json
import re
import statistics
import sys
import tempfile
from pathlib import Path

DEFAULT_WINDOW = 180.0
MIN_WINDOWS = 3

LEVELS = {"V", "D", "I", "W", "E", "F", "T", "TRACE", "DEBUG", "INFO", "WARN",
          "ERROR"}
NUM_RE = re.compile(r"^[+-]?\d+(?:\.\d+)?$")
BRACKET_RE = re.compile(r"^\[[^\]]*\]$")

FIFO_RE = re.compile(
    r"rsx: fifo (\d+)s: busy (-?\d+(?:\.\d+)?)%, idle (-?\d+(?:\.\d+)?)%, "
    r"semaphore wait (-?\d+(?:\.\d+)?)%")
PKT_RE = re.compile(
    r"rsx: fifo (\d+)s packets: draw (-?\d+(?:\.\d+)?)% \(\S+\) "
    r"flip (-?\d+(?:\.\d+)?)% \(\S+\) "
    r"clear (-?\d+(?:\.\d+)?)% \(\S+\) "
    r"bulk (-?\d+(?:\.\d+)?)% \(\S+\) "
    r"other (-?\d+(?:\.\d+)?)%")
RESIDU_RE = re.compile(r"rsx: fifo residu (\d+)s: horspaquets (-?\d+(?:\.\d+)?)%")
ENTER_RE = re.compile(r"wgpu:\s*submit\s*\(\s*frame\s*\)\s*:\s*enter",
                      re.IGNORECASE)
PUB_RE = re.compile(r"frame published #(\d+)")


class DataError(Exception):
    """Journal absent ou sans ligne d'occupation FIFO."""


def parse_ts(line: str):
    """Premier nombre nu de la ligne (le temps), en sautant niveau et [tid]."""
    for tok in line.split():
        if tok in LEVELS or BRACKET_RE.match(tok):
            continue
        if NUM_RE.match(tok):
            return float(tok)
        m = re.match(r"^(\d+(?:\.\d+)?)[^\d.]", tok)
        if m:
            return float(m.group(1))
    return None


def med(vals):
    return statistics.median(vals) if vals else None


def d(vals, digits=2):
    m = med(vals)
    return None if m is None else round(m, digits)


# ------------------------------------------------------------------- lecture

def read_run(path, window=DEFAULT_WINDOW):
    """Fenetre finale d'un journal : stats FIFO + intervalles d'image.

    Le log peut contenir plusieurs runs (append) : un horodatage qui recule de
    plus d'une seconde repart a zero. Seul le dernier run est garde, comme
    `xbox-verdict.py` / `xbox-cull-report.py`.
    """
    fifo, pkt, residu, frames, published = [], [], [], [], []
    cursor = [None]  # dernier horodatage vu : un recul > 1 s = nouveau run

    def cut():
        fifo.clear(), pkt.clear(), residu.clear(), frames.clear(), published.clear()

    def seen(ts):
        """Filtre un nouvel horodatage ; faux quand le journal repart a zero."""
        if cursor[0] is not None and ts < cursor[0] - 1.0:
            cut()
        cursor[0] = ts
        return True

    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            handled = False
            for bucket, rx in ((fifo, FIFO_RE), (pkt, PKT_RE),
                               (residu, RESIDU_RE)):
                m = rx.search(line)
                if not m:
                    continue
                handled = True
                ts = parse_ts(line)
                if ts is not None and seen(ts):
                    bucket.append((ts, *(float(g) for g in m.groups()[1:])))
                break
            if handled:
                continue
            if ENTER_RE.search(line):
                ts = parse_ts(line)
                if ts is not None and seen(ts):
                    frames.append(ts)
                continue
            if "frame published" in line:
                m = PUB_RE.search(line)
                if m:
                    ts = parse_ts(line)
                    if ts is not None and seen(ts):
                        published.append((ts, int(m.group(1))))

    if not fifo:
        raise DataError(
            f"aucune ligne 'rsx: fifo 5s: busy ... idle ...' dans {path}")

    t_end = fifo[-1][0]
    t0 = t_end - window
    fw = [r for r in fifo if r[0] >= t0]
    pw = [r for r in pkt if r[0] >= t0]
    rw = [r for r in residu if r[0] >= t0]
    fr = [t for t in frames if t0 <= t <= t_end]

    gaps = [(b - a) * 1000.0 for a, b in zip(fr, fr[1:])]
    interval = med(gaps)
    interval_src = "submit(frame): enter"
    if interval is None or interval <= 0:
        # repli : les `frame published #N` sont espaces, mais leur compteur
        # d'images donne l'intervalle sans ambiguite.
        pub = [p for p in published if p[0] >= t0]
        per = [(b[0] - a[0]) / (b[1] - a[1]) * 1000.0
               for a, b in zip(pub, pub[1:]) if b[1] > a[1]]
        interval = med(per)
        interval_src = "frame published #N"
    if interval is None or interval <= 0:
        raise DataError(
            f"aucun intervalle d'image exploitable dans la fenetre de {path}")

    busy = d([r[1] for r in fw])
    idle = d([r[2] for r in fw])
    sema = d([r[3] for r in fw])
    draw_pct = d([r[1] for r in pw])
    hors = d([r[1] for r in rw])

    famine = None if idle is None else idle / 100.0 * interval
    draw_ms = None if draw_pct is None else draw_pct / 100.0 * interval
    busy_ms = None if busy is None else busy / 100.0 * interval

    notes = []
    if busy is not None and busy < 0:
        notes.append(f"busy negatif ({busy} %) : bruit de compteur TSC")
    if busy is not None and sema is not None and abs(busy + idle + sema - 100.0) > 1.0:
        notes.append(f"busy+idle+sema = {busy + idle + sema:.1f} %, "
                     f"non 100 : fenetre partielle")
    if not pw:
        notes.append("pas de ligne `fifo 5s packets` : draw_ms indisponible")
    if len(fw) < MIN_WINDOWS:
        notes.append(f"seulement {len(fw)} fenetres de 5 s")

    return {
        "path": str(path),
        "window_s": window,
        "n_windows": len(fw),
        "span_s": None if len(fr) < 2 else round(fr[-1] - fr[0], 1),
        "frames": len(fr),
        "interval_src": interval_src,
        "interval_ms": round(interval, 2),
        "fps": round(1000.0 / interval, 2),
        "fifo_busy_pct": busy,
        "famine_ms": None if famine is None else round(famine, 2),
        "fifo_busy_ms": None if busy_ms is None else round(busy_ms, 2),
        "draw_pct": draw_pct,
        "draw_ms": None if draw_ms is None else round(draw_ms, 2),
        "sema_pct": sema,
        "hors_paquets_pct": hors,
        "notes": notes,
    }


# ------------------------------------------------------------------ rendu

ROWS = [
    ("fenetre (s)", "window_s", "{:.0f}"),
    ("fenetres 5 s", "n_windows", "{:d}"),
    ("dividende (images)", "frames", "{:d}"),
    ("intervalle (ms)", "interval_ms", "{:.2f}"),
    ("images/s", "fps", "{:.2f}"),
    ("fifo_busy (%)", "fifo_busy_pct", "{:.1f}"),
    ("fifo_busy (ms)", "fifo_busy_ms", "{:.2f}"),
    ("famine (ms)", "famine_ms", "{:.2f}"),
    ("draw (%)", "draw_pct", "{:.1f}"),
    ("draw (ms)", "draw_ms", "{:.2f}"),
    ("semaphore (%)", "sema_pct", "{:.1f}"),
    ("hors paquets (%)", "hors_paquets_pct", "{:.1f}"),
]


def fmt(v, spec):
    if v is None:
        return "n/a"
    return spec.format(v)


def render(runs):
    a = runs[0]
    b = runs[1] if len(runs) > 1 else None
    la = a.get("label") or Path(a["path"]).name
    lb = (b.get("label") or Path(b["path"]).name) if b else None

    wa = 26
    wb = max(len(la), 10)
    wc = max(len(lb or ""), 10)
    head = f"{'metrique':<{wa}}  {la:>{wb}}"
    if b:
        head += f"  {lb:>{wc}}  {'ecart (B-A)':>12}"
    W = [head, "-" * len(head)]

    for name, key, spec in ROWS:
        line = f"{name:<{wa}}  {fmt(a.get(key), spec):>{wb}}"
        if b:
            line += f"  {fmt(b.get(key), spec):>{wc}}"
            va, vb = a.get(key), b.get(key)
            if isinstance(va, (int, float)) and isinstance(vb, (int, float)):
                line += f"  {vb - va:>+12.2f}"
            else:
                line += f"  {'n/a':>12}"
        W.append(line)

    W.append("")
    W.append("famine_ms = idle% x intervalle ; draw_ms = draw% x intervalle "
             f"(intervalle lu sur `{a['interval_src']}`)")
    if b:
        gain = (b.get("fifo_busy_ms"), a.get("fifo_busy_ms"))
        fa, fb = a.get("famine_ms"), b.get("famine_ms")
        ia, ib = a.get("interval_ms"), b.get("interval_ms")
        if None not in (gain[0], gain[1], fa, fb, ia, ib):
            g = gain[1] - gain[0]
            famine = fb - fa
            frame = ib - ia
            W.append(
                f"compte : le FIFO rend {g:+.2f} ms, la famine prend {famine:+.2f} ms, "
                f"la trame fait {frame:+.2f} ms ({ia:.2f} -> {ib:.2f})")
            W.append("identite : busy + famine = intervalle "
                     f"({gain[0]:.2f}+{fb:.2f}={gain[0] + fb:.2f} contre {ib:.2f})")
            W.append("verdict : " + absorption(g, famine, frame))
    for r in runs:
        for n in r["notes"]:
            W.append(f"note {r.get('label') or Path(r['path']).name} : {n}")
    return "\n".join(W)


def absorption(gain_ms, famine_ms, frame_ms, tol=0.5):
    """Le gain FIFO reapparait-il en famine plutot qu'en trame ?

    `frame = busy + famine` est une identite : un gain rendu au FIFO qui ne
    raccourcit pas la trame est necessairement passe en famine. Le verdict ne
    lit donc que le sens de la trame, et signale le cas ou la famine monte
    plus que le gain (trame plus longue : autre chose a bouge).
    """
    if abs(gain_ms) < 0.3 and abs(famine_ms) < 0.3:
        return "FIFO et famine inchanges"
    if abs(frame_ms) <= tol:
        return "absorbe : le gain FIFO reapparait en famine, trame inchangee"
    if frame_ms < -tol:
        return "non absorbe : le gain survit sur la trame"
    return "trame plus longue : la famine monte plus que le gain FIFO"


# ---------------------------------------------------------------- selftest

def _fake(path, busy, idle, draw, interval_ms, seconds=240.0, t0=0.0):
    """Journal synthetique : images a intervalle fixe, fenetres FIFO de 5 s."""
    out = []
    half = interval_ms / 1000.0 / 2.0
    n = int(seconds / (interval_ms / 1000.0))
    for i in range(n):
        t = t0 + i * interval_ms / 1000.0 + half
        out.append((t, f"I {t:11.6f} [31036] wgpu: submit(frame): enter"))
    t = t0 + 5.0
    while t <= t0 + seconds:
        out.append((t, f"I {t:11.6f} [31036] rsx: fifo 5s: busy {busy:.1f}%, "
                       f"idle {idle:.1f}%, semaphore wait 0.0% (0/s), 204 idle "
                       f"sleeps/s, methods {busy - 2.0:.1f}% (917k/s)"))
        out.append((t + 0.00004, f"I {t + 0.00004:11.6f} [31036] rsx: fifo 5s "
                                 f"packets: draw {draw:.1f}% (0k/s) flip 10.9% "
                                 f"(0k/s) clear 0.6% (0k/s) bulk 0.0% (1k/s) "
                                 f"other 0.1% (14k/s)"))
        out.append((t + 0.00008, f"I {t + 0.00008:11.6f} [31036] rsx: fifo "
                                 f"residu 5s: horspaquets 2.2% boucles 12k/s "
                                 f"vides 9k/s"))
        t += 5.0
    out.sort(key=lambda e: e[0])
    Path(path).write_text("\n".join(l for _, l in out) + "\n", encoding="utf-8")


def selftest():
    fails = []

    def check(name, got, want, tol=0.01):
        ok = got is not None and abs(got - want) <= tol
        print(f"  [{'ok' if ok else 'KO'}] {name}: {got} (attendu {want})")
        if not ok:
            fails.append(name)

    with tempfile.TemporaryDirectory() as tmp:
        # occupé 84 %, intervalle 37,5 ms -> famine 6,00 ms, draw 25,50 ms
        a = Path(tmp) / "stackop.log"
        _fake(a, 84.0, 16.0, 68.0, 37.5)
        # même trame (37,5 ms), FIFO à 77,7 % : la famine prend le gain,
        # 29,14 ms de FIFO + 8,36 ms de famine = 37,50 ms
        b = Path(tmp) / "stackppu.log"
        _fake(b, 77.7, 22.3, 63.3, 37.5)

        ra = read_run(a)
        rb = read_run(b)
        check("busy A", ra["fifo_busy_pct"], 84.0)
        check("famine A", ra["famine_ms"], 6.00)
        check("draw_ms A", ra["draw_ms"], 25.50)
        check("intervalle A", ra["interval_ms"], 37.50)
        check("busy B", rb["fifo_busy_pct"], 77.7)
        check("famine B", rb["famine_ms"], 8.36)
        check("draw_ms B", rb["draw_ms"], 23.74)
        check("ecart famine", rb["famine_ms"] - ra["famine_ms"], 2.36)
        check("identite B", rb["fifo_busy_ms"] + rb["famine_ms"],
              rb["interval_ms"], 0.05)
        ra["label"], rb["label"] = "stackop", "stackppu"
        txt = render([ra, rb])
        ok = "+2.36" in txt and "84.0" in txt and "6.00" in txt
        print(f"  [{'ok' if ok else 'KO'}] tableau comparatif : busy, famine, ecart")
        if not ok:
            fails.append("tableau comparatif")

        # le verdict d'absorption : gain FIFO rendu en famine, ou pas
        for gain, famine, frame, want in ((2.36, 2.36, 0.00, "absorbe"),
                                          (2.00, 0.20, -1.80, "non absorbe"),
                                          (0.10, 0.05, 0.00, "inchanges"),
                                          (2.00, 3.00, 1.00, "plus longue")):
            got = absorption(gain, famine, frame)
            ok = want in got
            print(f"  [{'ok' if ok else 'KO'}] absorption({gain}, {famine}, "
                  f"{frame}) : {got}")
            if not ok:
                fails.append(f"absorption {gain}/{famine}/{frame}")

        # un journal sans ligne FIFO doit lever DataError
        c = Path(tmp) / "vide.log"
        c.write_text("I 1.000000 [1] wgpu: submit(frame): enter\n")
        try:
            read_run(c)
            print("  [KO] journal sans FIFO : aucune erreur")
            fails.append("journal sans FIFO")
        except DataError:
            print("  [ok] journal sans FIFO : DataError")

    print(f"selftest : {'OK' if not fails else str(len(fails)) + ' KO'}")
    return 0 if not fails else 1


# ------------------------------------------------------------------- main

def main(argv=None):
    p = argparse.ArgumentParser(
        description="Lecture de la famine du FIFO RSX (occupation, famine, draw).")
    p.add_argument("logs", nargs="*", help="1 ou 2 ps3base.log a comparer")
    p.add_argument("--window", type=float, default=DEFAULT_WINDOW,
                   help="fenetre finale en secondes (defaut 180)")
    p.add_argument("--label-a", help="nom du premier run dans le tableau")
    p.add_argument("--label-b", help="nom du second run dans le tableau")
    p.add_argument("--json", action="store_true", help="sortie JSON")
    p.add_argument("--selftest", action="store_true",
                   help="deux journaux synthetiques (84 %% / famine 6,00)")
    # `A.log --label-a x B.log` : les options peuvent s'intercaler entre les
    # deux journaux, argparse seul refuse.
    args = (p.parse_intermixed_args(argv) if hasattr(p, "parse_intermixed_args")
            else p.parse_args(argv))

    if args.selftest:
        return selftest()
    if not args.logs:
        p.error("LOG requis (ou --selftest)")
    if len(args.logs) > 2:
        p.error("au plus deux LOG (le premier est la reference, l'ecart = B - A)")

    labels = [args.label_a, args.label_b]
    runs = []
    try:
        for i, log in enumerate(args.logs):
            r = read_run(log, args.window)
            r["label"] = labels[i] if i < len(labels) else None
            runs.append(r)
    except (OSError, DataError) as exc:
        print(f"xbox-fifo-report: {exc}", file=sys.stderr)
        return 1

    if args.json:
        print(json.dumps(runs if len(runs) > 1 else runs[0],
                         ensure_ascii=False, indent=2))
    else:
        print(render(runs))
    return 0


if __name__ == "__main__":
    sys.exit(main())
