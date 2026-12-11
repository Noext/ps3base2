#!/usr/bin/env python3
"""conformite_map.py -- build the console map from facts, never by hand.

Reads, never writes to, three things:

  1. RPCS3's source tree (default /root/Dev/ps3/refs/rpcs3). Used ONLY as
     documentation of what the console does: which module registers which
     function under which NID, which syscall number names which handler,
     which PRX is loaded instead of HLE'd. No code is copied.
  2. our runtime tree (runtime/src/hle, runtime/src/lv2, runtime/src/spu).
  3. the import table of each ported title, dumped by tools/inventory.py
     into small JSON files (paths are arguments, never game data).

and writes:

  docs/conformite/data/console-map.json   the machine-readable map
  docs/conformite/00-inventaire.md        the document

The reader sub-agents' fiches in docs/conformite/scan/*.json are merged in
for the states a text scan cannot decide (partial bodies, deliberate
ignores). A fiche is advisory; a parse is authoritative for names and NIDs.

Usage:
  conformite_map.py [--rpcs3 DIR] [--tree DIR] [--game name=path.json ...]
"""
import argparse
import glob
import hashlib
import json
import os
import re
import sys

NID_SUFFIX = bytes.fromhex("6759659904250490566427499489741A")


def nid_of(name):
    return int.from_bytes(hashlib.sha1(name.encode() + NID_SUFFIX).digest()[:4], "little")


# --------------------------------------------------------------------------
# RPCS3: modules, registered functions, stub bodies
# --------------------------------------------------------------------------

DECLARE_RE = re.compile(r'DECLARE\(\s*ppu_module_manager::(\w+)\s*\)\s*\(\s*"([^"]+)"')
# A module can also be declared as a static sub-module of another one; those
# never appear in a DECLARE and a grep for DECLARE misses them entirely.
STATIC_MODULE_RE = re.compile(r'ppu_static_module\s+(\w+)\s*\(\s*"([^"]+)"')
REG_RE = re.compile(r'REG_(FUNC|FNID|VAR|VNID|HIDDEN_FUNC|HIDDEN_FUNC_PURE)\s*\(')


def brace_body(text, start):
    """Body of the function whose opening brace is at/after `start`."""
    i = text.find("{", start)
    if i < 0:
        return ""
    depth = 0
    for j in range(i, min(len(text), i + 40000)):
        c = text[j]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return text[i:j + 1]
    return text[i:i + 40000]


class BodyIndex:
    """name -> body, for function definitions in the given files."""

    def __init__(self, paths):
        self.texts = []
        for p in paths:
            try:
                self.texts.append(open(p, encoding="utf-8", errors="replace").read())
            except OSError:
                pass

    def body(self, name):
        pat = re.compile(r'\b' + re.escape(name) + r'\s*\(')
        for t in self.texts:
            for m in pat.finditer(t):
                # a definition: after the parameter list comes "{", not ";" or ","
                i = m.end() - 1
                depth = 0
                j = i
                while j < len(t) and j < i + 2000:
                    if t[j] == "(":
                        depth += 1
                    elif t[j] == ")":
                        depth -= 1
                        if depth == 0:
                            break
                    j += 1
                tail = t[j + 1:j + 200]
                if re.match(r'\s*(const\s*)?(noexcept\s*)?\{', tail):
                    return brace_body(t, j)
        return ""


def scan_rpcs3_modules(root):
    modules_dir = os.path.join(root, "rpcs3", "Emu", "Cell", "Modules")
    files = sorted(glob.glob(os.path.join(modules_dir, "*.cpp")))
    texts = {}
    for p in files:
        texts[p] = open(p, encoding="utf-8", errors="replace").read()

    # module-manager variable -> module name string, across every file: a file
    # may register functions under ANOTHER module's manager (cellSaveData
    # registers under cellSysutil), so the alias table is global.
    alias = {}
    static_modules = {}
    for p, t in texts.items():
        for var, name in DECLARE_RE.findall(t):
            alias[var] = name
        for var, name in STATIC_MODULE_RE.findall(t):
            static_modules[name] = os.path.basename(p)

    body = BodyIndex(files)
    funcs = []
    hidden = []
    for p, t in texts.items():
        for m in REG_RE.finditer(t):
            kind = m.group(1)
            # argument list, balanced
            i = m.end()
            depth = 1
            j = i
            while j < len(t) and depth:
                if t[j] == "(":
                    depth += 1
                elif t[j] == ")":
                    depth -= 1
                j += 1
            args = [a.strip() for a in t[i:j - 1].split(",")]
            if kind in ("HIDDEN_FUNC", "HIDDEN_FUNC_PURE"):
                if args:
                    hidden.append({"file": os.path.basename(p), "name": args[0]})
                continue
            if len(args) < 2:
                continue
            module = alias.get(args[0], args[0])
            if kind == "FUNC" or kind == "VAR":
                name = args[1].rstrip(")")
                n = nid_of(name)
                is_var = kind == "VAR"
            elif kind == "FNID" or kind == "VNID":
                if len(args) < 3:
                    continue
                # REG_FNID(module, nid, func): the EXPORT NAME is args[1], and the
                # NID is derived from it; args[2] is only the C++ symbol. Reading
                # them the other way made 25 sys_net rows look unregistered.
                name = args[1]
                n = int(args[1], 16) if args[1].startswith("0x") else nid_of(args[1])
                is_var = kind == "VNID"
            else:
                continue
            b = "" if is_var else body.body(name)
            if "UNIMPLEMENTED_FUNC" in b or "UNIMPLEMENTED_WARNING" in b:
                state = "stub"
            elif "todo(" in b or "TODO" in b:
                state = "partial"
            elif is_var:
                state = "variable"
            else:
                state = "implemented"
            funcs.append({"module": module, "name": name, "nid": f"{n:08X}",
                          "kind": "variable" if is_var else "function",
                          "rpcs3_state": state,
                          "file": os.path.basename(p)})
    # a module that registers nothing is still a module of the console: it is
    # the case that must be visible, not one the map quietly drops.
    seen = {f["module"] for f in funcs}
    for name, f in static_modules.items():
        if name not in seen:
            funcs.append({"module": name, "name": "", "nid": "", "kind": "module",
                          "rpcs3_state": "absent", "file": f})
            seen.add(name)
    declared = set(alias.values())
    for name in sorted(declared - seen):
        funcs.append({"module": name, "name": "", "nid": "", "kind": "module",
                      "rpcs3_state": "absent", "file": "DECLARE sans REG"})
    return alias, funcs, hidden, texts


# --------------------------------------------------------------------------
# RPCS3: lv2 syscall table, positional
# --------------------------------------------------------------------------

SYSCALLS_SRC = os.path.join("rpcs3", "Emu", "Cell", "lv2", "lv2.cpp")


def scan_rpcs3_syscalls(root):
    text = open(os.path.join(root, SYSCALLS_SRC), encoding="utf-8", errors="replace").read()
    i = text.index("g_ppu_syscall_table")
    i = text.index("{", text.index("{", i) + 1)  # skip the template braces
    depth = 1
    j = i + 1
    while depth:
        if text[j] == "{":
            depth += 1
        elif text[j] == "}":
            depth -= 1
        j += 1
    body = text[i + 1:j - 1]
    body = re.sub(r"//[^\n]*", "", body)
    entries, cur, d = [], "", 0
    for c in body:
        if c in "(":
            d += 1
        elif c in ")":
            d -= 1
        if c == "," and d == 0:
            entries.append(cur.strip())
            cur = ""
        else:
            cur += c
    if cur.strip():
        entries.append(cur.strip())

    out = []
    for num, e in enumerate(entries):
        e = e.strip()
        m = re.match(r"BIND_SYSC\(\s*(\w+)", e)
        if m:
            out.append({"num": num, "name": m.group(1), "rpcs3_state": "implemented",
                        "raw": "BIND_SYSC"})
            continue
        m = re.match(r"NULL_FUNC\(\s*(\w+)", e)
        if m:
            out.append({"num": num, "name": m.group(1), "rpcs3_state": "absent",
                        "raw": "NULL_FUNC"})
            continue
        if e.startswith("null_func"):
            out.append({"num": num, "name": "", "rpcs3_state": "absent", "raw": "null_func"})
        elif e.startswith("uns_func"):
            out.append({"num": num, "name": "", "rpcs3_state": "unused", "raw": "uns_func"})
        else:
            out.append({"num": num, "name": "", "rpcs3_state": "absent", "raw": e[:40]})
    return out


def scan_lle_exports(path):
    """(module, nid) pairs exported by the lifted firmware images, taken from a
    generated ppu/table.cpp. LLE wins over HLE in ppu_runtime.cpp::resolve, so
    an import present here is served by the lifted image, not by a handler."""
    if not path or not os.path.exists(path):
        return set()
    t = open(path, encoding="utf-8", errors="replace").read()
    e = t[t.index("const ExportEntry exports[]"):]
    e = e[:e.index("};")]
    return {(m, int(n, 16)) for m, n in re.findall(
        r'\{"([^"]+)", 0x([0-9a-fA-F]+)u, "', e)}


# --------------------------------------------------------------------------
# our tree
# --------------------------------------------------------------------------

HLE_FUNC_RE = re.compile(r"HLE_FUNC\(\s*(\w+)\s*,\s*(\w+)\s*\)")


def strip_macro_definitions(t):
    """Text with every line inside a multi-line macro definition blanked.

    A line ending in a backslash continues into the next, so the #define and
    all its continuation lines form one definition. The template of a refusal
    macro carries HLE_FUNC(<module>, export) with `export` as a parameter:
    HLE_FUNC_RE read that as a handler named "export", one key more than the
    registry holds (561 against 560, and net66's module_::export before it).
    scan_refusals still reads the raw text -- the template is where it learns
    the module name.
    """
    out = []
    in_macro = False
    for line in t.split("\n"):
        cont = line.rstrip().endswith("\\")
        out.append("" if (in_macro or cont) else line)
        in_macro = cont
    return "\n".join(out)


# A named refusal is a handler too: it answers CELL_ENOSYS and prints the
# export's name, so an import it covers has a defined answer and must NOT be
# counted as absent. The refusals of this tree are generated by five macros, and
# the map used to see only HLE_FUNC, which made them look absent -- that is how
# "cellAdec 8 absent" survived while cellAdec.cpp had eight registered refusals.
def scan_refusals(t):
    """(module, name) for every invocation of a refusal macro defined in t."""
    out = []
    macros = {}
    for m in re.finditer(r"#define\s+(\w+_REFUSAL)\(([^)]*)\)", t):
        name = m.group(1)
        tail = t[m.end():m.end() + 1200]
        mm = re.search(r'(?:HLE_FUNC\(\s*(\w+)\s*,\s*export\)|hle::Reg\s+\w+\("(\w+)"\s*,\s*#export|LOG_WARN\(\s*"(\w+)")', tail)
        if mm:
            macros[name] = mm.group(1) or mm.group(2) or mm.group(3)
    for name, module in macros.items():
        for inv in re.finditer(r"^\s*" + name + r"\(\s*(\w+)", t, re.M):
            out.append((module, inv.group(1)))
    return out


def scan_ours_hle(tree):
    out = {}
    files = sorted(glob.glob(os.path.join(tree, "runtime", "src", "hle", "*.cpp")))
    body = BodyIndex(files)
    for p in files:
        t = open(p, encoding="utf-8", errors="replace").read()
        for module, name in scan_refusals(t):
            if (module, name) not in out:
                out[(module, name)] = {"state": "refused",
                                       "file": "runtime/src/hle/" + os.path.basename(p)}
        for module, name in HLE_FUNC_RE.findall(strip_macro_definitions(t)):
            b = re.sub(r"\s+", " ", body.body(name)).strip()
            if re.match(r"\{ ret\(ctx, [^;]+\); \}$", b):
                state = "stub"
            else:
                state = "implemented"
            out[(module, name)] = {"state": state,
                                   "file": "runtime/src/hle/" + os.path.basename(p)}
    return out


def scan_ours_syscalls(tree):
    p = os.path.join(tree, "runtime", "src", "lv2", "syscall_table.h")
    rows = {}
    for m in re.finditer(r"\{\s*(\d+),\s*\"([^\"]+)\",\s*([01])\s*\}", open(p).read()):
        rows[int(m.group(1))] = {"name": m.group(2), "implemented": m.group(3) == "1"}
    return rows


def scan_ours_spu_mfc(tree):
    """MFC command numbers our SPU runtime acts on. Read, not assumed: the
    switch labels in runtime/src/spu/thread.cpp are the source."""
    out = {}
    p = os.path.join(tree, "runtime", "src", "spu", "thread.cpp")
    if os.path.exists(p):
        t = open(p, encoding="utf-8", errors="replace").read()
        for m in re.finditer(r"case\s+(0x[0-9A-Fa-f]+|\d+)\s*:", t):
            v = int(m.group(1), 0)
            if v < 0x100:
                out.setdefault(v, 0)
                out[v] += 1
    return out


# --------------------------------------------------------------------------
# game imports
# --------------------------------------------------------------------------

def scan_games(specs):
    games = {}
    for spec in specs:
        name, path = spec.split("=", 1)
        inv = json.load(open(path))
        rows = []
        for m in inv.get("imports", []):
            for f in m.get("functions", []):
                rows.append({"module": m["module"], "name": f.get("name") or "",
                             "nid": f["nid"]})
            for v in m.get("variables", []):
                rows.append({"module": m["module"], "name": v.get("name") or "",
                             "nid": v["nid"], "variable": True})
        games[name] = {"file": os.path.basename(inv.get("file", "")), "rows": rows}
    return games


# --------------------------------------------------------------------------
# agent fiches
# --------------------------------------------------------------------------

def load_fiches(scan_dir):
    fiches = {}
    for p in sorted(glob.glob(os.path.join(scan_dir, "*.json"))):
        try:
            fiches[os.path.basename(p)] = json.load(open(p))
        except Exception as e:  # a broken fiche must be visible, not fatal
            fiches[os.path.basename(p)] = {"error": str(e)}
    return fiches


# --------------------------------------------------------------------------
# assembly
# --------------------------------------------------------------------------

BOOT_MODULES = {
    "cellSysutil", "cellSysutilAp", "cellSaveData", "cellGame", "cellGameExec",
    "cellSysCache", "cellSysmodule", "cellNetCtl", "cellUserInfo", "sceNpTrophy",
    "sys_fs", "cellFs", "sysPrxForUser", "cellRtc", "cellAudio", "cellGcmSys",
    "cellPad", "cellSpuThread", "cellSpurs",
}


def index_ours(hle):
    by_name = {}
    for (module, name), v in hle.items():
        by_name.setdefault(name, []).append((module, v))
    return by_name


def ours_state(module, name, nid, hle, by_name, syscalls, sc_by_name, lle, sc_nums):
    """Where the import is answered, in resolve() order: a loaded image's
    export first, then an HLE handler, then nothing."""
    if lle and nid:
        try:
            if (module, int(nid, 16)) in lle:
                return "LLE", "image lift\u00e9e"
        except ValueError:
            pass
    if (module, name) in hle:
        return hle[(module, name)]["state"], f"{module}::{name}"
    cands = by_name.get(name, [])
    if len(cands) == 1:
        return cands[0][1]["state"], f"{cands[0][0]}::{name}"
    if module.startswith("sys_") or module in ("sysPrxForUser",):
        if name in sc_by_name:
            return ("implemented" if syscalls[sc_by_name[name]]["implemented"] else "absent"), "lv2"
    if cands:
        return cands[0][1]["state"], f"{cands[0][0]}::{name}"
    return "absent", ""


def risk_of(module, games_n, ours_impl, imported):
    if imported and ours_impl == 0 and games_n:
        return "bloquant probable"
    if module in BOOT_MODULES and (ours_impl < imported):
        return "douteux"
    if games_n >= 2 and ours_impl < imported:
        return "douteux"
    return "cosmétique"


def build(args):
    rpcs3 = os.path.abspath(args.rpcs3)
    tree = os.path.abspath(args.tree)
    alias, funcs, hidden, _texts = scan_rpcs3_modules(rpcs3)
    syscalls = scan_rpcs3_syscalls(rpcs3)
    hle = scan_ours_hle(tree)
    lle = scan_lle_exports(args.lle_table)
    sc_nums = {v["name"]: k for k, v in scan_ours_syscalls(tree).items()}
    ours_sc = scan_ours_syscalls(tree)
    games = scan_games(args.game)
    fiches = load_fiches(os.path.join(tree, "docs", "conformite", "scan"))

    # fiche states, by module (module-level) and by (module,name) for stubs
    fiche_mod = {}
    fiche_stub = set()
    for name, f in fiches.items():
        if not isinstance(f, dict) or "error" in f:
            continue
        for m, v in (f.get("modules") or {}).items():
            if isinstance(v, dict) and v.get("state"):
                fiche_mod.setdefault(m, v["state"])
        for s in f.get("stubs") or []:
            if isinstance(s, dict) and s.get("module") and s.get("name"):
                fiche_stub.add((s["module"], s["name"]))

    # apply fiche corrections to RPCS3 states
    for f in funcs:
        if (f["module"], f["name"]) in fiche_stub:
            f["rpcs3_state"] = "stub"

    ours_by_module = {}
    for (mod, _n) in hle:
        ours_by_module[mod] = ours_by_module.get(mod, 0) + 1
    by_name = index_ours(hle)
    sc_by_name = {v["name"]: k for k, v in ours_sc.items()}

    # per-module aggregation
    mods = {}
    for f in funcs:
        m = mods.setdefault(f["module"], {"fns": 0, "stubs": 0, "vars": 0,
                                          "ours": 0, "ours_absent": 0,
                                          "games": set(), "imported": 0,
                                          "rows": []})
        if f["kind"] == "variable":
            m["vars"] += 1
            continue
        m["fns"] += 1
        if f["rpcs3_state"] == "stub":
            m["stubs"] += 1
        m["rows"].append(f)

    seen_imports = {}
    for gname, g in games.items():
        for r in g["rows"]:
            mod = r["module"]
            m = mods.setdefault(mod, {"fns": 0, "stubs": 0, "vars": 0, "ours": 0,
                                      "ours_absent": 0, "games": set(), "imported": 0,
                                      "rows": []})
            m["games"].add(gname)
            if r.get("variable"):
                continue
            key = (mod, r["name"] or r["nid"])
            st, _ = ours_state(mod, r["name"], r["nid"], hle, by_name, ours_sc,
                               sc_by_name, lle, sc_nums)
            if key in seen_imports:
                if seen_imports[key] == "LLE" and st != "LLE":
                    pass
                continue
            seen_imports[key] = st
            m["imported"] += 1
            if st in ("implemented", "stub", "LLE", "refused"):
                m["ours"] += 1
            else:
                m["ours_absent"] += 1

    for name, state in fiche_mod.items():
        if name in mods:
            mods[name]["fiche"] = state

    # imported functions that our HLE serves under another module
    for gname, g in games.items():
        for r in g["rows"]:
            st, where = ours_state(r["module"], r["name"], r["nid"], hle, by_name,
                                   ours_sc, sc_by_name, lle, sc_nums)
            r["ours"] = st
            r["where"] = where

    return {
        "rpcs3_root": rpcs3,
        "rpcs3_modules": len(mods),
        "rpcs3_functions": sum(m["fns"] for m in mods.values()),
        "rpcs3_stubs": sum(m["stubs"] for m in mods.values()),
        "rpcs3_hidden": len(hidden),
        "ours_hle": len(hle),
        "ours_syscalls": sum(1 for v in ours_sc.values() if v["implemented"]),
        "ours_syscalls_total": len(ours_sc),
        "modules": mods,
        "syscalls": syscalls,
        "ours_sc": {str(k): v for k, v in ours_sc.items()},
        "games": games,
        "fiches": fiches,
        "lle_exports": len(lle),
        "ours_by_module": ours_by_module,
        "alias": alias,
    }


def md_table(head, rows):
    out = ["| " + " | ".join(head) + " |",
           "|" + "|".join(["---"] * len(head)) + "|"]
    for r in rows:
        out.append("| " + " | ".join(str(x) for x in r) + " |")
    return "\n".join(out)


def emit_markdown(data, path):
    mods = data["modules"]
    games = data["games"]
    gnames = list(games)

    # modules sorted: games desc, then imported desc, then name
    order = sorted(mods.items(),
                   key=lambda kv: (-len(kv[1]["games"]), -kv[1]["imported"], kv[0]))

    L = []
    A = L.append
    A("# 00 -- Inventaire des services systeme PS3")
    A("")
    A("Carte de la console, generee par `tools/conformite_map.py` a partir de")
    A("trois sources : le registre HLE de RPCS3 (lu comme documentation du")
    A("comportement, aucun code repris), notre arbre `runtime/src`, et la table")
    A("d'imports de chaque EBOOT portee. **Ne pas editer a la main** : regenerer.")
    A("")
    A("Chiffres du relevé :")
    A("")
    A(md_table(["fait", "valeur"], [
        ["modules declares dans le registre HLE de RPCS3", data["rpcs3_modules"]],
        ["fonctions enregistrees (REG_FUNC/REG_FNID)", data["rpcs3_functions"]],
        ["dont stubs chez RPCS3 (UNIMPLEMENTED_FUNC)", data["rpcs3_stubs"]],
        ["fonctions cachees (REG_HIDDEN_FUNC, sans NID)", data["rpcs3_hidden"]],
        ["handlers HLE dans notre runtime", data["ours_hle"]],
        ["syscalls lv2 implementes chez nous", f'{data["ours_syscalls"]}/{data["ours_syscalls_total"]}'],
    ]))
    A("")
    A("Les etats `chez nous` comptent les fonctions que les jeux importent")
    A("reellement, pas les exports theoriques : une fonction absente que personne")
    A("n'appelle n'est pas un risque de boot.")
    A("")

    A("## 1. Modules, par usage")
    A("")
    A("`jeux` = nombre de nos quatre ports dont la table d'imports cite le module.")
    A("`chez nous` = fonctions importees servies / fonctions importees.")
    A("")
    rows = []
    for name, m in order:
        if not m["games"] and m["fns"] == 0:
            continue
        st = m.get("fiche") or ""
        rows.append([
            f"`{name}`", st or "-", m["fns"], m["stubs"], m["vars"],
            f'{m["ours"]}/{m["imported"]}' if m["imported"] else "-",
            len(m["games"]),
            risk_of(name, len(m["games"]), m["ours"], m["imported"]),
        ])
    A(md_table(["module", "RPCS3", "fns", "stubs", "vars", "chez nous", "jeux", "risque"], rows))
    A("")

    A("## 2. Detail des modules utilises par au moins un jeu")
    A("")
    A("Pour chaque module : les fonctions que nos titres importent, leur etat")
    A("chez RPCS3 et chez nous. `-` signifie qu'aucun de nos jeux ne l'importe.")
    A("")
    for name, m in order:
        if not m["games"]:
            continue
        A(f'### `{name}` -- {len(m["games"])} jeu(x) : {", ".join(sorted(m["games"]))}')
        A("")
        rows = []
        per_mod = {}
        for g in gnames:
            for r in games[g]["rows"]:
                if r["module"] != name or r.get("variable"):
                    continue
                per_mod.setdefault(r["name"], {"games": set(), "nid": r["nid"],
                                               "ours": r["ours"]})
                per_mod[r["name"]]["games"].add(g)
        for fn, v in sorted(per_mod.items()):
            rs = next((f["rpcs3_state"] for f in m["rows"] if f["name"] == fn), "absent")
            rows.append([f"`{fn}`", ",".join(sorted(v["games"])), rs, v["ours"]])
        A(md_table(["fonction", "jeux", "RPCS3", "chez nous"], rows))
        A("")

    A("## 2bis. Fonctions importees par trois ou quatre jeux")
    A("")
    A("Le meme tri que la section 1, mais au niveau de la fonction : c'est la")
    A("liste des points d'entree qu'un portage deplacerait s'il changeait de")
    A("titre. `chez nous` reprend la resolution reelle : export LLE, handler HLE,")
    A("ou rien.")
    A("")
    per_fn = {}
    for g in gnames:
        for r in games[g]["rows"]:
            if r.get("variable") or not r["name"]:
                continue
            v = per_fn.setdefault((r["module"], r["name"]), {"games": set(), "ours": r["ours"]})
            v["games"].add(g)
    rows = []
    for (mod, fn), v in sorted(per_fn.items(), key=lambda kv: (-len(kv[1]["games"]), kv[0])):
        if len(v["games"]) < 3:
            continue
        rs = "-"
        m = mods.get(mod)
        if m:
            rs = next((f["rpcs3_state"] for f in m["rows"] if f["name"] == fn), "-")
        rows.append([f"`{mod}`", f"`{fn}`", len(v["games"]), rs, v["ours"]])
    A(md_table(["module", "fonction", "jeux", "RPCS3", "chez nous"], rows))
    A("")

    A("## 3. Syscalls lv2")
    A("")
    A("La table RPCS3 est positionnelle : le numero est l'index. `absent` couvre")
    A("`null_func` (reserve) et `NULL_FUNC` (nomme, non implemente).")
    A("")
    used = {}
    for g, gg in games.items():
        for r in gg["rows"]:
            if r["module"].startswith("sys_") and r["name"] in sc_by_name_of(data):
                used.setdefault(sc_by_name_of(data)[r["name"]], set()).add(g)
    rows = []
    for sc in data["syscalls"]:
        if sc["num"] not in used:
            continue
        ours = data["ours_sc"].get(str(sc["num"]))
        rows.append([sc["num"], f'`{sc["name"] or "-"}`', sc["rpcs3_state"],
                     ("implemente" if ours and ours["implemented"] else "absent") if ours else "hors table",
                     ",".join(sorted(used[sc["num"]]))])
    A(md_table(["num", "nom", "RPCS3", "chez nous", "jeux"], rows))
    A("")
    real = [s for s in data["syscalls"] if s["rpcs3_state"] == "implemented"]
    absent = [s for s in data["syscalls"] if s["rpcs3_state"] in ("absent", "unused")]
    A(f"Soit {len(real)} numeros servis par un handler RPCS3, {len(absent)} reserves")
    A(f"ou absents, sur {len(data['syscalls'])} entrees de table.")
    A("")
    ours_missing = [s for s in real if s["num"] not in {int(k) for k, v in data["ours_sc"].items() if v["implemented"]}]
    A(f"Chez nous, {len(ours_missing)} des {len(real)} handlers RPCS3 n'ont pas")
    A("d'equivalent declare dans `runtime/src/lv2/syscall_table.h`.")
    A("")

    A("## 4. PRX charges en LLE plutot qu'en HLE")
    A("")
    f = data["fiches"].get("prx-lle.json") or {}
    ex = f.get("extra") if isinstance(f, dict) else None
    if ex:
        A(str(ex.get("resolution", "")))
        A("")
        rows = []
        for p in ex.get("prx_list", []):
            rows.append([p.get("file"), p.get("flag"),
                         "LLE" if p.get("flag") == 0 else "HLE", p.get("reason", "")])
        if rows:
            A(md_table(["PRX", "flag RPCS3", "sens", "raison"], rows))
    else:
        A("_Fiche `prx-lle.json` absente au moment de la generation._")
    A("")

    A("## 5. Methodes RSX")
    A("")
    rsx = []
    for k, f in sorted(data["fiches"].items()):
        if not k.startswith("rsx-") or not isinstance(f, dict):
            continue
        ex = f.get("extra") or {}
        ms = ex.get("methods") or []
        rsx.append((k, ms))
    if rsx:
        rows = []
        for k, ms in rsx:
            st = {}
            for m in ms:
                st[m.get("state", "?")] = st.get(m.get("state", "?"), 0) + 1
            rows.append([k, len(ms)] + [st.get(x, 0) for x in
                                        ("handled", "ignored", "unimplemented")])
        A(md_table(["fiche", "methodes", "handled", "ignored", "unimplemented"], rows))
        A("")
        A("Detail par classe : `docs/conformite/scan/rsx-*.json`.")
    else:
        A("_Fiches `rsx-*.json` absentes au moment de la generation._")
    A("")

    A("## 6. Canaux et commandes MFC des SPU")
    A("")
    f = data["fiches"].get("spu-mfc.json") or {}
    ex = f.get("extra") if isinstance(f, dict) else None
    if ex:
        rows = [[c.get("name"), c.get("value"), c.get("state"), c.get("notes", "")]
                for c in ex.get("mfc_commands", [])]
        if rows:
            A(md_table(["commande MFC", "valeur", "RPCS3", "note"], rows))
            A("")
        rows = [[c.get("name"), c.get("channel"), c.get("state"), c.get("notes", "")]
                for c in ex.get("channels", [])]
        if rows:
            A(md_table(["canal", "numero", "RPCS3", "note"], rows))
    else:
        A("_Fiche `spu-mfc.json` absente au moment de la generation._")
    A("")

    A("## 7. Services absents chez nous, par frequence d'usage probable")
    A("")
    A("Deux tableaux. Le premier est MESURE : les modules qu'aucun de nos")
    A("quatre ports n'importe et pour lesquels nous n'avons aucun handler. Le")
    A("second est une ESTIMATION assumee : l'ordre y vient de ce qu'un titre")
    A("PS3 appelle couramment, pas d'une mesure sur nos jeux. Il est la pour")
    A("qu'un prochain portage ne decouvre pas le manque en pleine session.")
    A("")
    absent_mods = [(n, m) for n, m in order if m["imported"] and m["ours"] == 0]
    rows = []
    for i, (n, m) in enumerate(absent_mods, 1):
        rows.append([i, f"`{n}`", len(m["games"]), m["imported"],
                     ", ".join(sorted(m["games"])) or "-"])
    A("### 7.1 Modules importes par nos jeux et entierement non servis")
    A("")
    A(md_table(["rang", "module", "jeux", "fns importees", "lesquels"], rows) if rows
      else "_Aucun module importe n'est entierement absent._")
    A("")
    A("### 7.2 Estimation : ce qu'un titre PS3 typique appelle")
    A("")
    A("`RPCS3` = etat du module dans le registre RPCS3. `nous` = handlers HLE")
    A("que nous avons pour ce module, meme si aucun de nos quatre jeux ne")
    A("l'importe. `pourquoi` = la raison de la position, ecrite en clair.")
    A("")
    curated = [
        ("sys_fs", "toute lecture de fichier passe par lui ; nos jeux l'importent deja"),
        ("cellSysutil", "file de callbacks, cxml (31 symboles), resolution video"),
        ("cellGcmSys", "initialisation graphique ; deja importe par les quatre"),
        ("cellSaveData", "sauvegarde : premier ecran de presque tout titre"),
        ("cellGame", "PARAM.SFO, game data, disque"),
        ("sys_io", "cellPad/cellKb/cellMouse : toute entree ; contrat de CellPadData"),
        ("cellSysutil", "cellMsgDialog/cellOskDialog/cxml vivent dans cellSysutil"),
        ("cellSpurs", "job system ; deja importe par trois ports"),
        ("cellFont", "texte a l'ecran hors GCM"),
        ("cellSearchUtility", "cellSearch : recherche de contenu / scenes"),
        ("cellMusicUtility", "lecteur de musique du menu"),
        ("sceNpTrophy", "trophees ; importe par trois ports"),
        ("cellHttp", "multijoueur, DLC, telemetrie"),
        ("cellSsl", "TLS au-dessus de cellHttp"),
        ("libvdec", "cellVdec : videos d'intro"),
        ("cellPamf", "demux des videos"),
        ("cellAdec", "audio des videos"),
        ("cellMic", "micro ; jeux de chant"),
        ("cellCamera", "camera ; jeux de danse"),
        ("libgem", "cellGem : PS Move"),
        ("cellL10n", "conversion de codepages japonais/chinois"),
        ("cellUsbd", "peripheriques USB"),
                ("cellDaisy", "cellFs asynchrone"),
        ("cellFiber", "fibres ; utilise par cellSpurs et les jeux Naughty Dog"),
        ("cellSync2", "synchronisation SPU/PPU de seconde generation"),
        ("cellSheap", "tas SPU"),
        ("cellVoice", "voix temps reel"),
                ("libsnd3", "synthese audio"),
        ("libsynth2", "synthese audio"),
        ("cellSysutil", "cellWebBrowser : navigateur integre (dans cellSysutil)"),
        ("cellPrintUtility", "impression / captures"),
        ("cellBGDLUtility", "cellBgdl : telechargement en arriere-plan"),
        ("cellSubDisplay", "PSP/Vita comme second ecran"),
        ("cellCrossController", "Cross-Controller"),
        ("cellRtcAlarm", "reveils programmes"),
        ("cellSysconfExtUtility", "cellSysconf : configuration systeme"),
        ("cellSpursJq", "job queue SPURS"),
        ("cellSail", "lecteur multimedia haut niveau"),
    ]
    rows = []
    seen_curated = set()
    for i, (name, why) in enumerate(curated, 1):
        if name in seen_curated:
            continue
        seen_curated.add(name)
        if name not in mods:
            near = [k for k in mods if k.startswith(name)]
            name = near[0] if near else name
        m = mods.get(name, {"fns": 0, "stubs": 0, "imported": 0, "games": set()})
        rows.append([i, f"`{name}`", m["fns"], m["stubs"],
                     data["ours_by_module"].get(name, 0),
                     len(m["games"]), why])
    A(md_table(["rang", "module", "fns RPCS3", "stubs RPCS3", "nous", "jeux", "pourquoi"], rows))
    A("")
    A("Le rang n'est pas une mesure : c'est un jugement sur la frequence")
    A("d'appel dans un titre PS3 commercial. La colonne `nous` et la colonne")
    A("`jeux` sont, elles, des comptes.")
    A("")

    A("## 8. Limites de ce releve")
    A("")
    A("- Les noms et NIDs viennent du registre RPCS3 ; un NID calcule a partir")
    A("  du nom ne prouve pas que la console exporte ce nom, seulement que")
    A("  RPCS3 le fait.")
    A("- `chez nous` compte une fonction presente, pas une fonction correcte :")
    A("  les ecarts de comportement sont dans `01-ecarts.md`.")
    A("- L'usage est mesure sur la table d'imports statique des EBOOT ; un")
    A("  appel atteint par pointeur de fonction n'y figure pas. Les sites `sc`")
    A("  mesures par `tools/inventory.py` donnent un second signal pour lv2.")
    A("- Aucune donnee de jeu, aucune cle, aucun `.rap`/`.rif` n'entre ici.")
    A("")
    open(path, "w").write("\n".join(L) + "\n")


_SC_INDEX = {}


def sc_by_name_of(data):
    global _SC_INDEX
    if not _SC_INDEX:
        _SC_INDEX = {v["name"]: int(k) for k, v in data["ours_sc"].items()}
    return _SC_INDEX


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--rpcs3", default="/root/Dev/ps3/refs/rpcs3")
    ap.add_argument("--tree", default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    ap.add_argument("--lle-table", default="",
                    help="generated ppu/table.cpp of a port: its ExportEntry "
                         "rows say what the lifted firmware images serve")
    ap.add_argument("--game", action="append", default=[])
    args = ap.parse_args(argv)
    if not args.game:
        print("at least one --game name=inventory.json is required", file=sys.stderr)
        return 2
    data = build(args)
    outdir = os.path.join(args.tree, "docs", "conformite", "data")
    os.makedirs(outdir, exist_ok=True)
    ser = dict(data)
    ser["modules"] = {k: {**v, "games": sorted(v["games"])} for k, v in data["modules"].items()}
    ser["games"] = {k: {"file": v["file"], "rows": v["rows"]} for k, v in data["games"].items()}
    json.dump(ser, open(os.path.join(outdir, "console-map.json"), "w"), indent=1, default=str)
    emit_markdown(data, os.path.join(args.tree, "docs", "conformite", "00-inventaire.md"))
    print("modules", data["rpcs3_modules"], "functions", data["rpcs3_functions"],
          "stubs", data["rpcs3_stubs"], "ours_hle", data["ours_hle"])
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
