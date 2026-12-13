#!/usr/bin/env python3
"""Traduit une adresse PPU en `module/fonction` depuis out-gta/ppu.

Usage :
  xbox-fn-map.py [ADRESSE ...] [--file FICHIER | --stdin] [--json]
                 [--ranges] [--verify] [--symbols-out FICHIER] [--strict]

Entrées acceptées, dans l'ordre du fichier :
  - une liste d'adresses, `0x001a6f4` (ou `1a6f4`) ;
  - des lignes `ppuprof: … top=0xADDR:part,…` et `ppuprof: pairs=a->b:part`
    (seules les adresses sont lues, jamais les parts) ;
  - du texte libre : tout jeton `0x…` (5 à 8 chiffres hexa) est pris.

Index. Chaque fonction est définie dans `out-gta/ppu/<module>_NNN.cpp`
(`void f_<8hex>(ppu::Context&, uint8_t*)`), donc le NOM DU FICHIER donne le
module : `gta_053.cpp` → gta, `liblv2_000.cpp` → liblv2. Les plages sont
celles de `images[]` (table.cpp), recoupées avec `layout.txt` ; `--verify`
compte les désaccords fichier/plage (attendu : 0 sur 22 703).

Une adresse n'est pas forcément une entrée de fonction : c'est un PC
échantillonné (`0x550b34`, `0x2dc20c`). On rend donc la fonction qui la
CONTIENT (plus grande entrée ≤ adresse, dans la même image) avec son offset
`+0x…`, plus le fichier, qui est la réponse demandée.

Sortie, une ligne par adresse :
  0x00550b34  gta/f_00550480+0x6b4   gta_053.cpp
  0x00123456  inconnu                hors plages (gta 0x10200-0x6fdb5c, …)
Les inconnues sont comptées ; `--strict` sort en 1 s'il y en a une.
`--symbols-out` écrit `0xADDR module/f_x` pour `xbox-ppuprof-report --symbols`.

Stdlib uniquement. Lecture seule, aucun build, aucun run, aucune console.
"""

from __future__ import annotations

import argparse
import bisect
import glob
import json
import os
import re
import sys

DEF = re.compile(r"^(?:void|static void) f_([0-9a-f]{8})"
                 r"\(ppu::Context& ctx, uint8_t\* base\) \{$")
RE_ADDR = re.compile(r"0x([0-9a-fA-F]{1,16})")
RE_BARE = re.compile(r"(?<![0-9A-Za-z_])([0-9a-fA-F]{5,8})(?![0-9A-Za-z_])")
RE_IMG = re.compile(r'\{"([^"]+)", "[^"]*", (?:true|false), '
                    r'0x([0-9a-fA-F]+), 0x([0-9a-fA-F]+),')
RUNTIME_MIN = 0xFFFF0000
RODATA_HINT = 0x1000      # offset au-delà duquel on doute du .text


def addr_key(value):
    """Adresse telle qu'on l'écrit à la main : 0x1a6f4, 0x550b34."""
    return "0x%x" % value


def find_ppu(explicit=None):
    """Dossier out-gta/ppu : --ppu, puis ./out-gta/ppu, ./ps3base2/…, ../…"""
    if explicit:
        return explicit
    here = os.path.dirname(os.path.abspath(__file__))
    for cand in ("out-gta/ppu",
                 os.path.join(os.getcwd(), "out-gta/ppu"),
                 os.path.join(os.getcwd(), "ps3base2", "out-gta", "ppu"),
                 os.path.join(here, "..", "out-gta", "ppu")):
        if os.path.isdir(cand):
            return os.path.normpath(cand)
    raise SystemExit("erreur : out-gta/ppu introuvable (donner --ppu DIR)")


def scan(ppu_dir):
    """→ fonctions {addr: (module, fichier)}, plages [(module, min, max)]."""
    funcs = {}
    files = sorted(glob.glob(os.path.join(ppu_dir, "*.cpp")))
    if not files:
        raise SystemExit("erreur : aucun .cpp dans %s" % ppu_dir)
    for path in files:
        base = os.path.basename(path)
        module = base.rsplit("_", 1)[0]
        if module == "table" or not base[:-4].rsplit("_", 1)[-1].isdigit():
            continue
        with open(path, encoding="utf-8", errors="replace") as fh:
            for line in fh:
                if not (line.startswith("void f_") or
                        line.startswith("static void f_")):
                    continue
                m = DEF.match(line)
                if m:
                    funcs[int(m.group(1), 16)] = (module, base)
    ranges = []
    table = os.path.join(ppu_dir, "table.cpp")
    if os.path.isfile(table):
        with open(table, encoding="utf-8", errors="replace") as fh:
            for line in fh:
                m = RE_IMG.search(line)
                if m:
                    ranges.append((m.group(1), int(m.group(2), 16),
                                   int(m.group(3), 16)))
    if not ranges:  # repli : layout.txt, ou min/max observés par module
        layout = os.path.join(ppu_dir, "layout.txt")
        if os.path.isfile(layout):
            with open(layout, encoding="utf-8") as fh:
                for line in fh:
                    parts = line.split()
                    if len(parts) == 3:
                        ranges.append((parts[0], int(parts[1], 16),
                                       int(parts[2], 16)))
        else:
            seen = {}
            for addr, (module, _) in funcs.items():
                lo, hi = seen.get(module, (addr, addr))
                seen[module] = (min(lo, addr), max(hi, addr))
            ranges = [(m, lo, hi) for m, (lo, hi) in seen.items()]
    ranges.sort(key=lambda r: r[1])
    return funcs, ranges


def image_of(ranges, value):
    """Plage contenant l'adresse, ou None."""
    lo, hi = 0, len(ranges) - 1
    while lo <= hi:
        mid = (lo + hi) // 2
        name, start, end = ranges[mid]
        if value < start:
            hi = mid - 1
        elif value > end:
            lo = mid + 1
        else:
            return ranges[mid]
    return None


class Map:
    def __init__(self, ppu_dir):
        self.ppu = ppu_dir
        self.funcs, self.ranges = scan(ppu_dir)
        self.entries = sorted(self.funcs)
        self.per_image = {}
        for addr in self.entries:
            module = self.funcs[addr][0]
            self.per_image.setdefault(module, []).append(addr)

    def lookup(self, value):
        """→ dict module, entry, offset, file, known, reason."""
        img = image_of(self.ranges, value)
        if img is None:
            if value >= RUNTIME_MIN:
                return {"addr": value, "known": True, "module": "runtime",
                        "entry": None, "offset": None, "file": None,
                        "reason": "helper hôte >= 0xffff0000, pas de f_*"}
            return {"addr": value, "known": False, "module": None,
                    "entry": None, "offset": None, "file": None,
                    "reason": "hors des %d images liftées" % len(self.ranges)}
        module, start, end = img
        side = self.per_image.get(module, [])
        i = bisect.bisect_right(side, value) - 1
        if i < 0:
            return {"addr": value, "known": False, "module": module,
                    "entry": None, "offset": None, "file": None,
                    "reason": "avant la 1re fonction de %s (%s)"
                              % (module, addr_key(side[0] if side else start))}
        entry = side[i]
        offset = value - entry
        note = None
        if offset > RODATA_HINT:
            note = ("offset > %#x : probablement hors .text (données/rodata)"
                    % RODATA_HINT)
        return {"addr": value, "known": True, "module": module,
                "entry": entry, "offset": offset,
                "file": self.funcs[entry][1], "reason": note}

    def label(self, hit):
        if hit["module"] is None:
            return "inconnu"
        if hit["entry"] is None:
            return hit["module"]
        text = "%s/f_%08x" % (hit["module"], hit["entry"])
        if hit["offset"]:
            text += "+0x%x" % hit["offset"]
        return text


def extract(text):
    """Adresses d'un texte, dans l'ordre, dédoublonnées."""
    out, seen = [], set()

    def add(value):
        if value not in seen:
            seen.add(value)
            out.append(value)

    for line in text.splitlines():
        if "ppuprof:" in line:
            for tok in RE_ADDR.findall(line):
                add(int(tok, 16))
            continue
        found = RE_ADDR.findall(line)
        if found:
            for tok in found:
                add(int(tok, 16))
        else:
            for tok in RE_BARE.findall(line.split("#", 1)[0]):
                add(int(tok, 16))
    return out


def read_input(args):
    if args.file:
        try:
            with open(args.file, encoding="utf-8", errors="replace") as fh:
                return fh.read()
        except OSError as exc:
            raise SystemExit("erreur : lecture %s : %s" % (args.file, exc))
    if args.stdin or not sys.stdin.isatty():
        return sys.stdin.read()
    return ""


def verify(fnmap):
    """Désaccords entre module du fichier et plage de l'image."""
    bad = []
    for addr in fnmap.entries:
        module, base = fnmap.funcs[addr]
        img = image_of(fnmap.ranges, addr)
        if img is None or img[0] != module:
            bad.append({"addr": addr, "file": base, "module": module,
                        "range": img[0] if img else None})
    return bad


def module_rows(fnmap):
    """Table par module : nb de fonctions, 1re entrée, fin .text, plage."""
    rows = []
    for module, start, end in fnmap.ranges:
        side = fnmap.per_image.get(module, [])
        rows.append({
            "module": module, "functions": len(side),
            "first": side[0] if side else None,
            "last": side[-1] if side else None,
            "min": start, "max": end,
            "orphans": len([a for a in fnmap.entries
                            if fnmap.funcs[a][0] == module and
                            not (start <= a <= end)]),
        })
    return rows


def render_text(results, hits):
    lines = []
    width = max([len(r["key"]) for r in results] + [1])
    for res, hit in zip(results, hits):
        tail = hit["file"] or hit["reason"] or ""
        lines.append("%-*s  %-34s  %s"
                     % (width, res["key"], res["label"], tail))
    return "\n".join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Adresse PPU → module/fonction (index out-gta/ppu).")
    parser.add_argument("addresses", nargs="*", metavar="ADRESSE",
                        help="0x001a6f4, 1a6f4, ou une ligne ppuprof:")
    parser.add_argument("--ppu", metavar="DIR", help="dossier out-gta/ppu")
    parser.add_argument("--file", metavar="FICHIER",
                        help="lire les adresses dans un journal (- = stdin)")
    parser.add_argument("--stdin", action="store_true",
                        help="lire stdin même si ce n'est pas un pipe")
    parser.add_argument("--json", action="store_true", help="sortie JSON")
    parser.add_argument("--ranges", action="store_true",
                        help="table des plages par module, puis sortie")
    parser.add_argument("--verify", action="store_true",
                        help="compter les désaccords fichier/plage")
    parser.add_argument("--symbols-out", metavar="FICHIER",
                        help="écrire `0xADDR module/f_x` (pour --symbols)")
    parser.add_argument("--strict", action="store_true",
                        help="code 1 si une adresse est inconnue")
    args = parser.parse_args(argv)

    fnmap = Map(find_ppu(args.ppu))

    if args.ranges:
        rows = module_rows(fnmap)
        if args.json:
            print(json.dumps({"ppu": fnmap.ppu, "ranges": rows,
                              "entries": len(fnmap.entries)},
                             ensure_ascii=False, indent=1))
        else:
            print("%-13s %6s  %-11s %-11s %s"
                  % ("module", "fonct.", "1re fonction", "fin .text",
                     "plage de l'image"))
            for row in rows:
                print("%-13s %6d  %-11s %-11s %s-%s"
                      % (row["module"], row["functions"],
                         addr_key(row["first"]) if row["first"] else "-",
                         addr_key(row["last"]) if row["last"] else "-",
                         addr_key(row["min"]), addr_key(row["max"])))
            print("total %d fonctions, %d images"
                  % (len(fnmap.entries), len(fnmap.ranges)))
        return 0

    text = " ".join(args.addresses) + "\n" + read_input(args)
    addrs = extract(text)
    if not addrs:
        parser.error("aucune adresse lue (ADRESSE, --file ou stdin)")

    results, hits = [], []
    for value in addrs:
        hit = fnmap.lookup(value)
        hits.append(hit)
        results.append({"key": addr_key(value), "label": fnmap.label(hit),
                        "addr": value, **{k: v for k, v in hit.items()
                                          if k != "addr"}})

    unknown = [res for res in results if not res["known"]]
    if args.json:
        print(json.dumps({"ppu": fnmap.ppu, "results": results,
                          "unknown": len(unknown)},
                         ensure_ascii=False, indent=1))
    else:
        print(render_text(results, hits))
        if unknown:
            print("inconnues : %d/%d — %s"
                  % (len(unknown), len(results),
                     ", ".join(res["key"] for res in unknown)),
                  file=sys.stderr)

    if args.symbols_out:
        try:
            with open(args.symbols_out, "w", encoding="utf-8") as fh:
                for res, hit in zip(results, hits):
                    if hit["known"]:
                        fh.write("%s %s\n" % (res["key"], res["label"]))
        except OSError as exc:
            print("erreur : écriture %s : %s" % (args.symbols_out, exc),
                  file=sys.stderr)
            return 2

    if args.verify:
        bad = verify(fnmap)
        print("verify : %d fonction(s), %d désaccord(s) fichier/plage"
              % (len(fnmap.entries), len(bad)), file=sys.stderr)
        for item in bad[:10]:
            print("  %s %s fichier=%s plage=%s"
                  % (addr_key(item["addr"]), item["file"], item["module"],
                     item["range"]), file=sys.stderr)

    return 1 if (args.strict and unknown) else 0


if __name__ == "__main__":
    sys.exit(main())
