#!/bin/sh
# Build the OFF-CONSOLE replay of the REAL backend (runtime/src/gpu/wgpu_backend.cpp)
# against the recording mock. No GPU, no game: the backend is compiled as is, with
# PS3BASE_WGPU_MOCK which only (a) skips the glslang boot smoke test (no glslang
# headers here) and (b) exposes wgpu_mock_flush_staging() so staged uniform/record
# bytes are materialised before each DrawIndexed — the mock has no queue.
#
#   WGPU_INCLUDE=/path/to/wgpu-native/include ./build.sh
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
WGPU_INCLUDE=${WGPU_INCLUDE:-/w/deps/wgpu-native/include}
g++ -std=c++20 -O1 -DPS3BASE_HAVE_WGPU -DPS3BASE_WGPU_MOCK -DREPLAY_FLUSH_STAGING \
    -include "$HERE/win_shim.h" \
    -I "$ROOT/runtime/include" -I "$ROOT/runtime/src" -I "$ROOT/runtime/src/gpu" -I "$WGPU_INCLUDE" \
    "$ROOT/runtime/src/gpu/wgpu_backend.cpp" \
    "$HERE/mock_webgpu.cpp" "$HERE/stubs.cpp" "$HERE/replay_main.cpp" \
    -o "$HERE/replay_b3"
echo "built $HERE/replay_b3"
