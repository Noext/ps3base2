#!/bin/bash
# Rejeu hors console du levier ringmap : mock WebGPU deterministe, 4 trames x
# 900 draws, aucune carte, aucun pilote, aucun run de jeu.
#
#   tools/replay-ringmap/run.sh                # base 76ae9448 vs arbre courant
#   BASE=28a08209 tools/replay-ringmap/run.sh  # mesure un autre point de depart
#   ARM_REF=28a08209 tools/replay-ringmap/run.sh  # bras pris dans un commit connu
#                                                 # (temoin negatif : doit DIFF)
#
# Produit, pour chaque bras, frame{0..3}.{ppm,reads,ubytes,staging,stream} et
# une ligne de compteurs. compare.py imprime SAME/DIFF par flux contre la base.
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=${SRC:-$(cd "$HERE/../.." && pwd)}
WGPU_DIR=${WGPU_DIR:-/w/deps/wgpu-native/include}
BASE=${BASE:-76ae9448}
WD=${WD:-/tmp/replay-ringmap}
mkdir -p "$WD/h" "$WD/out"

git -C "$SRC" show "$BASE:runtime/src/gpu/wgpu_backend.cpp" > "$WD/h/base_wgpu_backend.cpp" || exit 2
if [ -n "${ARM_REF:-}" ]; then
  git -C "$SRC" show "$ARM_REF:runtime/src/gpu/wgpu_backend.cpp" > "$WD/h/arm_wgpu_backend.cpp" || exit 2
  echo "== bras = $ARM_REF (commit)"
else
  cp "$SRC/runtime/src/gpu/wgpu_backend.cpp" "$WD/h/arm_wgpu_backend.cpp"
fi

INC="-I $SRC/runtime/include -I $SRC/runtime/src -I $SRC/runtime/src/gpu -I $WGPU_DIR"
build() { # build <backend.cpp basename> <exe>
  g++ -std=c++20 -O1 -DPS3BASE_HAVE_WGPU -DPS3BASE_WGPU_MOCK -include "$HERE/win_shim.h" \
      $INC "$WD/h/$1_wgpu_backend.cpp" "$HERE/mock_webgpu.cpp" "$HERE/stubs.cpp" \
      "$HERE/replay_main.cpp" "$SRC/runtime/src/frametimeline.cpp" -o "$WD/out/replay_$2" || exit 3
}

echo "== build ($SRC, base $BASE)"
build base base
build arm arm

run() { # run <exe> <dir> [env...]
  local exe=$1 dir=$2; shift 2
  rm -rf "$WD/out/$dir"; mkdir -p "$WD/out/$dir"
  ( cd "$WD/out" && env PS3BASE_WGPU=1 "$@" "./replay_$exe" "$dir" 4 0 \
      > "$dir/stdout.txt" 2> "$dir/stderr.txt" )
  echo "== $dir"
  sed -e 's/^/   /' "$WD/out/$dir/stdout.txt"
}

run base base
run arm  arm
run arm  armhist PS3BASE_RING_MAP=0

echo "== comparaisons (sha256 des flux, base = $BASE)"
python3 "$HERE/compare.py" "$WD/out/base" "$WD/out/arm"    "arm/mappe"
python3 "$HERE/compare.py" "$WD/out/base" "$WD/out/armhist" "arm/PS3BASE_RING_MAP=0"
echo "== sortie dans $WD/out"
