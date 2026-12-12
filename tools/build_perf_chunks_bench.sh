#!/bin/bash
# Construit le banc perf_chunks_bench dans un bac Harbor GPU.
#   tools/build_perf_chunks_bench.sh [WGPU_DIR]
# Voie normale : CMake (cible perf_chunks_bench). Si l'arbre n'a pas les
# sources generees (out/ppu, out/spu -- elles viennent du disque du titre et ne
# sont jamais versionnees), la configuration echoue ; on compile alors les six
# unites du banc directement, ce qui est exactement ce que la cible CMake lie.
# Le banc ne touche ni PPU ni SPU : la replique directe ne change pas ce qui est
# mesure, elle evite seulement d'exiger des sources absentes.
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WGPU_DIR="${1:-${WGPU_DIR:-/workspace/wgpu}}"
BUILD="${BUILD:-$ROOT/build-bench}"
mkdir -p "$BUILD"
if cmake -S "$ROOT" -B "$BUILD" -DWGPU_DIR="$WGPU_DIR" -DCMAKE_BUILD_TYPE=Release \
        -DPS3BASE_EXPORT_GATE=OFF > "$BUILD/cmake.log" 2>&1 &&
   cmake --build "$BUILD" --target perf_chunks_bench -j 8; then
  echo "built via cmake: $BUILD/perf_chunks_bench"
  exit 0
fi
echo "cmake indisponible (sources generees absentes) : compilation directe" >&2
g++ -O2 -std=c++17 -DPS3BASE_HAVE_WGPU=1 \
  -I"$ROOT/runtime/include" -I"$ROOT/runtime/src" -I"$WGPU_DIR/include" \
  "$ROOT/tools/perf_chunks_bench.cpp" \
  "$ROOT/runtime/src/gpu/wgpu_backend.cpp" \
  "$ROOT/runtime/src/gpu/overlay.cpp" \
  -o "$BUILD/perf_chunks_bench" \
  -L"$WGPU_DIR/lib" -lwgpu_native -lpthread -ldl -Wl,-rpath,"$WGPU_DIR/lib"
echo "built directly: $BUILD/perf_chunks_bench"
