#!/usr/bin/env python3
"""xbox-stall-report.py — agrège les lignes `stall:` d'un journal de run Xbox.

Entrée : un ps3base.log (ou un artefact forge binaire, lu comme du texte) contenant
des lignes de la forme :

  stall: gap_ms=87.4 t=153.2 rsx_silence_ms=22.1 rsx_silence_at=141.3 rsx_wait=fifo_empty
         threads=[MainThread:blocked sys=43 lr=0x1f2a since=48.2; CdStream:running pc=0x....]
         unblocked_by=MainThread

Sortie : tableau « cause de blocage → nombre de spikes → ms cumulées » (top N),
plus la liste des p50/p95/max des images signalées et trois lignes brutes.

Une « cause » est dérivée, par ordre de priorité :
  1. le thread bloqué le plus long (nom + syscall) si un thread PPU est `blocked` ;
  2. sinon `rsx_wait` (fifo_empty / sema_wait / put / get) ;
  3. sinon `running_silence` (le RSX n'attend rien de nommable).

Aucune dépendance externe. Aucun accès console.
"""
from __future__ import annotations

import argparse
import json
import re
import statistics
import sys
from collections import defaultdict
from pathlib import Path

RE_STALL = re.compile(r"stall:\s*(.*)$")
KV = re.compile(r"(\w+)=([^\s]+)")
RE_THREAD = re.compile(r"([\w.\-]+):(blocked|running)(?:[^;]*)")

def parse_threads(raw: str):
    out = []
    for m in RE_THREAD.finditer(raw):
        name, state = m.group(1), m.group(2)
        seg = raw[m.start():]
        seg = seg.split(";")[0]
        syscall = re.search(r"sys=(\d+)", seg)
        lr = re.search(r"lr=(0x[0-9a-fA-F]+)", seg)
        since = re.search(r"since=([0-9.]+)", seg)
        pc = re.search(r"pc=(0x[0-9a-fA-F]+)", seg)
        out.append({
            "name": name, "state": state,
            "syscall": int(syscall.group(1)) if syscall else None,
            "lr": lr.group(1) if lr else None,
            "since_ms": float(since.group(1)) if since else None,
            "pc": pc.group(1) if pc else None,
        })
    return out

def cause_of(ev):
    blocked = [t for t in ev["threads"] if t["state"] == "blocked"]
    if blocked:
        worst = max(blocked, key=lambda t: t["since_ms"] or 0.0)
        sysno = f" sys={worst['syscall']}" if worst["syscall"] is not None else ""
        return f"thread {worst['name']} bloqué{sysno}"
    if ev.get("rsx_wait"):
        return f"RSX {ev['rsx_wait']}"
    if ev.get("unblocked_by"):
        return f"débloqué par {ev['unblocked_by']}"
    return "silence RSX sans cause nommée"

def parse_log(path: Path):
    events = []
    text = path.read_text(errors="replace")
    for line in text.splitlines():
        m = RE_STALL.search(line)
        if not m:
            continue
        body = m.group(1)
        # threads=[...] peut contenir des espaces : on l'extrait AVANT le parse
        # clé=valeur, qui s'arrête au premier espace.
        threads_raw = ""
        tm = re.search(r"threads=\[([^\]]*)\]", body)
        if tm:
            threads_raw = tm.group(1)
            body = body[:tm.start()] + body[tm.end():]
        kv = dict(KV.findall(body))
        kv["threads"] = threads_raw
        ev = {
            "gap_ms": float(kv["gap_ms"]) if "gap_ms" in kv else None,
            "t": float(kv["t"]) if "t" in kv else None,
            "rsx_silence_ms": float(kv["rsx_silence_ms"]) if "rsx_silence_ms" in kv else None,
            "rsx_silence_at": float(kv["rsx_silence_at"]) if "rsx_silence_at" in kv else None,
            "rsx_wait": kv.get("rsx_wait"),
            "unblocked_by": kv.get("unblocked_by"),
            "threads": parse_threads(kv.get("threads", "")),
            "raw": line.strip(),
        }
        ev["cause"] = cause_of(ev)
        events.append(ev)
    return events

def report(events, top=5):
    if not events:
        print("aucune ligne `stall:` — la sonde n'a rien vu (ou n'était pas active)")
        return 1
    gaps = [e["gap_ms"] for e in events if e["gap_ms"] is not None]
    agg = defaultdict(lambda: {"n": 0, "ms": 0.0})
    for e in events:
        a = agg[e["cause"]]
        a["n"] += 1
        a["ms"] += e["gap_ms"] or 0.0
    rows = sorted(agg.items(), key=lambda kv: (-kv[1]["ms"], -kv[1]["n"]))
    print(f"images > 50 ms signalées : {len(events)}")
    if gaps:
        gaps_sorted = sorted(gaps)
        p = lambda q: gaps_sorted[min(len(gaps_sorted) - 1, int(q * len(gaps_sorted)))]
        print(f"gap p50={statistics.median(gaps):.1f} p90={p(0.90):.1f} max={max(gaps):.1f} ms")
    print()
    print(f"{'cause de blocage':52s} {'spikes':>7s} {'ms cumulées':>12s}")
    for cause, a in rows[:top]:
        print(f"{cause[:52]:52s} {a['n']:7d} {a['ms']:12.1f}")
    print()
    print("preuves (3 lignes brutes) :")
    for e in events[:3]:
        print(" ", e["raw"])
    return 0

def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("log", nargs="+", type=Path)
    ap.add_argument("--top", type=int, default=5)
    ap.add_argument("--json", action="store_true")
    a = ap.parse_args()
    rc = 0
    for p in a.log:
        if not p.exists():
            print(f"absent: {p}", file=sys.stderr)
            rc = 2
            continue
        ev = parse_log(p)
        if a.json:
            agg = defaultdict(lambda: {"n": 0, "ms": 0.0})
            for e in ev:
                agg[e["cause"]]["n"] += 1
                agg[e["cause"]]["ms"] += e["gap_ms"] or 0.0
            print(json.dumps({"file": str(p), "events": len(ev),
                              "causes": sorted(({"cause": k, **v} for k, v in agg.items()),
                                               key=lambda x: -x["ms"])[:a.top]}, indent=1))
        else:
            print(f"== {p}")
            rc |= report(ev, a.top)
    return rc

if __name__ == "__main__":
    raise SystemExit(main())
