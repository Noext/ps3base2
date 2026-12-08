#!/usr/bin/env python3
"""Error codes used by the HLE tree that appear in no reference.

The port sometimes has to return an explicit failure without knowing the SDK constant for it, and
0x80611201 was chosen that way in cellJpgDecReadHeader -- a value that exists in no module. It was
found and fixed when the reference was read. This tool keeps the list visible so the next person does
not have to rediscover it: it prints every 0x8XXXXXXX literal in runtime/src/hle that appears in no
header or source of refs/rpcs3.

It does not fail the build. A code can be correct without being in that reference -- the reference is
incomplete. It reports, and the list is expected to shrink as sources are found.

Comment handling. Comments are stripped before the scan. cellGame.cpp records
0x8002cb0e inside a comment that says, in as many words, "which is not a cellGame
code at all" -- history, not a return value, and the tool was asking the reader to
justify a value the file had already explained. Stripping comments took the count
of "codes in the runtime" from 60 to 45: fifteen of them were prose.

One entry is expected to stay, and is not a defect: 0x80760000 in cellFiber.cpp
is the BASE of FIBER_ERROR(n), a macro that ORs an index into it. The codes a
caller can actually receive are 0x80760001, ...02, ...04 and so on, all present in
the reference. The bare base is never returned, so requiring it to exist would be
asking the reference to list a number nothing returns.
"""
import glob
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
REF_CANDIDATES = [ROOT.parent.parent / 'rpcs3', Path('/root/Dev/rpcs3')]
PAT = re.compile(r'0x8[0-9a-f]{7}')


BLOCK = re.compile(r'/\*.*?\*/', re.S)
LINE = re.compile(r'//[^\n]*')


def strip_comments(text):
    """Drop comments before looking for literals.

    cellGame.cpp records 0x8002cb0e in a comment that says, in as many words,
    "which is not a cellGame code at all" -- it is history, not a return value.
    Counting it made the tool ask the reader to justify a value the file already
    explains and does not use. A literal a caller can receive lives in code.
    """
    return LINE.sub('', BLOCK.sub('', text))


def codes(paths):
    out = set()
    for p in paths:
        try:
            out.update(PAT.findall(strip_comments(open(p, errors='replace').read())))
        except OSError:
            pass
    return out


def main():
    used = codes(glob.glob(str(ROOT / 'runtime' / 'src' / 'hle' / '*.cpp')))
    REF = next((c for c in REF_CANDIDATES if c.is_dir()), None)
    if REF is None:
        print('check-error-codes: aucune reference rpcs3 trouvee, rien a comparer')
        return 0
    ref = codes(glob.glob(str(REF / 'rpcs3' / '**' / '*.h'), recursive=True) +
                glob.glob(str(REF / 'rpcs3' / '**' / '*.cpp'), recursive=True))
    missing = sorted(c for c in used if c not in ref)
    print('%d code(s) dans le runtime, %d dans la reference, %d absent(s)'
          % (len(used), len(ref), len(missing)))
    for c in missing:
        files = [Path(p).name for p in glob.glob(str(ROOT / 'runtime' / 'src' / 'hle' / '*.cpp'))
                 if c in open(p, errors='replace').read()]
        print('  %s  %s' % (c, ', '.join(sorted(set(files))) or '?'))
    return 0


if __name__ == '__main__':
    sys.exit(main())