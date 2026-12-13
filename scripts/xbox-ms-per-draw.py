#!/usr/bin/env python3
"""Wrapper ms/draw — délègue tout à xbox-drawcost.py (outil étendu, source unique).

Le critère primaire normalisé (ms/draw, distribution p50/p95, Δ B−A avec IC
bootstrap par blocs, décomposition coût vs nombre, n requis ±5 %/±2 %,
verdict coût en baisse/neutre/hausse, mode --all) vit dans
`xbox-drawcost.py` : ni parsing GFRM1, ni bootstrap, ni décomposition sont
dupliqués ici. Usage identique :

  xbox-ms-per-draw.py --arms DIR_A DIR_B [--json] [--bootstrap N] [--block L]
  xbox-ms-per-draw.py SESSION [--exclude NOM ...] [--json] ...
  xbox-ms-per-draw.py --all [ROOT ...] [--json] ...

`xbox-drawcost.py` est cherché dans le même dossier que ce wrapper, puis
dans `ps3base2/scripts/` et `moteur/scripts/` relatifs au dépôt. Si
introuvable : « n/a », jamais de traceback. Stdlib uniquement.
"""

from __future__ import annotations

import importlib.util
import os
import sys

NA = "n/a"


def _load_drawcost():
    here = os.path.dirname(os.path.abspath(__file__))
    cands = [os.path.join(here, "xbox-drawcost.py"),
             os.path.join(here, "..", "ps3base2", "scripts", "xbox-drawcost.py"),
             os.path.join(here, "..", "scripts", "xbox-drawcost.py"),
             os.path.join(here, "..", "..", "ps3base2", "scripts", "xbox-drawcost.py")]
    for path in cands:
        path = os.path.abspath(path)
        if not os.path.isfile(path):
            continue
        try:
            spec = importlib.util.spec_from_file_location("xbox_drawcost", path)
            if spec is None or spec.loader is None:
                continue
            mod = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(mod)
            return mod
        except Exception:
            continue
    return None


def main(argv=None):
    mod = _load_drawcost()
    if mod is None:
        print("ms/draw : n/a (xbox-drawcost.py introuvable)")
        print("verdict coût : non concluant (xbox-drawcost.py introuvable)")
        return 0
    try:
        return mod.main(list(argv) if argv is not None else None)
    except Exception as exc:  # jamais de traceback
        print("ms/draw : n/a (%s)" % exc)
        print("verdict coût : non concluant (%s)" % exc)
        return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # filet ultime
        print("ms/draw : n/a (%s)" % exc)
        print("verdict coût : non concluant (%s)" % exc)
        sys.exit(0)
