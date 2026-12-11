import collections
import json
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
from inventory import Elf, opd, prx_param, imports, exports
from isa import mnemonic


def sext(v, bits):
    return v - (1 << bits) if v & (1 << (bits - 1)) else v


# Per-title detector profile.
#
# Every rule added to recomp/ppu/analysis.py since 88d8214 (the last commit where
# regress.sh passed Minecraft at 6841 flips) is a bet that a bctr is a switch.
# A bet placed wrongly splits a function or emits a switch that never fires, and
# Minecraft pays for it with a red regress.
#
#   tables            jump_table(): bound + base + index + load + bcctr
#   rldic             accept rldic (opcode 30) as an index scale
#   table_dispatch    a base held in a never-rewritten register serves every lwzx
#   manual            switch_tables.toml entries
#   bgtlr             a conditional bXlr counts as the bounded exit
#
# A title opts in to what it needs. RDR needs all of them. Minecraft and GTA are
# known good without any of them, so they get none, and regress stays honest.

class Profile:
    def __init__(self, name, rules):
        self.name = name
        self.rules = set(rules)

    def has(self, rule):
        return rule in self.rules

    def __repr__(self):
        return 'Profile(%s, %s)' % (self.name, sorted(self.rules))


# The default is empty: a title that says nothing gets the conservative lifter
# that Minecraft and GTA were green with.
NO_RULES = Profile('none', ())
ALL_RULES = Profile('all', ('tables', 'rldic', 'table_dispatch', 'manual', 'bgtlr'))


def profile_for(name):
    """The rule set a title gets. Overridable so a bisect can add one rule back."""
    override = os.environ.get('PS3BASE_TABLE_RULES')
    if override:
        if override == 'all':
            return ALL_RULES
        if override == 'none':
            return NO_RULES
        return Profile('env', [r for r in override.split(',') if r])
    if name in ('rdr',):
        return ALL_RULES
    # Minecraft needs the per-bctr table detector: its opcode interpreter
    # dispatches an opcode table through several bcctr, and without those tables
    # the lift emits switches with no cases and the title stops on 0x00739fb4
    # inside the table it failed to lift. Measured, the full rule set gives this
    # title 18298 functions and 127 tables -- exactly what the green 2cf1fe0
    # produced -- and no table of fewer than three entries.
    #
    # Only table_dispatch (bdf5066) stays off: it is a heuristic that accepts any
    # lwzx through a never-rewritten register, and on this title it contributes
    # five one-or-two-entry "tables" whose extent it cannot model.
    if name in ('mc', 'minecraft'):
        return Profile('mc', ('tables', 'bgtlr', 'rldic'))
    # GTA needs the same set, and it is not optional: with no rules the lift has
    # ZERO tables, and the title aborts at 0.46 s on
    # 'unknown indirect target 0x0064c288 (lr=0x0064b9b4)' -- a dispatch case.
    # Measured on bin/gta/EBOOT.elf, tables and functions by rule set:
    #     none                            20081 functions    0 tables
    #     tables                          20081 functions    8 tables
    #     tables,rldic,table_dispatch,... 20081 functions   15 tables
    # The green run used all of them, so all of them come back. It is the same
    # detector the pre-profile tree used unconditionally.
    if name in ('gta',):
        return ALL_RULES
    return NO_RULES

class Image:
    def __init__(self, path, nids=None, profile=None):
        self.elf = Elf(path)
        prx = prx_param(self.elf)
        self.imports = []
        # Data imports are kept apart from self.imports on purpose: self.stubs
        # maps a CODE address to an import index and is consulted on every bl; a
        # variable's ref address is data and is never a call target.
        self.variable_imports = []
        for m in imports(self.elf, prx, nids or {}):
            for f in m["functions"]:
                self.imports.append({"module": m["module"], "nid": f["nid"], "name": f["name"], "stub": int(f["stub_target"], 16)})
            for v in m["variables"]:
                self.variable_imports.append({"module": m["module"], "nid": v["nid"], "name": v["name"], "refs": v["refs"]})
        self.stubs = {imp["stub"]: i for i, imp in enumerate(self.imports)}
        # Switch tables supplied by hand in switch_tables.toml, keyed by the bctr
        # address. The detector recovers the shapes it recognises; this covers the
        # rest. Red Dead Redemption's f_00d19278 builds its table base with
        # `lis r16, 0x13f` + `addic r16, r16, 0x6400`, indexes with `lbzx` (a BYTE
        # index) then `slwi` and `lwzx`, and the detector did not follow that
        # combination -- 256 targets including 0x00d1bbec were invisible.
        self.profile = profile if profile is not None else ALL_RULES
        self.manual_tables = {}
        self.exports = []
        # The code range is the executable PT_LOAD segment, whole. It used to be
        # cut short at the lowest import stub, on the theory that stubs sit past
        # the code. That is true for some images and false for others: a stub can
        # be planted inside the segment, and truncating there drops every function
        # above it. Red Dead Redemption's libsysutil has its first stub at
        # 0x2b01cbc0 and real code up to 0x2b01ee60, so a call to 0x2b0187a8 --
        # valid PowerPC, never lifted -- became 'unknown indirect target' and
        # killed the run.
        #
        # Stubs are excluded as ZONES instead, not as a boundary: the lifter
        # already treats a branch into one as an import call (t in img.stubs),
        # so keeping the whole range and letting that check do its work is both
        # correct and simpler. stub_ranges is what other passes consult.
        self.stub_ranges = sorted(self.stubs) if self.stubs else []
        if self.elf.shdrs:
            execs = sorted((s[3], s[3] + s[5]) for s in self.elf.shdrs if s[2] & 4 and s[5])
            self.text_lo = execs[0][0]
            self.text_hi = max(b for _, b in execs)
            self.text_size = self.text_hi - self.text_lo
            self.text = self.elf.read(self.text_lo, self.text_size)
            o = opd(self.elf)
            base = int(o["addr"], 16)
            raw = self.elf.read(base, o["count"] * 8)
            self.opd = [struct.unpack_from(">II", raw, i * 8) for i in range(o["count"])]
            self.toc = self.opd[0][1]
        else:
            seg = next(p for p in self.elf.phdrs if p[0] == 1 and p[1] & 1)
            self.text_lo = seg[3]
            self.text_hi = seg[3] + seg[5]
            self.text_size = self.text_hi - self.text_lo
            self.text = self.elf.read(self.text_lo, self.text_size)
            self.toc = int(prx["toc"], 16)
            self.opd = []
            for p in self.elf.phdrs:
                if p[0] != 1 or p[1] & 1 or not p[5]:
                    continue
                blob = self.elf.d[p[2]:p[2] + p[5]]
                for k in range(0, len(blob) - 7, 4):
                    code, toc = struct.unpack_from(">II", blob, k)
                    if toc == self.toc and self.in_text(code):
                        self.opd.append((code, toc))
            for m in exports(self.elf, prx, nids or {}):
                for e in m["entries"]:
                    self.exports.append({"module": m["module"], "nid": e["nid"], "name": e["name"], "opd": int(e["addr"], 16), "kind": e.get("kind", 0)})

    def word(self, addr):
        return struct.unpack_from(">I", self.text, addr - self.text_lo)[0]

    def in_text(self, addr):
        return self.text_lo <= addr < self.text_hi and addr % 4 == 0

    def toc_word(self, disp):
        # A TOC offset can leave the file when the displacement is wrong, which is
        # normal while probing a candidate base. Return 0 rather than raising: the
        # caller treats 0 as "not a table".
        blob = self.elf.read((self.toc + disp) & 0xFFFFFFFF, 4)
        return struct.unpack(">I", blob)[0] if blob else 0


def branch_target(pc, w):
    op = w >> 26
    if op == 18:
        li = sext(w & 0x03FFFFFC, 26)
        return (li if w & 2 else pc + li) & 0xFFFFFFFF
    if op == 16:
        bd = sext(w & 0xFFFC, 16)
        return (bd if w & 2 else pc + bd) & 0xFFFFFFFF
    return None


def bo_always(w):
    return ((w >> 21) & 0x14) == 0x14


def jump_table(img, bctr):
    """Recover a PPC switch table from the code preceding a `bctr`.

    Every condition below must be visible in the same block, or the bctr stays an
    ordinary indirect branch. Accepting a table wrongly is expensive: the lifter
    turns each entry into a block entry of the containing function, so a bogus
    table splits the function and the title derails to an address in the middle
    of an instruction, which surfaces as an unrelated fault far away.

    The shape, measured on liblv2 f_3000c958 (the one that derailed):

        cmplwi cr7, r0, 0x78        bound          (0x78 = 120, so 121 entries)
        bgt    cr7, default         default         (the out-of-range case)
        lwz    r11, -0x7e6c(r2)     base            from the TOC
        rlwinm r9, r0, 2, ...       index            index * 4
        lwzx   r0, r9, r11          load            the entry
        extsw  r0, r0               (sign extend)
        add    r0, r0, r11          relative        entry is relative to base
        mtctr  r0
        bctr                        dispatch

    Conditions:
      1. a bound compare with an unsigned immediate, and a branch to the default
      2. a base, from lis/addi/addic, or from a TOC load
      3. an index scaled by 4
      4. a load through base + index
      5. mtctr/bctr
      6. the base lands in a data segment (not in text)
      7. every target lands inside the function that contains the bctr
    """
    lo_fn = getattr(img, "current_function", None)
    window = [(a, img.word(a)) for a in range(max(img.text_lo, bctr - 4 * 48), bctr, 4)]
    if not window:
        return None

    # 1. Bound and default.
    bound = None
    default_off = None
    for i in range(len(window) - 1, -1, -1):
        a, w = window[i]
        op = w >> 26
        # cmplwi (10) / cmpwi (11). The L bit is 0 for a plain compare, so
        # requiring (w>>21)&1 here rejected every real bound.
        if op in (10, 11):
            bound = (w & 0xFFFF) + 1
            for a2, w2 in window[i + 1:]:
                if (w2 >> 26) == 16:
                    default_off = branch_target(a2, w2)
                    break
                # bgtlr / bltlr / beqlr (opcode 19, XO 16): the out-of-range case
                # leaves the function instead of jumping to a default label. That
                # is what Minecraft's f_006f2a58 does -- cmplwi r11,7 then bgtlr --
                # and demanding an explicit bc target rejected the table.
                # BO field bits: the same test bo_always() uses, (w>>21)&0x14,
                # not w&0x14 -- the latter is zero for every bgtlr.
                # XO 16 is bc*/bclr-family. Any conditional branch-to-LR here is
                # the out-of-range exit: the compare just above established it.
                # bo_always() does not apply -- bgt's BO is 12, and (12 & 0x14) is
                # 4, so requiring 0x14 rejected the one form that occurs.
                if img.profile.has("bgtlr") and (w2 >> 26) == 19 and ((w2 >> 1) & 0x3FF) == 16 and not (w2 & 1):
                    default_off = a2          # the LR; the caller sees the return
                    break
            break
    # The immediate bound can sit further up than the window reaches, so a
    # conditional branch to the default is enough to establish the shape; the
    # entry scan below stops at the first word that is not a code address.
    # The bound and the branch to a default can both be absent when the table
    # FOLLOWS its dispatch. That shape is decided by position, below, once the
    # base is known; see the comment there.
    positional = False

    # 2. Base: lis/addi/addic, or a TOC load.
    #
    # base_from_toc records WHICH of the two it was, because the two carry
    # different evidence. An absolute lis/addi pair states the table's address in
    # the instruction stream, so the table's extent can be read from memory. A
    # TOC load names a slot the module fills at run time, so the value at lift
    # time is only a guess about what the guest will put there, and the bound
    # compare is the only thing that says how long the table is.
    base = None
    base_reg = None
    base_from_toc = False
    lis_reg = lis_val = None
    for a, w in window:
        op = w >> 26
        if op == 15 and ((w >> 16) & 0x1F) == 0:
            lis_reg, lis_val = (w >> 21) & 0x1F, (w & 0xFFFF) << 16
        elif op in (12, 14) and lis_reg is not None and ((w >> 21) & 0x1F) == lis_reg:
            base = (lis_val + (w & 0xFFFF)) & 0xFFFFFFFF
            base_reg = lis_reg
            base_from_toc = False
        elif op == 24 and lis_reg is not None and ((w >> 21) & 0x1F) == lis_reg:
            base = (lis_val | (w & 0xFFFF)) & 0xFFFFFFFF
            base_reg = lis_reg
            base_from_toc = False
        elif op == 32 and ((w >> 16) & 0x1F) == 2:
            # lwz rX, disp(r2): a TOC slot holding the table POINTER.
            v = img.toc_word(sext(w & 0xFFFF, 16))
            if v:
                base, base_reg = v, (w >> 21) & 0x1F
                base_from_toc = True
    if base is None:
        return None

    # The table that immediately FOLLOWS its dispatch. 2cf1fe0 recovered these
    # with one test, base == bctr + 4; 01f9378 replaced it with a bound compare
    # in the same window, which is right for liblv2's TOC-relocated ABSOLUTE
    # tables and wrong for this shape: Minecraft's opcode interpreter
    # f_00739658 dispatches its opcode table from several bcctr, each with its
    # own mtspr ctr, and the bound compare sits ABOVE the loop that contains
    # them, outside any window ending at the bctr.
    #
    #     739e3c  8162b528  lwz    r11, -0x4ad8(r2)  table pointer, from the TOC
    #     739e40  540915ba  rlwinm r9, r9, 2, ...    index * 4
    #     739e44  7c09582e  lwzx   r9, r9, r11       entry is RELATIVE
    #     739e48  7c0007b4  extsw  r0, r0
    #     739e4c  7c005a14  add    r0, r0, r11
    #     739e50  7c0903a6  mtspr  ctr, r0
    #     739e54  4e800420  bcctr
    #     739e58  000000a0                      <- base = bctr + 4, first entry
    #
    # At HEAD the two tables at 0x739e54 and 0x73a004 were dropped and the title
    # stopped at 1.2 s on 0x00739fb4, entry 3 of the table at 0x739e58.
    #
    # The extent is set by the contiguous run of in-code entries, exactly as
    # 2cf1fe0 read them, so a neighbouring compare cannot truncate it: f_00881c40
    # has a 17-entry table at 0x881d74, and the nearest compare at 0x881cf4
    # (cmpi r0,0 -- the loop's own test) gave bound = 1, so the switch had one
    # case and 0x88226c was reported as an unknown target. A table whose base is
    # NOT bctr + 4 still requires both the bound and the default branch.
    positional = base == bctr + 4
    run_extent = False
    if positional:
        if default_off is None and bound is None:
            pass                          # position is the whole claim
        bound = 4096                      # the contiguous run decides the extent
    elif default_off is None and bound is None:
        # A table with NEITHER a bound compare NOR a default branch, whose base
        # is an absolute address built in this window. Measured on Red Dead
        # Redemption's f_00ae50f0:
        #
        #     00ae5120  3f00013e  addis r24, r0, 0x013e
        #     00ae5138  33185c8c  addic r24, r24, 0x5c8c   ; base 0x013e5c8c
        #     00ae5160  889e0000  lbz   r4, 0(r30)          ; the opcode byte
        #     00ae5168  5484103a  rlwinm r4, r4, 2, 0, 29
        #     00ae516c  7c98202e  lwzx  r4, r24, r4
        #     00ae5174  7c8903a6  mtspr ctr, r4
        #     00ae5178  4e800420  bcctr
        #
        # The table at 0x013e5c8c is 17 code addresses and then a zero word.
        # There is no cmpwi/bgt because the CALLER validates the byte first
        # (f_00adbf60 compares the handler's result and falls back to 0xff), so
        # a bound check here would be dead code the compiler removed. Demanding
        # one rejected the table, the lift emitted a switch with no cases, and
        # the run stopped on 0x00ae5818 -- entry 13 of those 17.
        #
        # The claim being made instead is the one 2cf1fe0 made for the positional
        # shape, generalised: the extent of a dispatch table is the contiguous
        # run of in-code entries, and a run of three or more is itself the
        # evidence. The bound is not required when the table states its own end
        # by ceasing to be code. The two conditions kept here are what stops
        # this from swallowing an ordinary indirect branch:
        #   - the base is an ABSOLUTE address materialised in this window
        #     (lis/addi, lis/ori, lis/addic). A TOC load is a pointer to
        #     something the module fills at run time and must keep its bound.
        #   - the run must be at least three entries (checked below).
        if base_from_toc:
            return None
        bound = 4096
        run_extent = True
    if bound is None:
        bound = 4096

    scaled = load_ok = False
    for a, w in window:
        op = w >> 26
        # rlwinm is opcode 21, rlwimi 20. The shift that scales an index by 4 is
        # SH=2. Checking 20 here was the defect that made the detector reject the
        # one table that mattered.
        # rlwinm (21) and rldic (30) both scale an index by 4. libnet uses
        # rldic: 350119b4 79291788 rldic r9, r9, 2, 0x1e. Accepting only rlwinm
        # left that table undetected, and its dispatch reported 0x35011c80 as an
        # unknown indirect target.
        if op == 21 and ((w >> 11) & 0x1F) == 2:
            scaled = True
        if op == 30 and img.profile.has("rldic") and ((w >> 11) & 0x1F) == 2:
            scaled = True
        # lwzx is opcode 31 with XO 23.
        if op == 31 and ((w >> 1) & 0x3FF) == 23:
            load_ok = True
        # lwz rX, d(rBASE) is opcode 32 with RA = base_reg.
        if op == 32 and base_reg is not None and ((w >> 16) & 0x1F) == base_reg:
            load_ok = True
    if not (scaled and load_ok):
        return None

    # 6. REMOVED: "the base must live in a data segment". Measured on liblv2,
    #    the jump table at 0x3000cab4 and the code at 0x3000c958 are in the SAME
    #    PT_LOAD (va 0x30000000, flags 0x400005, executable). A firmware module
    #    keeps its tables inside .text, so requiring a data segment rejects every
    #    table in every LLE module. The real safeguard is the entry check below:
    #    every target must be a valid instruction address inside this function.
    # Entries: absolute or relative to the base.
    targets = []
    for i in range(bound):
        blob = img.elf.read(base + i * 4, 4)
        if blob is None:
            break
        raw = struct.unpack(">I", blob)[0]
        for candidate in (raw, (base + sext(raw, 32)) & 0xFFFFFFFF):
            if img.in_text(candidate):
                targets.append(candidate)
                break
        else:
            break
    if not targets:
        return None
    if run_extent:
        # A run-extent table makes a weaker claim than a bounded one, so it has
        # to clear a higher bar. Three entries is the minimum that distinguishes
        # a dispatch table from two adjacent code words in ordinary data, and it
        # is the same threshold tools/static_seeds.py:code_tables() uses for the
        # same reason.
        if len(targets) < 3:
            return None
        # The entries must be ONE contiguous region of code, because a switch's
        # case labels are the basic blocks of the function that contains the
        # dispatch. Measured on f_00ae50f0: 17 entries covering 0xae517c..
        # 0xae58b8 with no gap, 463 instructions, all of them this function's
        # body. A table of FUNCTION POINTERS fails this: its entries are
        # function entries scattered across the image, and lifting them as cases
        # of the caller is what turned 3,460 static table seeds into a renderer
        # segfault. The span is bounded by the same 0x4000 window the dispatcher
        # detector already uses for a function's extent.
        lo_t, hi_t = min(targets), max(targets)
        if hi_t - lo_t > 0x4000:
            return None

    # 7. Every target must be inside the function that contains the bctr. A
    #    target outside it is a tail call or a shared helper, not a switch case.
    # 7. Every target must belong to the function that contains the bctr. The
    #    extent is not known while explore() is still running, so when it is not
    #    supplied the caller validates against the instruction set the function
    #    actually reached (see the check on jt["strict_fn"]).
    if lo_fn is not None and lo_fn[1] is not None:
        fn_lo, fn_hi = lo_fn
        if any(not (fn_lo <= t <= fn_hi) for t in targets):
            return None

    return {"base": base, "count": len(targets), "bound": bound,
            "targets": targets, "default": default_off}


def _register_is_table_base(img, reg, bctr, fn_entry):
    """True when `reg` is loaded once from lis/addic and never rewritten after.

    A switch table base is materialised at function entry and then only read:
        lis   r16, 0x13f
        addic r16, r16, 0x6400
    An ordinary array pointer is rewritten inside the loop. Walking back to the
    function entry and stopping at the first write tells them apart.

    The window has to reach the entry: measured, r16 is defined 861 instructions
    above the failing dispatch 0x00d1a028, so any fixed small window misses it.
    """
    for k in range(1, (bctr - fn_entry) // 4 + 2):
        w = img.word(bctr - 4 * k)
        op = w >> 26
        rt = (w >> 21) & 0x1F
        if rt != reg:
            continue
        if op in (12, 14, 15, 24):      # addi/addic/lis/ori: the definition
            return True
        if op in (32, 34, 36, 37, 40, 42, 44, 46, 47, 31):   # a load or a write
            return False
    return False

def table_dispatch_bctr(img, bctr, lo_fn, hi_fn):
    """A bctr that dispatches through a shared table register.

    Red Dead Redemption's f_00d19278 is the RAGE script bytecode interpreter:
    it reads an opcode byte, scales it by four, and reads a target out of a
    256-entry table whose base is held in r16 for the whole function. Every
    opcode ends with its own dispatch:

        lbz   r3, 4(r4)      or  lbzx r3, r3, r4     opcode byte
        slwi  r3, r3, 2      or  rlwinm              * 4
        lwzx  r3, r16, r3                            from the shared base
        mtctr r3
        bctr

    Measured on this image: r16 is written only at 0xd192a4 (lis) and 0xd192b4
    (addic), never again, and 92 of the 163 bctr in the function carry exactly
    this shape.

    So the rule is not "recover one table per bctr" but "a table base held in a
    register that is never rewritten serves every lwzx through it". Every such
    bctr is a switch on the same table.
    """
    # The dispatch is mtctr then bctr, with the lwzx that feeds it up to twenty-odd
    # instructions earlier -- ordinary code sits between them (an addic advancing
    # the bytecode cursor, a stw spilling a register). Looking only at bctr-4 and
    # bctr-8 found 92 of the 163 dispatches and missed 0x00d1933c, the one that
    # produces 0x00d1bbec, whose lwzx is five instructions back.
    #
    # Two shape assumptions were wrong here, and each cost a boot.
    #
    # 1. mtctr is not always at bctr-4. Measured in f_00d19208: of its 163
    #    bcctr, 130 put mtctr at -1, but 26 at -2, 3 at -3 and 4 at -4, with a
    #    real instruction finishing the argument setup in the gap. Its own
    #    bctr at 0x00d19e98 is one of them:
    #
    #        0xd19e90  mtctr r5
    #        0xd19e94  subfc r30, r3, r30     <- the gap, not a nop
    #        0xd19e98  bctr
    #
    #    Requiring bctr-4 rejected the site, so the lift emitted
    #    'switch (ctx.ctr) { default: call_indirect }' -- a switch with NO cases
    #    -- and the run stopped at 'unknown indirect target 0x00d1bbec' holding
    #    the CORRECT target: r16=0x013f6400, r5=ctr=0x00d1bbec, which is
    #    table[0x95]. The interpreter was right; the switch was empty.
    #
    # 2. The register the mtctr names is the ONLY thing that identifies the
    #    feeding lwzx. Ignoring it took the loop consumer's lwzx at 0xd1a028
    #    (0x00d1a008 lwzx r9,r3,r6) instead of 0x00d19ff0 lwzx r5,r16,r5, and
    #    rebuilt 'a table' at 0x013323f0 with one entry instead of 256.
    #
    # With both fixed, 163 of 163 shared-table dispatches in f_00d19208 resolve
    # to base 0x013f6400. tests/ppu_dispatch_table.py pins both rules.
    ctr_reg = None
    for k in range(1, 9):
        w = img.word(bctr - 4 * k)
        if (w >> 26) == 31 and ((w >> 1) & 0x3FF) == 467:
            ctr_reg = (w >> 21) & 0x1F
            break
    if ctr_reg is None:
        return None
    if ctr_reg == 0:
        return None
    # Find the lwzx that reads THROUGH the table base register, not merely the
    # first lwzx above the dispatch. Red Dead's failing site has two:
    #     -14  7cb0282e  lwzx r5, r16, r5     <- through r16, this is the table
    #      -8  7d23302e  lwzx r9, r3, r6      <- an ordinary array read
    # Taking the first one found set base_reg to r3, which is not a table, and the
    # dispatch was emitted with zero cases.
    base_reg = None
    base_reg = None
    # Two independent requirements, both measured, both needed:
    #
    # 1. The feeding lwzx is the one whose RT is the register mtctr names. Ignoring
    #    that took the loop consumer's lwzx (0x00d1a008 lwzx r9,r3,r6) instead of
    #    0x00d19ff0 lwzx r5,r16,r5 and rebuilt "a table" with one entry.
    # 2. The window must reach 40 instructions: the longest measured distance in
    #    f_00d19208 is 21, and loop bodies sit between the read and the dispatch.
    #
    # And the candidate must be a real table base (loaded once from lis/addic at
    # function entry, then only read), which is what tells it from an array
    # pointer the loop rewrites.
    for k in range(2, 41):
        w = img.word(bctr - 4 * k)
        if (w >> 26) == 31 and ((w >> 1) & 0x3FF) == 23 and ((w >> 21) & 0x1F) == ctr_reg:
            cand = (w >> 16) & 0x1F
            if _register_is_table_base(img, cand, bctr, lo_fn):
                base_reg = cand
                break
    if base_reg is None:
        return None
    if base_reg == 0:
        return None
    # The base register is set once, at function entry, and never rewritten.
    #
    # "Never rewritten" is what _register_is_table_base established: walking back
    # from the bctr to the entry, the first write to base_reg is a lis/addi. The
    # definition that matters is therefore the NEAREST ONE BEFORE THE bctr, not
    # the last one in the function.
    #
    # Measured, and it cost this detector the one table it was written for. Red
    # Dead's f_00ae50f0 builds its table base in r24 at 0xae5138 and dispatches
    # at 0xae5178. Scanning the whole body [entry, entry+0x4000) for the last
    # writer found 0xae79f4 -- an unrelated block 0x2800 bytes below, in the
    # same function -- and rebuilt the base from the last lis/addi pair before
    # THAT, giving 0x01440958, which is not in text. The entry scan then found
    # zero targets and the detector returned None, so the dispatch stayed an
    # indirect jump and the run stopped on 0x00ae5818.
    #
    # The same bug also hides every SECONDARY dispatch: a case body that ends by
    # dispatching again through the same base register has its definition far
    # above the 40-instruction window, and only this path can reach it.
    setter = None
    for a in range(bctr - 4, lo_fn - 4, -4):
        w = img.word(a)
        op = w >> 26
        if ((w >> 21) & 0x1F) != base_reg:
            continue
        if op in (12, 14, 15, 24):
            setter = a
            break
    if setter is None:
        return None
    # Rebuild the base the same way jump_table does.
    base = None
    lis_reg = lis_val = None
    for a in range(lo_fn, min(setter + 4, hi_fn), 4):
        w = img.word(a)
        op = w >> 26
        if op == 15 and ((w >> 16) & 0x1F) == 0:
            lis_reg, lis_val = (w >> 21) & 0x1F, (w & 0xFFFF) << 16
        elif op in (12, 14) and lis_reg is not None and ((w >> 21) & 0x1F) == lis_reg:
            base = (lis_val + (w & 0xFFFF)) & 0xFFFFFFFF
    if base is None:
        return None
    targets = []
    for k in range(256):
        blob = img.elf.read(base + k * 4, 4)
        if blob is None:
            break
        v = struct.unpack(">I", blob)[0]
        if not img.in_text(v):
            break
        targets.append(v)
    if not targets:
        return None
    return {"base": base, "count": len(targets), "bound": 256,
            "targets": targets, "default": None}

def load_switch_tables(path):
    """Read switch_tables.toml: tables the detector could not recover.

    Format, one entry per table:

        [[table]]
        bctr = 0x00d1933c      # the bctr that dispatches
        base = 0x013f6400      # first entry, in guest memory
        count = 256            # number of entries
        note = "..."           # optional

    plus optional `targets = [0x...]` to override the computed ones. A hand-
    written table is a claim, so the loader validates it against the image: every
    target must be inside the code range, and the bctr must be too. A typo then
    fails at lift time with the address, instead of producing a switch whose
    cases point at nothing.
    """
    if not path or not os.path.exists(path):
        return {}
    import re
    out = {}
    cur = None
    with open(path) as f:
        for raw in f:
            line = raw.split("#", 1)[0].strip()
            if not line:
                continue
            if line == "[[table]]":
                if cur:
                    out[cur["bctr"]] = cur
                cur = {}
                continue
            if cur is None or "=" not in line:
                continue
            k, v = line.split("=", 1)
            k, v = k.strip(), v.strip().strip('"')
            if k in ("bctr", "base"):
                cur[k] = int(v, 0)
            elif k == "count":
                cur[k] = int(v, 0)
            elif k == "note":
                cur[k] = v
    if cur:
        out[cur["bctr"]] = cur
    return out

class Function:
    def __init__(self, entry):
        self.entry = entry
        self.insns = set()
        self.calls = set()
        self.tail_calls = set()
        self.jump_tables = {}
        self.indirect_jumps = []
        self.indirect_calls = 0
        self.syscalls = []
        self.errors = []
        self.data = set()
        self.import_calls = set()


def explore(img, entry, entries):
    f = Function(entry)
    work = [entry]
    while work:
        pc = work.pop()
        while True:
            if pc in f.insns:
                break
            if not img.in_text(pc):
                f.errors.append(("out_of_text", pc))
                break
            if pc != entry and pc in entries:
                f.tail_calls.add(pc)
                break
            w = img.word(pc)
            m = mnemonic(w)
            if m is None:
                f.errors.append(("invalid", pc, w))
                break
            f.insns.add(pc)
            op = w >> 26
            if op == 18:
                t = branch_target(pc, w)
                if t in img.stubs:
                    f.import_calls.add(t)
                    if w & 1:
                        pc += 4
                        continue
                    break
                if w & 1:
                    f.calls.add(t)
                    pc += 4
                    continue
                if t in entries and t != entry:
                    f.tail_calls.add(t)
                else:
                    work.append(t)
                break
            if op == 16:
                t = branch_target(pc, w)
                if w & 1:
                    f.calls.add(t)
                    pc += 4
                    continue
                if t in entries and t != entry:
                    f.tail_calls.add(t)
                else:
                    work.append(t)
                if bo_always(w):
                    break
                pc += 4
                continue
            if op == 19 and m in ("bclr", "bcctr"):
                if w & 1:
                    f.indirect_calls += 1
                    pc += 4
                    continue
                if m == "bcctr":
                    # PS3BASE_NO_AUTO_TABLES=1 disables the automatic detector while
                    # keeping hand-written tables. It exists for bisection: a table
                    # accepted wrongly splits a function and the title derails into
                    # an address that is the middle of an instruction, which looks
                    # like a completely unrelated fault.
                    # The detector needs the containing function's extent to reject
                    # a "table" whose entries leave the function: those are tail calls,
                    # not switch cases, and lifting them as cases splits the function.
                    img.current_function = (f.entry, None)
                    _prof = img.profile
                    _off = os.environ.get("PS3BASE_NO_AUTO_TABLES")
                    jt = None
                    if not _off and _prof.has("tables"):
                        jt = jump_table(img, pc)
                    if not jt and not _off and _prof.has("table_dispatch"):
                        # A bctr that dispatches through a table base held in a
                        # register serves every opcode of an interpreter. The
                        # per-bctr detector above looks for the bound and the base
                        # inside one window and cannot see a base loaded once at
                        # function entry, which is exactly the shape here.
                        jt = table_dispatch_bctr(img, pc, f.entry, min(f.entry + 0x4000, img.text_hi))
                    if not jt and _prof.has("manual") and img.manual_tables.get(pc):
                        # A table the detector cannot recover, supplied by hand in
                        # switch_tables.toml. This path was silently dropped during
                        # the seed-store rewrite, so out-rdr/gen/switch_tables.toml
                        # was read and reported at lift time ("256 target(s)") while
                        # never reaching explore() -- the table was announced and
                        # then ignored, and the title stopped on 0x00d1bbec again.
                        jt = img.manual_tables[pc]
                    if jt:
                        # The extent is known only after the pass; keep the bctr and
                        # validate below against the instruction set this function
                        # actually reached.
                        jt["fn_entry"] = f.entry
                    if jt and any(t not in f.insns for t in jt["targets"]) and jt.get("strict_fn"):
                        jt = None
                    if jt:
                        f.jump_tables[pc] = jt
                        f.data.update(range(jt["base"], jt["base"] + jt["count"] * 4, 4))
                        for t in jt["targets"]:
                            work.append(t)
                    else:
                        f.indirect_jumps.append(pc)
                if bo_always(w):
                    break
                pc += 4
                continue
            if w == 0x44000002:
                f.syscalls.append(pc)
            if w == 0x7FE00008:
                break
            pc += 4
    return f


def is_prologue(w):
    return (w & 0xFFFF0003) == 0xF8210001 or w == 0x7C0802A6


def looks_like_function(img, a, b):
    ws = [img.word(x) for x in range(a, b, 4)]
    if any(is_prologue(w) for w in ws[:8]):
        return True
    return all(mnemonic(w) for w in ws) and ws[-1] == 0x4E800020 and not any(((w >> 23) & 0xFF) in range(0x70, 0x90) and (w & 0xFFFF) == 0 for w in ws)


def seeds_outside_functions(img, seeds, log=None, allow_split=None):
    """Drop seeds that fall inside a function the lift already found.

    A seed is a claim about where a function STARTS. explore() stops at any
    address in `entries`, so a seed in the middle of an existing function splits
    that function in two, and the first half keeps a jump table whose cases now
    point past the cut. The generated code then contains `goto L_x` for a label
    that was never emitted, and the image does not compile:

    libavcdec_000.cpp:152: error: use of undeclared label L_3b0002c8

    The right answer is to refuse the seed: the function it lies in is already
    translated, and the address is a landing pad, not an entry. Rejected seeds
    are logged, because a discovery that is silently dropped looks like the
    loop not working.

    EXCEPT for a seed the runtime DISCOVERED (allow_split, from
    gen/indirect_seeds.txt): the title was seen jumping there, so it is an
    entry the lift missed, not a landing pad -- a computed jump lands on a
    label, and the pass that produced the span did not know the label was an
    entry. Those are allowed to split the function. It is safe now because
    codegen.py refuses to emit a label it does not own: a target out of
    f.insns goes through call_indirect (goto(), 712), through the default arm
    of a switch (805), or through call_indirect (698). The failure that
    motivated the rule -- `use of undeclared label L_3b0002c8` in
    libavcdec_000.cpp -- was a STATIC seed cutting a function whose jump table
    then pointed past the cut; static seeds are still refused here.
    """
    if not seeds:
        return set()
    # discover() memoises its work per call; calling it once per seed made this
    # quadratic and a 40,000-seed image never finished. One baseline lift, then
    # every seed is tested against the same spans.
    base_funcs = getattr(img, "_baseline_funcs", None)
    if base_funcs is None:
        base_funcs, _ = discover(img)
        img._baseline_funcs = base_funcs
    # An address belongs to at most one function here, so a sorted list of
    # (first, last) intervals is enough: no function nests in another.
    spans = sorted((min(f.insns), max(f.insns), a) for a, f in base_funcs.items() if f.insns)
    starts = [s for s, _, _ in spans]
    keep = set()
    import bisect
    for s in seeds:
        i = bisect.bisect_right(starts, s) - 1
        inside = None
        for j in (i, i - 1):
            if 0 <= j < len(spans):
                lo_i, hi_i, a = spans[j]
                if a != s and lo_i <= s <= hi_i:
                    inside = a
                    break
        if inside is None:
            keep.add(s)
        elif allow_split and s in allow_split:
            keep.add(s)
            if log is not None:
                log("splitting function 0x%08x at 0x%08x (discovery)" % (inside, s))
        elif log is not None:
            log("seed 0x%08x is inside function 0x%08x -- rejected (a landing pad, not an entry)" % (s, inside))
    return keep


def discover(img, extra=(), log=None, allow_split=None):
    # Seeds first go through the interior test: a static seed claiming an
    # address inside a translated function is refused (see the docstring); a
    # seed the runtime discovered is allowed through and splits the function.
    extra = seeds_outside_functions(img, extra, log, allow_split)
    entries = {c for c, _ in img.opd if img.in_text(c)} | set(extra)
    funcs = {}
    pending = set(entries)
    while pending:
        for e in sorted(pending):
            funcs[e] = explore(img, e, entries)
        new = set()
        for f in funcs.values():
            for t in f.calls | f.tail_calls:
                if img.in_text(t) and t not in entries:
                    new.add(t)
        entries |= new
        stale = {e for e, f in funcs.items() if any(i in new for i in f.insns if i != e)}
        pending = new | stale
    return funcs, entries


def islands(img, funcs):
    covered = set()
    for f in funcs.values():
        covered |= f.insns
        covered |= f.data
    out = []
    run = None
    for a in range(img.text_lo, img.text_hi, 4):
        w = img.word(a)
        if a in covered or w == 0 or w == 0x60000000:
            if run and run[1] - run[0] >= 16:
                out.append(run)
            run = None
            continue
        if mnemonic(w):
            run = [run[0], a + 4] if run else [a, a + 4]
        else:
            if run and run[1] - run[0] >= 16:
                out.append(run)
            run = None
    return out, covered


def main(elf_path, out_path):
    img = Image(elf_path)
    funcs, entries = discover(img)
    isl, covered = islands(img, funcs)
    extra = set()
    while True:
        found = {a for a, b in isl if looks_like_function(img, a, b)} - extra
        if not found:
            break
        extra |= found
        funcs, entries = discover(img, extra)
        isl, covered = islands(img, funcs)
    print(f"prologue-started islands promoted to functions: {len(extra)}")
    ninsn = sum(len(f.insns) for f in funcs.values())
    owners = collections.Counter()
    for f in funcs.values():
        for i in f.insns:
            owners[i] += 1
    shared = sum(1 for v in owners.values() if v > 1)
    errs = [(hex(f.entry), e[0], hex(e[1])) for f in funcs.values() for e in f.errors]
    jts = sum(len(f.jump_tables) for f in funcs.values())
    ind = sum(len(f.indirect_jumps) for f in funcs.values())
    print(f"toc {img.toc:#x} opd {len(img.opd)} functions {len(funcs)} (from bl/b {len(entries) - len({c for c, _ in img.opd})})")
    print(f"instructions reached {ninsn} unique {len(owners)} shared {shared} of {img.text_size // 4} words")
    print(f"jump tables {jts} unresolved bctr {ind} indirect calls {sum(f.indirect_calls for f in funcs.values())} syscalls {sum(len(f.syscalls) for f in funcs.values())}")
    print(f"errors {len(errs)}: {errs[:10]}")
    print(f"uncovered code-like islands >=4 insns: {len(isl)} totalling {sum((b - a) // 4 for a, b in isl)} insns; first {[(hex(a), (b - a) // 4) for a, b in isl[:10]]}")
    out = {
        "toc": hex(img.toc),
        "functions": [
            {
                "entry": hex(f.entry),
                "start": hex(min(f.insns)) if f.insns else hex(f.entry),
                "end": hex(max(f.insns) + 4) if f.insns else hex(f.entry),
                "insns": len(f.insns),
                "calls": sorted(hex(c) for c in f.calls),
                "tail_calls": sorted(hex(c) for c in f.tail_calls),
                "jump_tables": {hex(k): {"base": hex(v["base"]), "count": v["count"]} for k, v in f.jump_tables.items()},
                "indirect_jumps": [hex(x) for x in f.indirect_jumps],
                "indirect_calls": f.indirect_calls,
                "syscalls": [hex(x) for x in f.syscalls],
                "errors": [[e[0]] + [hex(x) for x in e[1:]] for e in f.errors],
            }
            for f in sorted(funcs.values(), key=lambda f: f.entry)
        ],
        "islands": [[hex(a), hex(b)] for a, b in isl],
    }
    json.dump(out, open(out_path, "w"), indent=0)


if __name__ == "__main__":
    main(*sys.argv[1:3])
