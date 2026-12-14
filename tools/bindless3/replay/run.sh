#!/bin/sh
# Equivalence + call-count proof for bindless3, off console.
#
#   ./run.sh
#
# Two runs of the SAME binary and the same deterministic replay (4 frames,
# 900 draws, 300 texture sets, 4 units): PS3BASE_BINDLESS=0 is the per-draw bind
# group path, default is the one-bind-group-per-pass path. compare.py hashes the
# per-draw footprint (constants by size+content, every unit's texture content and
# sampler state, resolved through the record for the bindless leg) and the draw
# order/geometry, and requires the two to be IDENTICAL.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
cd "$HERE"
rm -rf outA outB
mkdir -p outA outB
PS3BASE_WGPU=1 PS3BASE_BINDLESS=0 ./replay_b3 outA 4 900 300 > base.log 2> base.err
PS3BASE_WGPU=1 ./replay_b3 outB 4 900 300 > bl.log 2> bl.err
printf 'baseline: '; grep -o 'setbg=[0-9]*' base.log | paste -sd' ' -
printf 'bindless: '; grep -o 'setbg=[0-9]*' bl.log | paste -sd' ' -
if grep -q 'replay: ERROR' base.err bl.err; then echo "mock errors present"; fi
python3 compare.py
