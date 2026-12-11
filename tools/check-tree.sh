#!/bin/sh
# check-tree.sh -- refuse to publish anything that is not ours.
#
# A lighter copy of the port's tools/check-tree.sh. The runtime repository is
# shared by several titles, so it does not carry game material by design, but it
# CAN carry a personal path in a comment: one was found in
# runtime/include/runtime/wgpu_map.h (/root/Dev/ps2-web-recomp/...), and nothing
# in this repository would have refused it. That is what this catches.
#
# Usage: tools/check-tree.sh   (run from anywhere)
set -eu
cd "$(dirname "$0")/.."

fail=0
report() { echo "REFUSED: $*" >&2; fail=1; }

# A personal path in a comment or a string. The rules forbid committing one;
# a reader who follows it lands on a machine that is not theirs.
# Source only. The scratch RESULTS-*.md files and AGENTS.md carry machine paths
# by design (they document where a build ran) and are pre-existing on main; this
# check is for SOURCE, where a reader who follows a path lands on a machine that
# is not theirs.
for f in $(git ls-files '*.cpp' '*.h'); do
    [ -f "$f" ] || continue
    if grep -nE '/root/|/home/[a-z]+/' "$f" 2>/dev/null; then
        report "$f: a personal path"
    fi
done

if [ "$fail" -ne 0 ]; then
    echo "check-tree: REFUSED" >&2
    exit 1
fi
echo "check-tree: clean"
exit 0
