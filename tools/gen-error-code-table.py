#!/usr/bin/env python3
"""Generate the pinned tables in tests/error_codes.cpp, and check them.

Every row is (reference file:line, value, runtime expression), and the VALUE is
read from the reference header, never typed by hand -- AGENTS.md's "never
transcribe a structure, enum or table from memory" applies to this table as
much as to a struct layout.

    python3 tools/gen-error-code-table.py            # print the block
    python3 tools/gen-error-code-table.py --check    # exit 1 if the runtime disagrees

The check is what tools/check-error-codes.py runs; the generator is here so the
table can be rebuilt when a module is added, and so the check and the frozen
table can never disagree about how a constant was matched.
"""
import re
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REF_CANDIDATES = [
    ROOT / 'refs' / 'rpcs3',
    ROOT.parent.parent / 'rpcs3',
    Path('/root/Dev/ps3/refs/rpcs3'),
    Path('/root/Dev/rpcs3'),
]

# runtime file -> (namespace, reference headers that own its code space)
# runtime file -> (namespace, reference headers, tokens that name the module).
# The tokens break ties between reference constants that share a name: only
# cellNetCtl.h declares both CELL_NET_CTL_ERROR_NOT_CONNECTED and
# CELL_NET_CTL_ERROR_NET_CABLE_NOT_CONNECTED, and sceNp.h declares eight
# different *_ERROR_NOT_INITIALIZED.
MODULES = [
    ('runtime/include/runtime/kernel.h', 'lv2', ['ErrorCodes.h'], set()),
    ('runtime/src/hle/savedata_hle.h', 'savedata', ['Modules/cellSaveData.h'], {'savedata'}),
    ('runtime/src/hle/np_hle.h', 'np', ['Modules/sceNp.h', 'Modules/sceNp2.h'], {'np'}),
    ('runtime/src/hle/np_constantes.h', 'np', ['Modules/sceNp.h'], {'np'}),
    ('runtime/src/hle/sysio_hle.h', 'sysio', ['Modules/cellKb.h', 'Modules/cellPad.h',
                                              'Modules/cellMouse.h'], {'kb', 'pad', 'mouse'}),
    ('runtime/src/hle/netctl_hle.h', 'netctl', ['Modules/cellNetCtl.h'], {'net', 'ctl'}),
    ('runtime/src/hle/cellgame_hle.h', 'cellgame', ['Modules/cellGame.h'], {'game'}),
    ('runtime/src/hle/commerce2_hle.h', 'commerce2', ['Modules/sceNpCommerce2.h', 'Modules/sceNp.h'],
     {'commerce2'}),
    ('runtime/src/hle/nptrophy_hle.h', 'trophy', ['Modules/sceNpTrophy.h'], {'trophy'}),
    ('runtime/src/hle/audio_hle.h', 'audio', ['Modules/cellAudio.h'], {'audio'}),
    ('runtime/src/hle/voice_hle.h', 'voice', ['Modules/cellVoice.h'], {'voice'}),
    ('runtime/src/hle/avconf_hle.h', 'avconf', ['Modules/cellVideoOut.h'], {'video', 'out'}),
    ('runtime/src/hle/sysutil_hle.h', 'sysutil', ['Modules/cellSysutil.h', 'Modules/cellVideoOut.h',
                                                  'Modules/cellAudioOut.h', 'Modules/cellMsgDialog.h',
                                                  'Modules/cellOskDialog.h'],
     {'sysutil', 'oskdialog', 'msgdialog', 'bgmplayback'}),
    ('runtime/src/hle/np.cpp', 'npdetail', ['Modules/sceNp.h', 'Modules/sceNp2.h'], {'np'}),
    ('runtime/src/lv2/fs.cpp', 'fs', ['ErrorCodes.h'], set()),
    ('runtime/src/lv2/prx.cpp', 'lv2', ['lv2/sys_prx.h'], {'prx'}),
]

BLOCK = re.compile(r'/\*.*?\*/', re.S)
LINE_COMMENT = re.compile(r'//[^\n]*')

DROP = {'cell', 'sce', 'err', 'error', 'e', 'k', 'hle'}
# Every token any module is known by; used to tell "this constant names its own
# module" (NP_ERR_NOT_INITIALIZED in the Commerce2 header is an NP code) from
# "this constant inherits the file's module" (ERR_NOT_INITIALIZED is Commerce2's).
MODULE_TOKEN_UNIVERSE = set()
DEF = re.compile(r'\b([A-Za-z_][A-Za-z0-9_]*)\s*=\s*'
                 r'(?:static_cast<[^()]*>[^()]*\(\s*)*0x([0-9a-fA-F]{8})')
REF_DEF = re.compile(r'^\s*([A-Z][A-Z0-9_]+)\s*=\s*0x([0-9a-fA-F]{8})')


def _universe():
    out = set()
    for m in MODULES:
        out |= m[3]
    return out


def toks(name):
    return [t for t in re.split(r'_+', name.lower()) if t and t not in DROP]


def ref_index(ref, headers):
    """Every error constant the module's reference headers declare."""
    rows = []
    for h in headers:
        p = ref / 'rpcs3' / 'Emu' / 'Cell' / h
        if not p.exists():
            print('gen-error-code-table: missing %s' % p, file=sys.stderr)
            continue
        for i, line in enumerate(open(p, errors='replace').read().split('\n'), 1):
            m = REF_DEF.match(line)
            # ErrorCodes.h IS the error table: its members are CELL_EROFS,
            # CELL_ENOTDIR, ..., none of which contains the word ERROR.
            if m and ('ERROR' in m.group(1) or Path(h).name == 'ErrorCodes.h'):
                rows.append((m.group(1), int(m.group(2), 16), h, i, set(toks(m.group(1)))))
    return rows


def rows_for(ref, headers_only=False):
    """Return (ref file, line, ref value, expr, runtime value, how) per constant.

    headers_only drops the constants that live in a .cpp anonymous namespace:
    tests/error_codes.cpp can include a header, not a translation unit.
    """
    universe = _universe()
    out = []
    for rel, ns, headers, prefer in MODULES:
        if headers_only and not rel.endswith('.h'):
            continue
        p = ROOT / rel
        if not p.exists():
            continue
        idx = ref_index(ref, headers)
        by_value = defaultdict(list)
        for c in idx:
            by_value[c[1]].append(c)
        parsed = []
        # Comments are stripped first: voice_hle.h writes
        # "not_an_error(): CELL_VOICE_ERROR_DEVICE_NOT_PRESENT = 0x80310812" in
        # prose, and a scan that reads prose invents a constant nothing calls.
        text = LINE_COMMENT.sub('', BLOCK.sub('', open(p, errors='replace').read()))
        for i, line in enumerate(text.split('\n'), 1):
            m = DEF.search(line)
            if not m:
                continue
            name, val = m.group(1), int(m.group(2), 16)
            if not 0x80000000 <= val <= 0x8FFFFFFF:
                continue            # a flag, a size or -1 -- not an error code
            t = set(toks(name))
            if not t:
                continue
            cands = [c for c in idx if t <= c[4]]
            raw = set(re.split(r'_+', name.lower()))
            parsed.append((i, name, val, t, cands, raw))

        for i, name, val, t, cands, raw in parsed:
            if cands:
                # 1. the runtime name says which module: NP_ERR_NOT_INITIALIZED
                #    is sceNp.h's NP_ERROR_NOT_INITIALIZED, while ERR_NOT_INITIALIZED
                #    in the Commerce2 header is Commerce2's.
                # 2. the file's module token.
                # 3. the fewest extra words -- not the most, which would match
                #    CORE_PARSER_ERROR_NOT_INITIALIZED to E_NOT_INITIALIZED.
                own = universe & raw          # module the constant names itself
                def key(c):
                    named = c[4] & universe
                    own_score = 0 if not own else (len(own & named) - len(named - own))
                    return (own_score, bool(prefer & c[4]),
                            -(len(c[4]) - len(t)), -len(c[4]))
                best = max(cands, key=key)
                out.append((best[2], best[3], best[1], '%s::%s' % (ns, name), val,
                            'name ' + best[0]))
                continue
            # The runtime's short name ('BGM_ERR_PARAM') and the SDK's long one
            # ('CELL_SYSUTIL_BGMPLAYBACK_ERROR_PARAM') need not share a token.
            # Pin the value instead, if the module's header holds it once.
            same = by_value.get(val, ())
            if len(same) == 1:
                out.append((same[0][2], same[0][3], val, '%s::%s' % (ns, name), val,
                            'value ' + same[0][0]))
            elif 'err' in name.lower():
                print('gen-error-code-table: %s:%d %s = 0x%08X has no reference name%s'
                      % (rel, i, name, val,
                         '' if not same else ' (value is shared by %d names)' % len(same)),
                      file=sys.stderr)
    return out


def main():
    ref = next((c for c in REF_CANDIDATES if (c / 'rpcs3' / 'Emu').is_dir()), None)
    if ref is None:
        print('gen-error-code-table: NO REFERENCE FOUND, checked nothing', file=sys.stderr)
        return 2
    rows = rows_for(ref, headers_only='--cpp' in sys.argv)
    bad = [r for r in rows if r[4] != r[2]]
    if '--check' in sys.argv:
        for h, ln, ref_val, expr, val, how in bad:
            print('%s is 0x%08X; refs/rpcs3/rpcs3/Emu/Cell/%s:%d says 0x%08X (%s)'
                  % (expr, val, h, ln, ref_val, how))
        return 1 if bad else 0
    print('/* Generated by tools/gen-error-code-table.py from refs/rpcs3. Do not edit\n'
          ' * by hand: rerun the generator, so every value comes from the headers. */')
    for h, ln, ref_val, expr, val, how in rows:
        mark = '' if val == ref_val else '  /* runtime 0x%08X -- WRONG */' % val
        print('    PIN("refs/rpcs3/rpcs3/Emu/Cell/%s:%d", %s, 0x%08X),%s'
              % (h, ln, expr, ref_val, mark))
    print('/* %d row(s), %d wrong */' % (len(rows), len(bad)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
