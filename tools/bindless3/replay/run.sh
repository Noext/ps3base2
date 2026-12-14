#!/bin/sh
# Equivalence + call-count proof for bindless3b, off console.
#
#   WGPU_INCLUDE=/path/to/wgpu-native/include ./build.sh
#   ./run.sh
#
# Four runs of the SAME binary and the same deterministic replay (4 frames, 900
# draws, 300 texture sets, 4 units):
#   outA  PS3BASE_BINDLESS=0            per-draw bind groups (the base, SSBO2)
#   outB  default                       one bind group per pass (bindless3b)
#   outP  PS3BASE_BINDLESS_PERDRAW=1    forced per-draw fallback, same layout
#   outC  PS3BASE_WGPU_CHUNK_DRAWS=400  three staging windows per image
# compare.py hashes the per-draw footprint (constants by size+content, every
# unit's texture content and sampler state, resolved through the record for the
# bindless legs) and the draw order/geometry, and requires them to be IDENTICAL.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
cd "$HERE"
rm -rf outA outB outP outC
mkdir -p outA outB outP outC
PS3BASE_WGPU=1 PS3BASE_BINDLESS=0 ./replay_b3b outA 4 900 300 > base.log 2> base.err
PS3BASE_WGPU=1 ./replay_b3b outB 4 900 300 > bl.log 2> bl.err
PS3BASE_WGPU=1 PS3BASE_BINDLESS_PERDRAW=1 ./replay_b3b outP 4 900 300 > perd.raw.log 2> perd.err
PS3BASE_WGPU=1 PS3BASE_WGPU_CHUNK_DRAWS=400 ./replay_b3b outC 4 900 300 > chunk400.raw.log 2> chunk.err
printf 'baseline: '; grep -o 'setbg=[0-9]*' base.log | paste -sd' ' -
printf 'bindless: '; grep -o 'setbg=[0-9]*' bl.log | paste -sd' ' -
if grep -q 'replay: ERROR' base.err bl.err perd.err chunk.err; then echo "mock errors present"; fi
python3 compare.py outA outB
python3 compare.py outA outP
python3 compare.py outA outC
