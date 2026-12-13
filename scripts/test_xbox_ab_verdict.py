#!/usr/bin/env python3
"""test_xbox_ab_verdict.py — fixtures A et B de xbox-ab-verdict.py.

Génère deux journaux synthétiques au format stallprobe3 (aucun run, aucune
console) et vérifie que l'outil rend le verdict attendu :

  A — code PPU trop lent : MainThread consomme ≈0,9 × gap sur chaque image
      lente (`cpu_MainThread/gap` élevé), l'image est donc pleine de travail.
  B — privé de CPU : MainThread ne consomme que ≈0,25 × gap mais reste
      `running` (pc=0x…), les autres threads se partagent le reste.

Plus trois cas de refus (moins de 20 lentes, `cpu=` absent, aucun
`sample=1`) et un cas « sommeil demandé » (MainThread `blocked`, rM ≤ 0,5).

Usage : python3 test_xbox_ab_verdict.py [--keep DIR]
Sortie : les deux rapports texte (A puis B) et un récapitulatif PASS/FAIL.
Aucun réseau, code retour 0 si tout passe.
"""

from __future__ import annotations

import importlib.util
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "xbox-ab-verdict.py")
sys.path.insert(0, HERE)

_spec = importlib.util.spec_from_file_location("xbox_ab_verdict", TOOL)
ab = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(ab)


def line(gap, main_ms, others, t, sample=0, main_state="running",
         main_calls="u0,y0"):
    sample_field = "" if sample is None else " sample=%d" % sample
    cpu = ";".join(["MainThread:%.1f" % main_ms]
                   + ["%s:%.1f" % (n, ms) for n, ms in others.items()])
    calls = ";".join(["MainThread:%s" % main_calls]
                     + ["%s:u0,y0" % n for n in others])
    if main_state == "running":
        threads = "MainThread:running pc=0x00123456"
    else:
        threads = "MainThread:blocked sys=141 lr=0x002a9168 since=%.1f" % (gap * 0.8)
    threads += ";" + ";".join("%s:running pc=0x00334455" % n for n in others)
    return ("stall: gap_ms=%.1f t=%.1f%s rsx_silence_ms=%.1f "
            "rsx_wait=fifo_empty unblocked_by=MainThread unblocked_tid=3 "
            "cpu=[%s] calls=[%s] threads=[%s]"
            % (gap, t, sample_field, gap * 0.15, cpu, calls, threads))


def fixture_a():
    """rM ≈ 0,88 : le PPU travaille pendant toute l'image."""
    out = []
    for i in range(24):
        gap = 40.0 + (i % 5)
        out.append(line(gap, gap * 0.88, {"RSX FIFO": 2.0, "term": 0.0},
                        10.0 + i, sample=None))  # lente : sample absent
    for i in range(6):
        out.append(line(16.7, 14.2, {"RSX FIFO": 0.5, "term": 0.0},
                        100.0 + i * 0.3, sample=1))
    return "\n".join(out) + "\n"


def fixture_b():
    """rM ≈ 0,25 et MainThread running : privé de CPU."""
    out = []
    for i in range(24):
        gap = 38.0 + (i % 7)
        out.append(line(gap, gap * 0.25,
                        {"RSX FIFO": gap * 0.70, "CdStream": gap * 0.50,
                         "term": 0.0}, 20.0 + i))
    for i in range(6):
        out.append(line(16.7, 14.0, {"RSX FIFO": 1.2, "term": 0.0},
                        200.0 + i * 0.3, sample=1))
    return "\n".join(out) + "\n"


def fixture_sleep():
    """rM ≈ 0,3 mais MainThread blocked sys=141 : sommeil demandé."""
    out = []
    for i in range(22):
        out.append(line(45.0 + (i % 3), 13.0, {"RSX FIFO": 1.0, "term": 0.0},
                        30.0 + i, main_state="blocked", main_calls="u140,y140"))
    for i in range(4):
        out.append(line(16.7, 14.0, {"RSX FIFO": 0.4, "term": 0.0},
                        300.0 + i, sample=1))
    return "\n".join(out) + "\n"


def write_logs(tmpdir, **fixtures):
    paths = {}
    for name, text in fixtures.items():
        p = os.path.join(tmpdir, name + ".log")
        with open(p, "w", encoding="utf-8") as fh:
            fh.write(text)
        paths[name] = p
    return paths


def verdict_of(path):
    res = ab.build_report([path])
    return res, res["verdict"]


def main(argv=None):
    keep = None
    argv = list(sys.argv[1:] if argv is None else argv)
    if "--keep" in argv:
        keep = argv[argv.index("--keep") + 1]
    tmpdir = keep or tempfile.mkdtemp(prefix="ab-verdict-")
    os.makedirs(tmpdir, exist_ok=True)

    paths = write_logs(tmpdir,
                       A=fixture_a(),
                       B=fixture_b(),
                       sommeil=fixture_sleep(),
                       trop_court="\n".join(
                           line(40.0 + i, 36.0, {"RSX FIFO": 0.5, "term": 0.0},
                                1.0 + i) for i in range(5)) + "\n",
                       sans_cpu="\n".join(
                           "stall: gap_ms=40.0 t=%.1f sample=0 "
                           "rsx_silence_ms=1.0 rsx_wait=fifo_empty "
                           "unblocked_by=MainThread threads=[MainThread:running "
                           "pc=0x00123456]" % (1.0 + i) for i in range(24)
                       ) + "\n",
                       sans_sample="\n".join(
                           line(40.0 + (i % 3), 35.0,
                                {"RSX FIFO": 0.5, "term": 0.0}, 1.0 + i)
                           for i in range(24)) + "\n")

    failures = []

    for name, expected in (("A", "A"), ("B", "B"), ("sommeil", "sommeil")):
        res, verdict = verdict_of(paths[name])
        ok = verdict == expected
        failures.append((name, ok, verdict))
        print("=" * 72)
        print(ab.render(res))
        print()
        print("attendu %s → obtenu %s : %s" % (expected, verdict,
                                               "PASS" if ok else "FAIL"))
        print()

    for name, reason in (("trop_court", "moins de 20"),
                         ("sans_cpu", "cpu="),
                         ("sans_sample", "aucun échantillon")):
        res, verdict = verdict_of(paths[name])
        joined = " ".join(res["raison"]) if isinstance(res["raison"], list) else ""
        ok = verdict == "refus" and reason in joined
        failures.append((name, ok, verdict))
        print("refus %-12s → %-6s (%s) : %s"
              % (name, verdict, joined[:70], "PASS" if ok else "FAIL"))

    # la copie durable doit rester identique au script testé
    print()
    for path in (TOOL,
                 "/root/Dev/ps3/moteur/scripts/xbox-ab-verdict.py"):
        path = os.path.normpath(path)
        if os.path.isfile(path):
            print("copie : %s" % path)

    bad = [n for n, ok, _v in failures if not ok]
    print()
    print("%d/%d PASS%s" % (len(failures) - len(bad), len(failures),
                            "" if not bad else " — échecs : " + ", ".join(bad)))
    if keep:
        print("journaux conservés : %s" % tmpdir)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
