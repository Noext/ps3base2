#!/usr/bin/env python3
"""xbox-usleep-report.py — dépouille les lignes `usleep:` de la sonde usleepprobe2.

Répond en une commande à : « le jeu dort-il trop, ou notre usleep dort-il
plus que demandé ? »

Entrée : un journal contenant des lignes

  usleep: lr=0x0001a71c thr=term n=1234 req_med_us=1000 got_med_us=1120 over_med_us=120 over_max_us=4200

et la ligne de totaux

  usleep: total n=… req_sum_us=… got_sum_us=… over_sum_us=…

Agrégation par `(thr, lr)` : les médianes de plusieurs lignes d'une même clé
sont moyennées pondérées par `n` (les lignes sont des instantanés partiels,
pas des échantillons à recompter) ; `n`, `req_med_us * n`, `got_med_us * n`
et `over_med_us * n` sont sommés, `over_max_us` prend le max. Si `over_med_us`
manque, il est dérivé en `got_med_us − req_med_us` (signalé).

Tableau trié par surcoût cumulé décroissant (`over_med_us * n`, en ms), top 10
par défaut : thread / lr / n / req_med / got_med / over_med / over_max /
surcoût cumulé. Les totaux de la sonde sont affichés dessous, avec le ratio
global `got_sum / req_sum`.

Verdict :
  - `usleep honore la demande, le jeu dort trop` si le pire ratio par entrée
    ≤ 1,1 ET la médiane des `over_med_us` (une valeur par entrée) ≤ 100 µs ;
  - `notre usleep dort plus que demandé` si le pire ratio par entrée > 1,3 ;
  - `mixte` sinon.
Le ratio de verdict est le **pire ratio par entrée** (max), pas le ratio
global : une seule entrée à 1,4 (ex. `term` req 1000 / got 1400) suffit à
accuser notre usleep, alors que des sommeils longs diluent le ratio global.

Aucune conclusion (`indéterminé`, exit 3) si < 3 entrées distinctes, si la
ligne de totaux manque (ou si `req_sum_us` / `got_sum_us` manquent), ou si
aucune ligne `usleep:` n'est trouvée. Stdlib uniquement, lecture seule,
aucun accès console.
"""
from __future__ import annotations

import argparse
import json
import re
import statistics
import sys
from pathlib import Path

RE_LINE = re.compile(r"usleep:\s*(.*)$")
RE_KV = re.compile(r"([A-Za-z_]\w*)=([^\s]+)")

MIN_ENTRIES = 3          # en dessous : aucune conclusion
QUIET_OVER_US = 100.0    # over_med médian toléré pour « le jeu dort trop »
GAME_RATIO = 1.10        # got/req ≤ 1,1 ⇒ la demande est honorée
OUR_RATIO = 1.30         # got/req > 1,3 ⇒ notre usleep dort plus que demandé
TOTAL_FIELDS = ("n", "req_sum_us", "got_sum_us", "over_sum_us")

VERDICT_GAME = "usleep honore la demande, le jeu dort trop"
VERDICT_OUR = "notre usleep dort plus que demandé"
VERDICT_MIXED = "mixte"
VERDICT_NA = "indéterminé"


def num(kv, key):
    """Entier/float de kv[key], ou None (accepte 0x… pour n, pas pour les µs)."""
    if key not in kv:
        return None
    raw = kv[key]
    try:
        if raw.lower().startswith("0x"):
            return int(raw, 16)
        return float(raw)
    except ValueError:
        return None


def parse_lines(text, source):
    entries = []
    total = None
    unparsed = 0
    for lineno, line in enumerate(text.splitlines(), 1):
        m = RE_LINE.search(line)
        if not m:
            continue
        kv = dict(RE_KV.findall(m.group(1)))
        if m.group(1).startswith("total"):
            got = {k: num(kv, k) for k in TOTAL_FIELDS}
            if got["n"] is None or got["req_sum_us"] is None or got["got_sum_us"] is None:
                unparsed += 1
                continue
            total = {"n": got["n"], "req_sum_us": got["req_sum_us"],
                     "got_sum_us": got["got_sum_us"],
                     "over_sum_us": got["over_sum_us"],
                     "source": source, "line": lineno}
            continue
        thr, lr = kv.get("thr"), kv.get("lr")
        n = num(kv, "n")
        req = num(kv, "req_med_us")
        got = num(kv, "got_med_us")
        if not thr or not lr or n is None or req is None or got is None or n <= 0:
            unparsed += 1
            continue
        over = num(kv, "over_med_us")
        if over is None:
            over = max(0.0, got - req)
        over_max = num(kv, "over_max_us")
        entries.append({
            "thr": thr, "lr": lr, "n": n, "req": req, "got": got,
            "over": over, "over_max": over_max,
            "source": source, "line": lineno,
        })
    return entries, total, unparsed


def aggregate(entries):
    agg = {}
    for e in entries:
        key = (e["thr"], e["lr"])
        a = agg.get(key)
        if a is None:
            a = agg[key] = {"thr": e["thr"], "lr": e["lr"], "n": 0.0,
                            "wreq": 0.0, "wgot": 0.0, "wover": 0.0,
                            "over_max": None, "lines": 0}
        a["n"] += e["n"]
        a["wreq"] += e["req"] * e["n"]
        a["wgot"] += e["got"] * e["n"]
        a["wover"] += e["over"] * e["n"]
        a["lines"] += 1
        if e["over_max"] is not None:
            a["over_max"] = e["over_max"] if a["over_max"] is None else max(a["over_max"], e["over_max"])
    rows = []
    for a in agg.values():
        n = a["n"] or 1.0
        rows.append({
            "thr": a["thr"], "lr": a["lr"], "n": int(a["n"]),
            "req_med": a["wreq"] / n, "got_med": a["wgot"] / n,
            "over_med": a["wover"] / n,
            "over_max": a["over_max"],
            "ratio": (a["wgot"] / a["wreq"]) if a["wreq"] > 0 else None,
            "cost_ms": a["wover"] / 1000.0,
            "lines": a["lines"],
        })
    rows.sort(key=lambda r: (-r["cost_ms"], -r["n"], r["thr"], r["lr"]))
    return rows


def fmt(v, nd=0):
    if v is None:
        return "n/a"
    return f"{v:.{nd}f}"


def ratio_text(r):
    return "n/a" if r is None else f"{r:.3f}"


def verdict_of(rows, total):
    """(label, raisons, exit) — voir docstring du module."""
    reasons = []
    if total is None:
        return VERDICT_NA, ["ligne de totaux absente"], 3
    if total["n"] is None or total["n"] <= 0:
        return VERDICT_NA, ["totaux vides (n ≤ 0)"], 3
    if len(rows) < MIN_ENTRIES:
        reasons.append(f"{len(rows)} entrée(s) distincte(s) < {MIN_ENTRIES}")
        return VERDICT_NA, reasons, 3
    if total["req_sum_us"] <= 0:
        return VERDICT_NA, ["req_sum_us nul dans les totaux"], 3
    ratios = [r["ratio"] for r in rows if r["ratio"] is not None]
    if not ratios:
        return VERDICT_NA, ["aucune entrée avec req_med_us > 0"], 3
    worst = max(rows, key=lambda r: (r["ratio"] if r["ratio"] is not None else -1))
    med_over = statistics.median(r["over_med"] for r in rows)
    reasons.append("pire ratio par entrée = %s (thr=%s lr=%s, req_med=%s, got_med=%s)"
                   % (ratio_text(worst["ratio"]), worst["thr"], worst["lr"],
                      fmt(worst["req_med"]), fmt(worst["got_med"])))
    reasons.append("over_med médian = %s µs (seuil %s)" % (fmt(med_over), fmt(QUIET_OVER_US)))
    if worst["ratio"] is not None and worst["ratio"] > OUR_RATIO:
        return VERDICT_OUR, reasons, 0
    if worst["ratio"] is not None and worst["ratio"] <= GAME_RATIO and med_over <= QUIET_OVER_US:
        return VERDICT_GAME, reasons, 0
    return VERDICT_MIXED, reasons, 0


def report(rows, total, unparsed, top, as_json):
    label, reasons, rc = verdict_of(rows, total)
    ratio_global = None
    if total is not None and total["req_sum_us"]:
        ratio_global = total["got_sum_us"] / total["req_sum_us"]
    if as_json:
        print(json.dumps({
            "entries": rows,
            "totals": total,
            "ratio_global": ratio_global,
            "unparsed": unparsed,
            "verdict": label,
            "reasons": reasons,
        }, indent=1))
        return rc
    if not rows:
        print("aucune ligne `usleep:` exploitable — la sonde n'a rien vu (ou pas le bon format)")
        print(f"verdict : {label}")
        return rc
    print(f"{'thread':16s} {'lr':12s} {'n':>8s} {'req_med':>9s} {'got_med':>9s} "
          f"{'over_med':>9s} {'over_max':>9s} {'surcoût ms':>11s}")
    for r in rows[:top]:
        print(f"{r['thr'][:16]:16s} {r['lr'][:12]:12s} {r['n']:8d} "
              f"{fmt(r['req_med']):>9s} {fmt(r['got_med']):>9s} "
              f"{fmt(r['over_med']):>9s} {fmt(r['over_max']):>9s} "
              f"{r['cost_ms']:11.1f}")
    if len(rows) > top:
        print(f"… {len(rows) - top} autre(s) entrée(s)")
    print()
    if total is None:
        print("totaux : ABSENTS (ligne `usleep: total …` non trouvée)")
    else:
        over_sum = total["over_sum_us"]
        over_txt = "n/a" if over_sum is None else f"{over_sum:.0f} µs ({over_sum / 1000.0:.1f} ms)"
        print(f"totaux : n={int(total['n'])} req_sum={total['req_sum_us']:.0f} µs "
              f"got_sum={total['got_sum_us']:.0f} µs over_sum={over_txt}")
        print(f"ratio global got_sum/req_sum = {ratio_text(ratio_global)}")
        n_entries = sum(r["n"] for r in rows)
        if n_entries and abs(n_entries - total["n"]) > max(1.0, 0.01 * total["n"]):
            print(f"AVERTISSEMENT : Σn des entrées = {n_entries} ≠ n des totaux = {int(total['n'])}")
    if unparsed:
        print(f"AVERTISSEMENT : {unparsed} ligne(s) `usleep:` incomplète(s) ignorée(s)")
    print()
    print(f"verdict : {label}")
    for reason in reasons:
        print(f"  - {reason}")
    return rc


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log", nargs="+", type=Path, help="journal(s) contenant les lignes usleep:")
    ap.add_argument("--top", type=int, default=10)
    ap.add_argument("--json", action="store_true")
    a = ap.parse_args()
    entries, total, unparsed, rc_io = [], None, 0, 0
    for path in a.log:
        if not path.exists():
            print(f"absent : {path}", file=sys.stderr)
            rc_io = 1
            continue
        try:
            text = path.read_text(errors="replace")
        except OSError as exc:
            print(f"illisible : {path} ({exc})", file=sys.stderr)
            rc_io = 1
            continue
        e, t, u = parse_lines(text, str(path))
        entries += e
        unparsed += u
        if t is not None:
            if total is None:
                total = dict(t)
            else:
                total["n"] += t["n"]
                total["req_sum_us"] += t["req_sum_us"]
                total["got_sum_us"] += t["got_sum_us"]
                if total["over_sum_us"] is not None and t["over_sum_us"] is not None:
                    total["over_sum_us"] += t["over_sum_us"]
                else:
                    total["over_sum_us"] = None
    rows = aggregate(entries)
    rc = report(rows, total, unparsed, max(1, a.top), a.json)
    return rc_io or rc


if __name__ == "__main__":
    raise SystemExit(main())
