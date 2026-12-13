#!/usr/bin/env python3
"""Dépouillement des lignes `ppuprof:` émises par la DLL ppuprof-1900.

Usage :
  xbox-ppuprof-report.py [FICHIER ...] [--json] [--top N] [--pairs N]
                         [--symbols FICHIER] [--module-map FICHIER] [--stdin]

Sans FICHIER (ou avec `-`), lit stdin. Le run émet une ligne toutes les
60 s, sur deux formes (elles peuvent coexister ou alterner) :
  ppuprof: samples=12345 inv_pure=71.2 syscall=28.8 \
top=0x001a71c:12.3,0x002a9168:9.7,...
  ppuprof: pairs=0x3000abcd->0x001a71c:8.4,0x001a71c->0x002a9168:5.1,...

Agrégation : chaque part est une part de SA fenêtre ; la part moyenne sur
toute la fenêtre est la moyenne pondérée par `samples` (poids 1 si absent).
`top=` est tronqué par fenêtre : la somme des parts listées n'atteint pas
100 %, l'outil affiche donc « hors top » plutôt que de le répartir.

Classification des adresses :
  0x3000xxxx            liblv2 / syscall (attente)
  0x32xxxxxx/0x33xxxxxx drivers Sony liftés (GCM, audio, fs…)
  0x00010200–0x006fdb5c code du jeu
  0xffff0000 et plus    helpers runtime
  autre                 inconnu (hors plages ci-dessus)

Verdict (règles de docs/perf/PPUPROF-REPORT.md) :
  code du jeu > 60 % du temps listé  → le PPU calcule ;
  liblv2/attente > 40 %              → le temps est dans nos attentes ;
  une fonction > 25 %                → suspecte, nommée (adresse + nom
                                       fourni par --symbols si disponible).

`--symbols` : fichier texte `0x001a71c nom` (ou `001a71c nom`), un par
ligne ; `#` commentaire. Sans lui, une fonction n'est nommée que par son
adresse et sa classe.

`--module-map` : plages réelles des 9 images, une par ligne
(`module 0xMIN 0xMAX`, dont `docs/perf/FN-MAP.md`). Elles remplacent les
plages approximatives ci-dessus : libfs/libvdec/libsmvd2/libspurs_jq
(0x34–0x37) cessent d'être « inconnu » et rejoignent « drivers » ;
0x3000xxxx à 0x30013b68 compte comme liblv2. `gta`→jeu, `liblv2`→liblv2,
les autres bibliothèques→drivers. Le module précis est affiché à côté du nom.

Stdlib uniquement. Lecture seule, aucun run, aucune console.
"""

from __future__ import annotations

import argparse
import json
import re
import sys

NA = "n/a"

GAME_RANGE = (0x00010200, 0x006FDB5C)
RUNTIME_MIN = 0xFFFF0000
GAME_DOMINANT = 60.0     # % du temps listé → le PPU calcule
WAIT_DOMINANT = 40.0     # % → le temps est dans nos attentes
SUSPECT_SHARE = 25.0     # % → la fonction est le suspect

# Plages réelles (--module-map, docs/perf/FN-MAP.md) et classe de verdict
# associée à chaque module. Vide = heuristiques historiques ci-dessous.
MODULE_RANGES = []
MODULE_TO_CLASS = {"gta": "jeu", "liblv2": "liblv2"}

CLASS_LABEL = {
    "jeu": "code du jeu",
    "liblv2": "liblv2/attente",
    "drivers": "drivers Sony",
    "runtime": "helpers runtime",
    "autre": "inconnu",
}
CLASS_ORDER = ("jeu", "liblv2", "drivers", "runtime", "autre")

RE_PPU = re.compile(r"ppuprof:(.*)$")
RE_FIELD = re.compile(r"\b(samples|inv_pure|syscall|top|pairs)=([^\s]+)")
RE_ENTRY = re.compile(r"^(0x[0-9a-fA-F]+):([0-9]+(?:\.[0-9]+)?)$")
RE_PAIR = re.compile(
    r"^(0x[0-9a-fA-F]+)->(0x[0-9a-fA-F]+):([0-9]+(?:\.[0-9]+)?)$")
RE_SYMBOL = re.compile(r"^\s*(?:0x)?([0-9a-fA-F]+)\s+(.+?)\s*$")
RE_RANGE = re.compile(r"^\s*\|?\s*`?([A-Za-z0-9_]+)`?\s*\|?\s*"
                      r"0x([0-9a-fA-F]+)\s*\|?\s*0x([0-9a-fA-F]+)")


def load_module_map(path):
    """Plages `module 0xMIN 0xMAX` (TSV ou ligne de tableau Markdown)."""
    global MODULE_RANGES
    ranges = []
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except OSError as exc:
        raise SystemExit("erreur : plages %s : %s" % (path, exc))
    with fh:
        for line in fh:
            line = line.split("#", 1)[0].strip()
            m = RE_RANGE.match(line)
            if m:
                ranges.append((m.group(1), int(m.group(2), 16),
                               int(m.group(3), 16)))
    if not ranges:
        raise SystemExit("erreur : aucune plage dans %s" % path)
    ranges.sort(key=lambda r: r[1])
    MODULE_RANGES = ranges
    return ranges



def fmt(v, nd=1):
    """Nombre à la française (virgule), `n/a` si absent."""
    if v is None:
        return NA
    return ("%.*f" % (nd, float(v))).replace(".", ",")


def addr_key(value):
    """Adresse canonique pour l'affichage : 7 chiffres sous 0x10000000."""
    if value < 0x10000000:
        return "0x%07x" % value
    return "0x%08x" % value


def module_of(value):
    """Module de l'adresse d'après --module-map, ou None."""
    for module, start, end in MODULE_RANGES:
        if start <= value <= end:
            return module
    return None


def classify(value):
    """Classe d'une adresse PPU (clé stable, libellé)."""
    if value >= RUNTIME_MIN:
        return "runtime"
    module = module_of(value)
    if module is not None:
        return MODULE_TO_CLASS.get(module, "drivers")
    if (value & 0xFFFF0000) == 0x30000000:
        return "liblv2"
    if 0x32000000 <= value <= 0x33FFFFFF:
        return "drivers"
    if GAME_RANGE[0] <= value <= GAME_RANGE[1]:
        return "jeu"
    return "autre"


def parse_num(text):
    try:
        return float(text)
    except (TypeError, ValueError):
        return None


def split_entries(value, pair=False):
    """`a:1.2,b:3.4` (ou `a->b:1.2`) → [(clé, part, texte source)] ;
    entrées invalides ignorées, jamais d'exception. Le texte source garde
    la largeur imprimée par la DLL (0x001a71c ou 0x002a9168)."""
    out = []
    for item in value.split(","):
        item = item.strip()
        if not item:
            continue
        m = (RE_PAIR if pair else RE_ENTRY).match(item)
        if not m:
            continue
        share = parse_num(m.group(3) if pair else m.group(2))
        if share is None:
            continue
        if pair:
            key = (int(m.group(1), 16), int(m.group(2), 16))
            token = "%s->%s" % (m.group(1).lower(), m.group(2).lower())
        else:
            key = int(m.group(1), 16)
            token = m.group(1).lower()
        out.append((key, share, token))
    return out


def parse_line(line):
    """Une ligne de log → fenêtre {samples, inv_pure, syscall, top, pairs},
    ou None si la ligne ne porte pas de données ppuprof exploitables."""
    m = RE_PPU.search(line)
    if not m:
        return None
    tail = m.group(1)
    win = {"samples": None, "inv_pure": None, "syscall": None,
           "top": [], "pairs": []}
    for field, value in RE_FIELD.findall(tail):
        if field == "samples":
            win["samples"] = parse_num(value)
        elif field in ("inv_pure", "syscall"):
            win[field] = parse_num(value)
        elif field == "top":
            win["top"] = split_entries(value)
        elif field == "pairs":
            win["pairs"] = split_entries(value, pair=True)
    if not win["top"] and not win["pairs"] and win["inv_pure"] is None:
        return None
    return win


def read_windows(paths):
    """Fenêtres de tous les fichiers (ou stdin) + compteurs de lecture."""
    if not paths:
        paths = ["-"]
    windows = []
    stats = {"lines": 0, "ppu": 0, "files": 0}
    for path in paths:
        stats["files"] += 1
        try:
            if path == "-":
                fh = sys.stdin
                close = False
            else:
                fh = open(path, encoding="utf-8", errors="replace")
                close = True
        except OSError as exc:
            raise SystemExit("erreur : lecture %s : %s" % (path, exc))
        try:
            for line in fh:
                stats["lines"] += 1
                win = parse_line(line)
                if win is not None:
                    stats["ppu"] += 1
                    windows.append(win)
        finally:
            if close:
                fh.close()
    return windows, stats


def field_weight(win, field):
    """Poids d'une fenêtre pour un champ : `samples` si présent, sinon 1.
    Une fenêtre qui ne porte pas le champ ne pèse pas sur sa moyenne."""
    if not win.get(field):
        return 0.0
    samples = win.get("samples")
    return float(samples) if samples and samples > 0 else 1.0


def weighted_field(windows, field, pair=False):
    """Moyenne pondérée des parts d'un champ sur toutes les fenêtres.
    Renvoie (parts, poids total, texte source par clé)."""
    acc = {}
    tokens = {}
    wsum = 0.0
    for win in windows:
        entries = win.get(field) or []
        if not entries:
            continue
        weight = field_weight(win, field)
        if weight <= 0:
            continue
        wsum += weight
        for key, share, token in entries:
            acc[key] = acc.get(key, 0.0) + weight * share
            tokens.setdefault(key, token)
    if wsum <= 0:
        return {}, 0.0, tokens
    return {key: total / wsum for key, total in acc.items()}, wsum, tokens


def mean_of(windows, field):
    """Moyenne pondérée (samples) de inv_pure/syscall + min/max/couverture."""
    vals = [(win[field], field_weight(win, field))
            for win in windows if win.get(field) is not None]
    vals = [(v, w) for v, w in vals if w > 0]
    if not vals:
        return None
    total = sum(w for _, w in vals)
    return {
        "mean": sum(v * w for v, w in vals) / total,
        "min": min(v for v, _ in vals),
        "max": max(v for v, _ in vals),
        "n": len(vals),
    }


def load_symbols(path):
    """`0x001a71c nom` → {int: nom} ; fichier absent = aucun nom."""
    names = {}
    if not path:
        return names
    try:
        fh = open(path, encoding="utf-8", errors="replace")
    except OSError as exc:
        raise SystemExit("erreur : symboles %s : %s" % (path, exc))
    with fh:
        for line in fh:
            line = line.split("#", 1)[0]
            if not line.strip():
                continue
            m = RE_SYMBOL.match(line)
            if m:
                names[int(m.group(1), 16)] = m.group(2)
    return names


def aggregate(windows, stats, symbols, top_n, pair_n):
    """Agrège les fenêtres et applique les règles de verdict."""
    top_parts, top_w, top_tokens = weighted_field(windows, "top")
    pair_parts, pair_w, pair_tokens = weighted_field(windows, "pairs", pair=True)
    inv = mean_of(windows, "inv_pure")
    sysc = mean_of(windows, "syscall")

    top = []
    for addr, share in top_parts.items():
        cls = classify(addr)
        top.append({
            "addr": top_tokens.get(addr) or addr_key(addr),
            "value": addr,
            "share": share,
            "class": cls,
            "class_label": CLASS_LABEL[cls],
            "module": module_of(addr),
            "name": symbols.get(addr),
        })
    top.sort(key=lambda e: (-e["share"], e["addr"]))
    listed = sum(e["share"] for e in top)

    # Cumul sur le temps listé : la dernière ligne vaut 100 % du top, pas du
    # run (le top= de la DLL est tronqué à 30 entrées par fenêtre).
    run = 0.0
    for entry in top:
        run += entry["share"]
        entry["cumul"] = (100.0 * run / listed) if listed > 0 else None

    classes = {cls: 0.0 for cls in CLASS_ORDER}
    for entry in top:
        classes[entry["class"]] += entry["share"]
    class_rows = []
    for cls in CLASS_ORDER:
        share = classes[cls]
        class_rows.append({
            "class": cls,
            "label": CLASS_LABEL[cls],
            "share": share,
            "share_norm": (100.0 * share / listed) if listed > 0 else None,
        })
    share_of = {row["class"]: row["share"] for row in class_rows}

    pairs = []
    for key, share in pair_parts.items():
        src, dst = key
        csrc, cdst = classify(src), classify(dst)
        pairs.append({
            "from": addr_key(src),
            "to": addr_key(dst),
            "pair": pair_tokens.get(key) or "%s->%s"
                    % (addr_key(src), addr_key(dst)),
            "share": share,
            "class": "%s->%s" % (csrc, cdst),
            "class_label": "%s->%s" % (CLASS_LABEL[csrc], CLASS_LABEL[cdst]),
        })
    pairs.sort(key=lambda e: (-e["share"], e["pair"]))

    transitions = {}
    for entry in pairs:
        transitions[entry["class"]] = transitions.get(entry["class"], 0.0) \
            + entry["share"]
    trans_rows = [{"class": k, "share": v}
                  for k, v in sorted(transitions.items(), key=lambda kv: -kv[1])]

    samples = sum(win["samples"] for win in windows
                  if win.get("samples")) or None
    if samples is not None and float(samples).is_integer():
        samples = int(samples)
    suspect = top[0] if top and top[0]["share"] > SUSPECT_SHARE else None

    reasons = []
    game = share_of.get("jeu", 0.0)
    wait = share_of.get("liblv2", 0.0)
    if game > GAME_DOMINANT:
        reasons.append({
            "rule": "jeu", "value": game,
            "text": "code du jeu %s %% > %s %% → le PPU calcule"
                    % (fmt(game), fmt(GAME_DOMINANT, 0)),
        })
        code, label = "calcule", "le PPU calcule"
    elif wait > WAIT_DOMINANT:
        reasons.append({
            "rule": "attente", "value": wait,
            "text": "liblv2/attente %s %% > %s %% → le temps est dans nos "
                    "attentes" % (fmt(wait), fmt(WAIT_DOMINANT, 0)),
        })
        code, label = "attente", "le temps est dans nos attentes"
    else:
        dom = max(class_rows, key=lambda row: row["share"])
        code = "indecis"
        label = "indécis (classe dominante : %s %s %%)" \
                % (dom["label"], fmt(dom["share"]))
        reasons.append({
            "rule": "aucune", "value": dom["share"],
            "text": "aucune classe ne franchit ses bornes (jeu ≤ %s %%, "
                    "attente ≤ %s %%)"
                    % (fmt(GAME_DOMINANT, 0), fmt(WAIT_DOMINANT, 0)),
        })
    if suspect is not None:
        name = suspect["name"] or "adresse seule"
        reasons.append({
            "rule": "suspect", "value": suspect["share"],
            "text": "suspect %s (%s %%) — %s [%s]"
                    % (suspect["addr"], fmt(suspect["share"]),
                       name, suspect["class_label"]),
        })

    return {
        "windows": len(windows),
        "top_windows": sum(1 for win in windows if win.get("top")),
        "pair_windows": sum(1 for win in windows if win.get("pairs")),
        "samples": samples,
        "stats": stats,
        "inv_pure": inv,
        "syscall": sysc,
        "top": top[:max(0, top_n)],
        "top_all": len(top),
        "listed": listed,
        "hors_top": max(0.0, 100.0 - listed),
        "classes": class_rows,
        "pairs": pairs[:max(0, pair_n)],
        "pairs_all": len(pairs),
        "pairs_listed": sum(e["share"] for e in pairs),
        "transitions": trans_rows,
        "verdict": {
            "code": code,
            "label": label,
            "reasons": reasons,
            "suspect": suspect["addr"] if suspect else None,
            "suspect_name": suspect["name"] if suspect else None,
            "suspect_share": suspect["share"] if suspect else None,
        },
        "thresholds": {"game": GAME_DOMINANT, "wait": WAIT_DOMINANT,
                       "suspect": SUSPECT_SHARE},
    }


def render_text(res):
    L = []
    L.append("xbox-ppuprof-report — %d fenêtre(s) top, %d ligne(s) pairs, %s "
             "échantillon(s) ; moyennes pondérées par samples"
             % (res["top_windows"], res["pair_windows"],
                res["samples"] if res["samples"] else NA))
    inv, sysc = res["inv_pure"], res["syscall"]
    if inv and sysc:
        L.append("inv_pure %s %% (min %s, max %s, %d fen.) ; syscall %s %% "
                 "(min %s, max %s) ; somme %s %%"
                 % (fmt(inv["mean"]), fmt(inv["min"]), fmt(inv["max"]),
                    inv["n"], fmt(sysc["mean"]), fmt(sysc["min"]),
                    fmt(sysc["max"]), fmt(inv["mean"] + sysc["mean"])))
    elif inv or sysc:
        blk, name = (inv, "inv_pure") if inv else (sysc, "syscall")
        L.append("%s %s %% (min %s, max %s, %d fen.) ; autre champ absent"
                 % (name, fmt(blk["mean"]), fmt(blk["min"]), fmt(blk["max"]),
                    blk["n"]))
    else:
        L.append("inv_pure/syscall : %s (aucune fenêtre ne les porte)" % NA)
    L.append("")

    L.append("top %d fonctions (part moyenne du temps listé, cumul sur le top) :"
             % len(res["top"]))
    L.append("  %-11s %7s %7s  %-10s %s"
             % ("adresse", "part %", "cumul %", "module", "nom"))
    for entry in res["top"]:
        L.append("  %-11s %7s %7s  %-10s %s"
                 % (entry["addr"], fmt(entry["share"]),
                    fmt(entry.get("cumul")),
                    entry.get("module") or "—",
                    entry["name"] or entry["class_label"]))
    L.append("  listé %s %% ; hors top (tronqué par fenêtre) %s %%"
             % (fmt(res["listed"]), fmt(res["hors_top"])))
    L.append("")

    L.append("classes (part du temps listé ; normalisée sur le listé) :")
    for row in res["classes"]:
        L.append("  %-16s %7s %%  (%s %%)"
                 % (row["label"], fmt(row["share"], 2),
                    fmt(row["share_norm"], 2)))
    L.append("")

    if res["pairs"]:
        L.append("couples appelant->appelé (%d affichés / %d) :"
                 % (len(res["pairs"]), res["pairs_all"]))
        for entry in res["pairs"]:
            L.append("  %-24s %6s %%  %s"
                     % (entry["pair"], fmt(entry["share"]),
                        entry["class_label"]))
        L.append("  transitions : " + " ; ".join(
            "%s %s %%" % (row["class"], fmt(row["share"]))
            for row in res["transitions"]))
        L.append("")

    L.append("VERDICT : %s" % res["verdict"]["label"])
    for reason in res["verdict"]["reasons"]:
        L.append("  - %s" % reason["text"])
    return "\n".join(L)


def selftest():
    """30 échantillons synthétiques → top 30 nommé, parts et cumul cohérents.

    La ligne imite la sortie réelle du journal : `logging::write` préfixe
    `ppuprof: ` devant le corps, qui commence lui-même par `ppuprof: samples=`,
    d'où le préfixe doublé. Aucun fichier de run, aucune console.
    """
    import tempfile

    addrs = [0x00010200 + 0x40 * i for i in range(28)]
    addrs.append(0x300054EC)   # liblv2
    addrs.append(0x32F10000)   # driver Sony
    shares = [71.0] + [1.0] * 29   # somme = 100.0
    entries = ",".join("0x%08x:%.1f" % (a, s) for a, s in zip(addrs, shares))
    body = ("ppuprof: samples=60000 inv_pure=98.0 syscall=2.0 top=" + entries)
    real_line = "I  123.456789 [ 1234] ppuprof: " + body

    errors = []

    def check(cond, msg):
        if not cond:
            errors.append(msg)

    # 1. La ligne réelle du journal (préfixe doublé) doit se lire.
    win = parse_line(real_line)
    check(win is not None, "parse_line ne reconnaît pas la ligne du journal")
    check(win and win["samples"] == 60000, "samples mal lu")
    check(win and len(win["top"]) == 30, "top: %d entrées lues au lieu de 30"
          % (len(win["top"]) if win else -1))

    # 2. Cumul / tri / somme sur une fenêtre.
    with tempfile.NamedTemporaryFile("w", suffix=".log", delete=False,
                                     encoding="utf-8") as fh:
        fh.write(real_line + "\n")
        logpath = fh.name
    try:
        windows, stats = read_windows([logpath])
    finally:
        import os
        os.unlink(logpath)
    check(stats["ppu"] == 1, "ligne ppuprof non comptée")

    res = aggregate(windows, stats, {}, 30, 10)
    top = res["top"]
    check(len(top) == 30, "top rendu: %d lignes au lieu de 30" % len(top))
    check(abs(res["listed"] - 100.0) < 0.5,
          "somme des parts %.2f != 100" % res["listed"])
    prev = None
    for i, e in enumerate(top):
        if prev is not None:
            check(e["share"] <= prev + 1e-9, "tri non décroissant à la ligne %d" % i)
            check(e["cumul"] >= prev_cumul - 1e-9,
                  "cumul non monotone à la ligne %d" % i)
        prev, prev_cumul = e["share"], e["cumul"]
    check(abs(top[-1]["cumul"] - 100.0) < 0.01,
          "cumul final %.2f != 100" % top[-1]["cumul"])
    check(abs(top[0]["cumul"] - top[0]["share"]) < 1e-9,
          "cumul de la 1re ligne != sa part")

    # 3. Classification des adresses.
    check(classify(0x00010200) == "jeu", "0x00010200 non classé jeu")
    check(classify(0x300054EC) == "liblv2", "0x300054ec non classé liblv2")
    check(classify(0x32F10000) == "drivers", "0x32f10000 non classé drivers")

    # 4. Les plages modules (FN-MAP) renseignent la colonne module.
    with tempfile.NamedTemporaryFile("w", suffix=".map", delete=False,
                                     encoding="utf-8") as fh:
        fh.write("gta 0x00010200 0x006fdb5c\nliblv2 0x30000000 0x30013b68\n")
        mappath = fh.name
    try:
        load_module_map(mappath)
    finally:
        import os
        os.unlink(mappath)
    check(module_of(0x00010200) == "gta", "module gta non résolu")
    res2 = aggregate(windows, stats, {}, 30, 10)
    named = [e for e in res2["top"] if e.get("module")]
    check(len(named) >= 1, "aucune ligne du top ne porte de module")

    # 5. Rendu texte : entête avec cumul et 30 lignes de données.
    text = render_text(res2)
    check("cumul %" in text, "colonne cumul absente du rendu")
    rows = [ln for ln in text.splitlines() if ln.startswith("  0x")]
    check(len(rows) == 30, "rendu: %d lignes de top au lieu de 30" % len(rows))

    if errors:
        for e in errors:
            print("ECHEC selftest : %s" % e)
        return 1
    print("selftest OK : 30/30 lignes, parts=100,00 %, cumul final=100,00 %, "
          "classes et module résolus")
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Dépouillement des lignes ppuprof: (parts par fonction, "
                    "classes d'adresses, verdict).")
    parser.add_argument("files", nargs="*", metavar="FICHIER",
                        help="journaux à lire ; `-` ou absent = stdin")
    parser.add_argument("--json", action="store_true", help="sortie JSON")
    parser.add_argument("--selftest", action="store_true",
                        help="vérifie l'analyse sur 30 échantillons synthétiques")
    parser.add_argument("--top", type=int, default=30,
                        help="fonctions affichées (défaut 30, ce que la DLL émet)")
    parser.add_argument("--pairs", type=int, default=10,
                        help="couples affichés (défaut 10)")
    parser.add_argument("--symbols", metavar="FICHIER",
                        help="table `0xADRESSE nom` pour nommer les suspects")
    parser.add_argument("--module-map", metavar="FICHIER",
                        help="plages réelles des modules "
                             "(docs/perf/FN-MAP.md) pour classer juste")
    args = parser.parse_args(argv)

    if args.selftest:
        return selftest()

    if args.module_map:
        load_module_map(args.module_map)

    windows, stats = read_windows(args.files)
    if not windows:
        msg = "xbox-ppuprof-report : aucune ligne ppuprof: (%d ligne(s) lue(s))" \
              % stats["lines"]
        if args.json:
            print(json.dumps({"error": "aucune ligne ppuprof",
                              "lines": stats["lines"]}, ensure_ascii=False))
        else:
            print(msg)
        return 2

    symbols = load_symbols(args.symbols)
    res = aggregate(windows, stats, symbols, args.top, args.pairs)
    if args.json:
        print(json.dumps(res, ensure_ascii=False, indent=1, default=str))
    else:
        print(render_text(res))
    return 0


if __name__ == "__main__":
    sys.exit(main())
