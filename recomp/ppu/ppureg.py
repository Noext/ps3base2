"""Guest GPRs in locals instead of ctx.gpr[] (PS3BASE_PPUREG).

Why
---
The lifted code touches every guest register through ``ctx.gpr[i]``.  ``ctx``
is a reference to memory the compiler knows nothing about, and the guest loads
and stores it emits go through ``base``, an arbitrary ``uint8_t*``.  Every
``ppu::ld32(base, ea)`` therefore *may* write ``ctx.gpr[]`` as far as GCC is
concerned, so each register value is flushed before a load and reloaded after
it.  That is the cost the profiler attributes to the PPU thread: not the
arithmetic, the register traffic around it.

With PS3BASE_PPUREG=1 (default) a lifted body keeps the registers it touches in
plain locals::

    static void f_x_body(ppu::Context& ctx, uint8_t* base) {
        uint64_t g3 = ctx.gpr[3];
        uint64_t g4 = ctx.gpr[4];
        ... body with g3/g4 ...
        goto ppu_epi;
    ppu_epi:
        ctx.gpr[3] = g3;
        ctx.gpr[4] = g4;
    }

The locals' addresses never escape, so GCC keeps them in registers across the
guest loads and stores and spills them to its own frame only when it runs out
of host registers.

Correctness
-----------
``ctx.gpr[]`` must be coherent at every point where anything other than this
body can look at it.  That is exactly a call: ``call_import``/``call_indirect``
(the callee and the HLE read and write the register file), a generated function
call, ``syscall``, ``trap``, ``unimplemented`` and ``hook_inline``.  Every such
site gets a full write-back before it and a full reload after it, so a callee
always sees and leaves the real Context.  ``return`` becomes a jump to the
epilogue so there is no path out of the body that skips the write-back.

Three shapes need more than "write back, call, reload" -- getting them wrong
corrupts the run, not just slows it:

* a call the following instruction returns from (``f_x(ctx, base); return;``)
  is a tail call.  The callee has already left the whole guest register file,
  r3 included, in ``ctx``; jumping to the epilogue would write the *pre-call*
  locals back over it, losing every return value (270 sites, 174 with r3
  local).  It returns straight out: no reload, no epilogue.
* a call under an unbraced ``if (...)`` (``if (c) ppu::trap(...)``): the
  write-back is spliced *inside* the test, so without braces it guards only
  its first store and the call runs unconditionally -- for ``trap`` that is
  ``std::abort()`` (14 sites).  The whole site is wrapped in braces.
* a call that ends a braced block is followed by ``}``, not by ``return``: the
  reload must stay inside the block, or the code after it reads stale locals
  (10 sites).  ``}`` is not an exemption.

Out of scope on purpose
-----------------------
CR, XER, LR, CTR and the FPRs stay in the Context.  CR is a struct of four
bitfields read and written by short inline helpers (``cr_set``, ``bc_cond``);
a local copy would have to be marshalled at each of those, which is more work
than the memory access it replaces.  LR/CTR/XER are touched at a fraction of
the rate of the GPRs (2.6M ``ctx.gpr`` against 135k ``ctx.lr``).

Second-level register allocation
--------------------------------
A body is rewritten only when the traffic it adds cannot exceed the traffic it
removes: ``refs * ratio >= used * (2 + 2 * calls)``, where ``refs`` counts the
``ctx.gpr[]`` accesses of the body, ``used`` the distinct registers it touches
and ``calls`` the boundary sites above.  Small wrappers that mostly call out
keep the plain code, where a write-back of 20 registers per call would cost
more than the few accesses it saves.  ``PS3BASE_PPUREG_RATIO`` tunes the
budget (default 2).

Kill switch
-----------
``PS3BASE_PPUREG=0`` at *generation* time restores the plain code.  There is no
runtime switch: the two forms are different C++, so the variant is a separate
DLL, identified by its build id.

Standalone use, to re-emit an already lifted tree without the guest ELF::

    python3 recomp/ppu/ppureg.py out-gta/ppu
"""

import os
import re
import sys

ENABLED = os.environ.get("PS3BASE_PPUREG", "1") != "0"
RATIO = float(os.environ.get("PS3BASE_PPUREG_RATIO", "2"))

EPI = "ppu_epi"

_REFS = re.compile(r"ctx\.gpr\[(\d+)\]")
_VARIDX = "ctx.gpr[i]"
# Boundary statements: everything here runs as its own statement, so a write-back
# goes in front of it and a reload after it.
_CALL = re.compile(
    r"ppu::(?:call_import|call_indirect|syscall|trap|unimplemented)\("
    r"|\bf_[0-9a-f]{8}\(ctx, base\)")
# The inline hook is the one boundary that sits inside an expression, as the
# right-hand side of an &&. A statement cannot be spliced into that, so the
# whole test is rewritten to guard the same call in its own block. The flag is
# still read at the hook site on every execution -- the write-back must not ride
# on the common path of an instruction whose hook is almost always disarmed.
_HOOK = re.compile(
    r"if \(ppu::hook_flags\[([^\]]+)\]\[([^\]]+)\] && ppu::hook_inline\(ctx, base, (0x[0-9a-f]+)\)\) \{ ?\}")
# A call that the next statement returns from. Only this exempts the reload:
# the tail is returned straight out of the body (see rewrite()).
_TAIL = re.compile(r"\s*goto " + re.escape(EPI) + r";")
# The text between the last statement/block delimiter and a boundary: when it
# is an ``if (...)`` header, the boundary is the guarded statement and the
# write-back/reload must be braced around it.
_GUARD = re.compile(r"(?:\s*else\s+)?\s*if\s*\(.*\)\s*", re.S)

SYNC = "\x01"
RELOAD = "\x02"

# Frozen per body: BODY_RE is the emitter's own shape (see codegen.Emitter.function),
# so a body never contains a line holding a lone closing brace.
BODY_RE = re.compile(
    r"(static void f_[0-9a-f]{8}_body\(ppu::Context& ctx, uint8_t\* base\) \{\n)"
    r"(.*?)"
    r"(\n\}\n)", re.S)

stats = {"fn": 0, "on": 0, "off_gate": 0, "off_loop": 0, "off_done": 0,
         "refs": 0, "refs_on": 0, "regs": 0, "sites": 0}


def rewrite(body):
    """Rewrite one lifted body. `body` is the text between its braces."""
    stats["fn"] += 1
    if not ENABLED or EPI + ":" in body:
        stats["off_done"] += 1
        return body
    if _VARIDX in body:
        # lmw/stmw walk a register range with a loop variable; a set of named
        # locals cannot be indexed. Leave those bodies alone (they are rare).
        stats["off_loop"] += 1
        return body
    hits = _REFS.findall(body)
    if not hits:
        return body
    used = sorted({int(h) for h in hits})
    sites = len(_CALL.findall(body)) + len(_HOOK.findall(body))
    stats["refs"] += len(hits)
    if len(hits) * RATIO < len(used) * (2 + 2 * sites):
        stats["off_gate"] += 1
        return body

    text = body.replace("return;", "goto " + EPI + ";")
    text = _HOOK.sub(
        r"if (ppu::hook_flags[\1][\2]) { " + SYNC
        + r" if (ppu::hook_inline(ctx, base, \3)) {} " + RELOAD + " }", text)

    # Write the Context back before every boundary and reload after it.
    out = []
    pos = 0
    for m in _CALL.finditer(text):
        if m.start() < pos:
            continue
        semi = text.find(";", m.end())
        if semi < 0:
            continue
        # Is this boundary the statement of an unbraced ``if (...)``?  Then the
        # write-back and the reload belong inside braces with it: spliced bare,
        # the test guards only the first store and the call runs unconditionally.
        seg = text[max(text.rfind(c, 0, m.start()) for c in "\n;{}") + 1:m.start()]
        guard = _GUARD.fullmatch(seg) is not None
        tail = _TAIL.match(text, semi + 1)
        out.append(text[pos:m.start()])
        if guard:
            out.append("{ ")
        out.append(SYNC)
        out.append(text[m.start():semi + 1])
        if guard:
            out.append(RELOAD)
            out.append(" }")
        elif not tail:
            out.append(RELOAD)
        if tail:
            # Tail call: the callee has left the whole guest register file in
            # ctx, r3 included. The epilogue would write the pre-call locals
            # back over it, so the body returns straight out instead. No
            # reload could help here -- nothing after the return reads them.
            out.append(" return;")
            pos = tail.end()
        else:
            pos = semi + 1
    out.append(text[pos:])
    text = "".join(out)

    text = _REFS.sub(lambda m: "g" + m.group(1), text)
    sync = " ".join("ctx.gpr[%d] = g%d;" % (i, i) for i in used) + " "
    reload_ = " " + " ".join("g%d = ctx.gpr[%d];" % (i, i) for i in used)
    text = text.replace(SYNC, sync).replace(RELOAD, reload_)

    prologue = "\n".join("    uint64_t g%d = ctx.gpr[%d];" % (i, i) for i in used)
    epilogue = "\n".join("    ctx.gpr[%d] = g%d;" % (i, i) for i in used)
    tail = (EPI + ":\n" + epilogue) if ("goto " + EPI + ";") in text else epilogue

    stats["on"] += 1
    stats["refs_on"] += len(hits)
    stats["regs"] += len(used)
    stats["sites"] += sites
    return prologue + "\n" + text + "\n" + tail


def main(path):
    total = 0
    changed = 0
    for root, _, names in os.walk(path):
        for name in sorted(names):
            if not name.endswith(".cpp"):
                continue
            fp = os.path.join(root, name)
            with open(fp, "r", encoding="utf-8", errors="surrogateescape") as fh:
                src = fh.read()

            def sub(m):
                nonlocal changed
                new = rewrite(m.group(2))
                if new is not m.group(2):
                    changed += 1
                return m.group(1) + new + m.group(3)

            dst = BODY_RE.sub(sub, src)
            total += 1
            if dst != src:
                with open(fp, "w", encoding="utf-8", errors="surrogateescape") as fh:
                    fh.write(dst)
    print("files=%d changed=%d" % (total, changed))
    print("bodies=%d rewritten=%d (loop=%d gate=%d) refs=%d rewritten_refs=%d (%.1f%%)"
          % (stats["fn"], stats["on"], stats["off_loop"], stats["off_gate"],
             stats["refs"], stats["refs_on"],
             100.0 * stats["refs_on"] / max(1, stats["refs"])))
    print("regs=%d boundary_sites=%d" % (stats["regs"], stats["sites"]))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: ppureg.py <generated-ppu-dir>")
    main(sys.argv[1])
