#!/bin/sh
# check-repartition.sh -- prove that a different chunking is only a different packing.
#
#   ./check-repartition.sh <tree-a/ppu> <tree-b/ppu>
#
# The two trees must have been produced by the same lift (same functions, same
# bodies) with different grouping. Every function is keyed by its entry address
# and hashed on its own text -- the body plus its hook wrapper, exactly the bytes
# the emitter writes -- so a difference in WHERE a function landed cannot hide one
# in WHAT it says.
#
# Exit 0 means: same set of functions, same md5 for each, different files.
set -eu
if [ $# -lt 2 ]; then
    echo "usage: $0 <tree-a/ppu> <tree-b/ppu>" >&2
    exit 2
fi
python3 - "$1" "$2" <<'PY'
import hashlib, os, re, sys

MARK = b"static void f_"
NAME = re.compile(rb"static void f_([0-9a-f]{8})_body\(")

def functions(tree):
    """entry address -> md5 of that function's text, plus file statistics."""
    out = {}
    files = 0
    biggest = ("", 0)
    total = 0
    for base, _, names in os.walk(tree):
        for n in sorted(names):
            # One or more digits: a bounded grouping can produce more than 999
            # files for a title, and a [0-9]{3} pattern silently skipped those.
            if not n.endswith(".cpp") or not re.search(r"_[0-9]+\.cpp$", n):
                continue
            p = os.path.join(base, n)
            blob = open(p, "rb").read()
            files += 1
            total += len(blob)
            if len(blob) > biggest[1]:
                biggest = (n, len(blob))
            starts = [m.start() for m in re.finditer(re.escape(MARK), blob)]
            for i, s in enumerate(starts):
                e = starts[i + 1] if i + 1 < len(starts) else len(blob)
                block = blob[s:e].rstrip(b"\n")
                m = NAME.match(block)
                if not m:
                    sys.exit("%s: a block does not start with a function name: %r"
                             % (p, block[:60]))
                key = int(m.group(1), 16)
                if key in out:
                    sys.exit("%s: function f_%08x appears twice" % (p, key))
                out[key] = hashlib.md5(block).hexdigest()
    return out, files, total, biggest

a, fa, ta, ba = functions(sys.argv[1])
b, fb, tb, bb = functions(sys.argv[2])
print("A: %d file(s), %d byte(s), biggest %s (%d)" % (fa, ta, ba[0], ba[1]))
print("B: %d file(s), %d byte(s), biggest %s (%d)" % (fb, tb, bb[0], bb[1]))
print("functions: A %d, B %d" % (len(a), len(b)))
only_a = sorted(set(a) - set(b))
only_b = sorted(set(b) - set(a))
differ = sorted(k for k in set(a) & set(b) if a[k] != b[k])
if only_a:
    print("only in A (%d): %s" % (len(only_a), " ".join("f_%08x" % k for k in only_a[:8])))
if only_b:
    print("only in B (%d): %s" % (len(only_b), " ".join("f_%08x" % k for k in only_b[:8])))
if differ:
    print("differ (%d): %s" % (len(differ), " ".join("f_%08x" % k for k in differ[:8])))
if only_a or only_b or differ:
    sys.exit(1)
same_files = fa == fb and ta == tb
print("SAME FUNCTIONS: %d, every body md5 equal%s"
      % (len(a), "" if not same_files else " -- and the same files, so this was not a repartition"))
PY
