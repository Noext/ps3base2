#!/usr/bin/env python3
"""Error codes used by the runtime, checked against the reference.

Two questions, and the second is the one that matters:

1. Does every 0x8XXXXXXX literal in the HLE tree exist anywhere in the
   reference? A number that exists in no module was chosen by hand at least
   once (0x80611201 in cellJpgDecReadHeader) and only the reference found it.

2. Does the constant's VALUE agree with the reference constant of the SAME
   NAME? This is the failure this tree has paid for three times: 0x8002b40b
   (NODATA) standing in for 0x8002b40c (NOTSUPPORTED), 0x80020508 for
   0x80010508, 0x80121300. The same check found, in one pass, CELL_ENOTDIR at
   CELL_ENXIO's value, CELL_ENOTEMPTY at CELL_ESDKVER's, CELL_EROFS at
   CELL_ENOTEMPTY's, CELL_ENAMETOOLONG at CELL_EINPROGRESS's and
   CELL_PRX_ERROR_NOT_STARTED at UNKNOWN_MODULE's. Question 1 answers "yes" for
   every one of those: the numbers exist, bound to a different name. Only a
   name-to-value comparison sees it.

Question 2 lives in tools/gen-error-code-table.py --check, because that script
also generates the frozen table in tests/error_codes.cpp: one matcher, so the
check and the committed table can never disagree. Question 1 is here.

Exit status: 0 clean, 1 a name/value disagreement or an unexplained literal,
77 no reference tree (a skip, not a green), 2 nothing to check.
"""
import glob
import os
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

REF_CANDIDATES = [
    ROOT / 'refs' / 'rpcs3',
    ROOT.parent.parent / 'rpcs3',
    Path('/root/Dev/ps3/refs/rpcs3'),
    Path('/root/Dev/rpcs3'),
]
if os.environ.get('PS3BASE_REFS'):
    REF_CANDIDATES.insert(0, Path(os.environ['PS3BASE_REFS']))

PAT = re.compile(r'0x8[0-9a-f]{7}', re.I)
BLOCK = re.compile(r'/\*.*?\*/', re.S)
LINE_COMMENT = re.compile(r'//[^\n]*')

# Bases, not codes: ORed with an index, never returned bare.
ALLOWED_ABSENT = {
    '0x80760000': 'CELL_FIBER_ERROR(n) base, ORed with the error class',
    '0x80410a00': 'SPURS job error base (refs/.../Emu/Cell/lv2/lv2.cpp:1034)',
}


def strip_comments(text):
    """Drop comments before looking for literals.

    cellGame.cpp records 0x8002cb0e in a comment that says, in as many words,
    "which is not a cellGame code at all" -- history, not a return value.
    """
    return LINE_COMMENT.sub('', BLOCK.sub('', text))


def codes(paths):
    out = set()
    for p in paths:
        try:
            out.update(c.lower() for c in PAT.findall(strip_comments(open(p, errors='replace').read())))
        except OSError:
            pass
    return out


def main():
    ref = next((c for c in REF_CANDIDATES if (c / 'rpcs3' / 'Emu').is_dir()), None)
    if ref is None:
        print('check-error-codes: NO REFERENCE FOUND -- checked nothing.')
        print('  looked in: %s' % ', '.join(str(c) for c in REF_CANDIDATES))
        print('  set PS3BASE_REFS to a directory that contains rpcs3/Emu/Cell.')
        print('  This is a skip (exit 77), not a clean result: the previous version')
        print('  returned 0 here, so a checkout without refs/ looked green.')
        return 77
    print('check-error-codes: reference %s' % ref)

    used = codes(glob.glob(str(ROOT / 'runtime' / 'src' / 'hle' / '*.cpp')))
    ref_codes = codes(glob.glob(str(ref / 'rpcs3' / '**' / '*.h'), recursive=True) +
                      glob.glob(str(ref / 'rpcs3' / '**' / '*.cpp'), recursive=True))
    missing = sorted(c for c in used if c not in ref_codes)
    unexpected = [c for c in missing if c not in ALLOWED_ABSENT]
    print('literals: %d in the HLE runtime, %d in the reference, %d absent (%d unexplained)'
          % (len(used), len(ref_codes), len(missing), len(unexpected)))
    for c in missing:
        files = [Path(p).name for p in glob.glob(str(ROOT / 'runtime' / 'src' / 'hle' / '*.cpp'))
                 if c in strip_comments(open(p, errors='replace').read()).lower()]
        print('  %s  %-20s %s' % (c, ', '.join(sorted(set(files))) or '?',
                                  ALLOWED_ABSENT.get(c, 'NOT A KNOWN BASE')))

    table = subprocess.run([sys.executable, str(ROOT / 'tools' / 'gen-error-code-table.py'), '--check'],
                           cwd=str(ROOT), capture_output=True, text=True)
    problems = [l for l in table.stdout.splitlines() if l.strip()]
    print('name/value: %s' % ('%d constant(s) disagree' % len(problems) if problems
                              else 'every pinned constant agrees with its reference name'))
    for p in problems:
        print('  ' + p)
    if table.returncode not in (0, 1):
        print('check-error-code: the generator failed (rc=%d): %s'
              % (table.returncode, table.stderr.strip()))

    return 1 if (problems or unexpected or table.returncode not in (0, 1)) else 0


if __name__ == '__main__':
    sys.exit(main())
