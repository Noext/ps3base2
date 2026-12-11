#!/bin/sh
# tools/xbox/build.sh -- build the platform gate, or the Windows runtime, for a game.
#
#   tools/xbox/build.sh --config /path/to/game/port/xbox.env [--platform-only]
#                       [--runtime /path/to/ps3base] [--build build-win] [-j 4]
#
# --platform-only builds the layer that does not depend on any title (guest
# memory, threads, fibres, crash, clocks) and its tests. Run it FIRST on a new
# game: it is the only build that fails for platform reasons alone.
#
# Without it, the full runtime is configured for Windows x64 through
# cmake/toolchain-mingw64.cmake. That is the gate; the console build is MSVC.
#
# Exit status: 0 built, 1 usage error, 2 configure failed, 3 build failed.
set -eu

die() { echo "xbox-build: $*" >&2; exit "${2:-1}"; }

CONFIG=""
PLATFORM_ONLY=0
RUNTIME=""
BUILD="build-win"
JOBS=4

while [ $# -gt 0 ]; do
    case "$1" in
        --config) CONFIG=$2; shift 2 ;;
        --platform-only) PLATFORM_ONLY=1; shift ;;
        --runtime) RUNTIME=$2; shift 2 ;;
        --build) BUILD=$2; shift 2 ;;
        -j) JOBS=$2; shift 2 ;;
        -h|--help) sed -n '2,16p' "$0"; exit 0 ;;
        *) die "unknown argument: $1" ;;
    esac
done

[ -n "$CONFIG" ] || die "--config <game xbox.env> is required"
[ -f "$CONFIG" ] || die "no such config: $CONFIG"
# shellcheck source=/dev/null
# POSIX `sh`'s `.' searches PATH when the name has no slash, so `. config.env`
# fails even when the file is in the current directory. Absolutise first.
abs_config() {
    case "$1" in
        /*) printf '%s\n' "$1" ;;
        *) printf '%s/%s\n' "$(pwd)" "$1" ;;
    esac
}
CONFIG=$(abs_config "$CONFIG")
# shellcheck source=/dev/null
. "$CONFIG"

: "${XBOX_GAME_NAME:?XBOX_GAME_NAME missing from $CONFIG}"
: "${XBOX_TITLE_ID:?XBOX_TITLE_ID missing from $CONFIG}"

if [ -z "$RUNTIME" ]; then
    # The scripts live in <runtime>/tools/xbox, so the runtime is two levels up.
    RUNTIME=$(cd -- "$(dirname -- "$0")/../.." && pwd)
fi
[ -f "$RUNTIME/CMakeLists.txt" ] || die "$RUNTIME is not a ps3base checkout"

echo "== $XBOX_GAME_NAME ($XBOX_TITLE_ID) -- runtime $RUNTIME"
echo "== build directory: $RUNTIME/$BUILD"

if [ "$PLATFORM_ONLY" = 1 ]; then
    echo "== platform gate only (no lifted code, no GPU)"
    cmake -S "$RUNTIME" -B "$RUNTIME/$BUILD" -G Ninja \
          -DPS3BASE_PLATFORM_ONLY=ON \
          -DCMAKE_TOOLCHAIN_FILE="$RUNTIME/cmake/toolchain-mingw64.cmake" \
          -DCMAKE_BUILD_TYPE=RelWithDebInfo || exit 2
else
    echo "== full runtime, Windows x64"
    # The generated lift is where the title's code comes from; the build refuses
    # to configure without it, on purpose.
    GENERATED="${XBOX_GENERATED_DIR:-out/ppu}"
    [ -f "$RUNTIME/$GENERATED/table.cpp" ] || die "no lift in $RUNTIME/$GENERATED (run the game's lift first)"
    cmake -S "$RUNTIME" -B "$RUNTIME/$BUILD" -G Ninja \
          -DCMAKE_TOOLCHAIN_FILE="$RUNTIME/cmake/toolchain-mingw64.cmake" \
          -DCMAKE_BUILD_TYPE=RelWithDebInfo \
          -DPS3BASE_GENERATED_DIR="$RUNTIME/$GENERATED" \
          -DPS3BASE_PROFILE="${XBOX_PROFILE:-}" \
          ${XBOX_CMAKE_ARGS:-} || exit 2
fi

cmake --build "$RUNTIME/$BUILD" -j "$JOBS" || exit 3
echo "== ok: $RUNTIME/$BUILD"
