#!/bin/sh
# Equivalence + call-count proof for bindless40, off console.
#
#   WGPU_INCLUDE=/path/to/wgpu-native/include ./build.sh
#   ./run.sh
#
# Six runs of the SAME binary and the same deterministic replay (4 frames, 900
# draws, 300 sets). Two calibrations of the number of texture units a draw binds:
# 1 (what the console logs show: texmask 0x1 in 71 of 109 samples) and 4 (worst
# case, every unit real).
#   a1  PS3BASE_BINDLESS=0               per-draw bind groups, 1 unit  (base)
#   b1  default                          windows of 32          , 1 unit
#   p1  PS3BASE_BINDLESS_PERDRAW=1       forced per-draw fallback, 1 unit
#   c1  PS3BASE_WGPU_CHUNK_DRAWS=400     three staging windows, 1 unit
#   a4/b4                                the same pair with 4 units
# compare.py hashes the per-draw footprint (constants by size+content, every
# unit's texture content and sampler state, resolved through the record for the
# bindless legs) and the draw order/geometry, and requires them to be IDENTICAL.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
cd "$HERE"
BIN=./replay_b3
rm -rf a1 b1 p1 c1 a4 b4
mkdir -p a1 b1 p1 c1 a4 b4
PS3BASE_WGPU=1 PS3BASE_BINDLESS=0 $BIN a1 4 900 300 1 > base.log 2> base.err
PS3BASE_WGPU=1 $BIN b1 4 900 300 1 > bl.log 2> bindless.err
PS3BASE_WGPU=1 PS3BASE_BINDLESS_PERDRAW=1 $BIN p1 4 900 300 1 > perd.raw.log 2> perd.err
PS3BASE_WGPU=1 PS3BASE_WGPU_CHUNK_DRAWS=400 $BIN c1 4 900 300 1 > chunk400.raw.log 2> chunk.err
PS3BASE_WGPU=1 PS3BASE_BINDLESS=0 $BIN a4 4 900 300 4 > base4.log 2> base4.err
PS3BASE_WGPU=1 $BIN b4 4 900 300 4 > bl4.log 2> bl4.err
printf 'base 1u: '; grep -o 'setbg=[0-9]*' base.log | paste -sd' ' -
printf 'bl   1u: '; grep -o 'setbg=[0-9]*' bl.log | paste -sd' ' -
printf 'bl   4u: '; grep -o 'setbg=[0-9]*' bl4.log | paste -sd' ' -
if grep -q 'ERROR' base.err bl.err perd.err chunk.err base4.err bl4.err; then echo "mock errors present"; exit 1; fi
python3 compare.py a1 b1
python3 compare.py a1 p1
python3 compare.py a1 c1
python3 compare.py a4 b4
