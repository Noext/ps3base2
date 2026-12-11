#!/usr/bin/env python3
"""Generate the RSX method table from the specification in refs/.

Every NV method number the reference declares -- and every number it binds as a
range -- is listed, with its name where the enum gives one. A number outside the
table is what the reference calls invalid: it logs and recovers. This runtime
needs the same table to tell "a register we do not consume" (fine, latch it) from
"a method the console does not have" (a desynchronised FIFO).

refs/rpcs3 is GPL-2 and is read-only: only NUMBERS and NAMES are taken from it,
which are facts about the PS3 hardware. No expression is copied.

Two sources, both required:
  refs/rpcs3/rpcs3/Emu/RSX/gcm_enums.h     enum CellGcmMethod (names + values)
  refs/rpcs3/rpcs3/Emu/RSX/rsx_methods.cpp the methods[] initialiser: the
                                           authoritative "this number exists"
                                           set, since methods[] is filled with
                                           invalid_method and then assigned.

Usage: gen_rsx_method_table.py
"""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REF = os.environ.get("PS3BASE_RSX_SPEC", os.path.join(ROOT, "refs/rpcs3/rpcs3/Emu/RSX"))
OUT = os.environ.get("PS3BASE_RSX_OUT",
                     os.path.join(ROOT, "runtime/include/gpu/rsx_method_table.h"))

ENUM_SRC = os.path.join(REF, "gcm_enums.h")
TABLE_SRC = os.path.join(REF, "rsx_methods.cpp")
FIFO_SRC = os.path.join(REF, "RSXFIFO.h")

SPACE = 0x10000 >> 2  # 16384 method ids: the reference's methods[] size

ENUM_RE = re.compile(r"(\w+)\s*=\s*(0[xX][0-9a-fA-F]+)\s*>>\s*2")


def parse_names():
    src = open(ENUM_SRC, encoding="utf-8", errors="replace").read()
    m = re.search(r"enum CellGcmMethod\s*:\s*u16\s*\{(.*?)\n\t\};", src, re.S)
    if not m:
        raise SystemExit("gen: enum CellGcmMethod not found in %s" % ENUM_SRC)
    ids, names = {}, {}
    for name, val in ENUM_RE.findall(m.group(1)):
        mid = int(val, 16) >> 2
        ids[name] = mid
        names[mid] = name
    if len(names) < 250:
        raise SystemExit("gen: only %d names parsed from %s" % (len(names), ENUM_SRC))
    # The FIFO's own pseudo-methods are bound by rsx_methods.cpp as
    # `FIFO::NAME >> 2` and live in RSXFIFO.h, so the value kept here is the BYTE
    # value the header gives, not the shifted id the enum holds. The 0xBABE....
    # sentinels in the same enum are not method addresses and are not listed.
    fifo = open(FIFO_SRC, encoding="utf-8", errors="replace").read()
    for name, val in re.findall(r"(FIFO_[A-Z_]+)\s*=\s*(0[xX][0-9a-fA-F]+)", fifo):
        raw = int(val, 16)
        ids["FIFO::" + name] = raw
        if raw <= 0xFFFF:
            names[raw >> 2] = "FIFO::" + name
    return ids, names


SAFE_EXPR_RE = re.compile(r"^[A-Za-z0-9_+\-*/()<>\s]*$")
IDENT_RE = re.compile(r"(?<![0-9a-fA-FxX])[A-Za-z_]\w*")


def ev(expr, ids):
    """Evaluate a method-id expression as the reference writes it: NAME,
    `0xNNN >> 2`, `NAME + k`, `8 * 4`. Every identifier must be a declared
    method name; anything else means the reference changed shape and the parse
    must fail loudly rather than emit a wrong table."""
    expr = expr.strip()
    # `FIFO::FIFO_DRAW_BARRIER`: the namespace qualifier is part of the name.
    expr = re.sub(r"FIFO::\w+", lambda m: str(ids[m.group(0)]), expr)
    if not SAFE_EXPR_RE.match(expr):
        raise SystemExit("gen: refusing to evaluate %r" % expr)
    def sub(m):
        name = m.group(0)
        if name not in ids:
            raise SystemExit("gen: unknown identifier %r in %r" % (name, expr))
        return str(ids[name])
    resolved = IDENT_RE.sub(sub, expr)
    if not re.fullmatch(r"[0-9a-fA-FxX+\-*/()<>\s]+", resolved):
        raise SystemExit("gen: refusing to evaluate %r -> %r" % (expr, resolved))
    return int(eval(resolved, {"__builtins__": {}}, {}))


def parse_known(ids):
    """Method ids the reference assigns in s_methods_init.

    methods[] starts as invalid_method; every `methods[X] = ...` assignment and
    every bind_array/bind_range/bind makes X part of the declared space, which is
    precisely what keeps invalid_method unreachable for it.
    """
    src = open(TABLE_SRC, encoding="utf-8", errors="replace").read()
    m = re.search(r"static const bool s_methods_init = \[\]\(\) -> bool(.*?)\n\t\}\(\);", src, re.S)
    if not m:
        raise SystemExit("gen: s_methods_init not found in %s" % TABLE_SRC)
    body = m.group(1)

    known = set()
    for mm in re.finditer(r"methods\[([^\]]+)\]\s*=", body):
        expr = mm.group(1).strip()
        # The helper lambdas themselves write `methods[i] = func;` over a loop
        # variable; that is not a method number.
        if re.fullmatch(r"[a-z]", expr):
            continue
        known.add(ev(expr, ids))
    for mm in re.finditer(r"bind_array\(\s*([^,]+?)\s*,\s*([^,]+?)\s*,\s*([^,]+?)\s*,", body):
        base, step, count = ev(mm.group(1), ids), ev(mm.group(2), ids), ev(mm.group(3), ids)
        known.update(base + i * step for i in range(count))
    for mm in re.finditer(r"bind_range<\s*([^,]+?)\s*,\s*([^,]+?)\s*,\s*([^,]+?)\s*,", body):
        base, step, count = ev(mm.group(1), ids), ev(mm.group(2), ids), ev(mm.group(3), ids)
        known.update(base + i * step for i in range(count))
    for mm in re.finditer(r"\bbind\(\s*([^,]+?)\s*,", body):
        known.add(ev(mm.group(1), ids))
    return known


def main():
    ids, names = parse_names()
    known = parse_known(ids)
    enum_names = {a: n for a, n in names.items() if not n.startswith("FIFO::")}
    if len(known) < 400:
        raise SystemExit("gen: only %d known methods parsed; the table parse is broken" % len(known))
    missing = sorted(n for n in enum_names if n not in known)

    bitmap = [0] * (SPACE // 32)
    for k in known:
        if k < 0 or k >= SPACE:
            raise SystemExit("gen: method id %#x outside the 16 KiB space" % k)
        bitmap[k >> 5] |= 1 << (k & 31)

    out = []
    w = out.append
    w("/* GENERATED by tools/gen_rsx_method_table.py -- do not edit.\n"
      " *\n"
      " * The method ids the reference declares, and their names. A number outside\n"
      " * this table is what the reference calls an invalid method:\n"
      " * rsx_methods.cpp:19-31 logs it and recovers the FIFO. Numbers and names are\n"
      " * facts about the PS3; they are taken from refs/rpcs3, which is otherwise\n"
      " * never used.\n"
      " *\n"
      " * Sources: refs/rpcs3/rpcs3/Emu/RSX/gcm_enums.h (enum CellGcmMethod) and\n"
      " * refs/rpcs3/rpcs3/Emu/RSX/rsx_methods.cpp (the methods[] initialiser).\n"
      " * Regenerate with: tools/gen_rsx_method_table.py\n"
      " */\n"
      "#ifndef PS3BASE_RSX_METHOD_TABLE_H\n"
      "#define PS3BASE_RSX_METHOD_TABLE_H\n\n"
      "#include <cstdint>\n\n"
      "namespace gpu::rsx {\n\n"
      "struct RsxMethodInfo { unsigned addr; const char* name; };\n\n")
    w("/* %d declared method ids; %d names for them. Sorted by address. */\n" % (len(known), len(names)))
    w("static const RsxMethodInfo k_rsx_method_names[] = {\n")
    for k in sorted(names):
        w("    { 0x%04x, \"%s\" },\n" % (k << 2, names[k]))
    w("};\n")
    w("static const unsigned k_rsx_method_names_count = %d;\n\n" % len(names))
    w("/* One bit per method id, indexed by (addr >> 2) & 0x3fff. */\n")
    w("static const std::uint32_t k_rsx_known_methods[%d] = {\n" % len(bitmap))
    for i in range(0, len(bitmap), 8):
        w("    " + " ".join("0x%08x," % v for v in bitmap[i:i + 8]) + "\n")
    w("};\n\n")
    w("/* True when `addr` is a method the console declares. A byte address: the\n"
      " * low two bits are ignored, as the packet header carries a word offset. */\n"
      "inline bool rsx_method_known_raw(std::uint32_t addr)\n"
      "{\n"
      "    const std::uint32_t id = (addr & 0xffffu) >> 2;\n"
      "    return (k_rsx_known_methods[id >> 5] >> (id & 31u)) & 1u;\n"
      "}\n\n"
      "}  // namespace gpu::rsx\n\n"
      "#endif  // PS3BASE_RSX_METHOD_TABLE_H\n")

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w") as f:
        f.write("".join(out))

    print("gen: %d ids declared, %d named, %d enum names not in the declared set"
          % (len(known), len(names), len(missing)))
    for mid in missing:
        print("gen: enum name never assigned: %s (0x%04x)" % (names[mid], mid << 2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
