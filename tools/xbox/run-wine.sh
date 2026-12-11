#!/bin/sh
# tools/xbox/run-wine.sh -- run a Windows build under Wine, with vkd3d-proton.
#
#   tools/xbox/run-wine.sh --config <game xbox.env> --exe build-win/ps3base.exe \
#                          [--seconds 120] [--frames DIR]
#
# Why Wine: it is the only way to see the Windows binary execute before a
# console exists, and it runs on the Linux build machine. It is NOT the console:
# D3D12 comes from vkd3d-proton on top of Vulkan, timings are not the console's,
# and anything the console restricts (1 Go, 45 % GPU) is not reproduced.
#
# vkd3d-proton: the D3D12 implementation Wine uses. Install it once per prefix:
#   VKD3D_VER=2.14 ; curl -L -o /tmp/vkd3d.tar.zst \
#     https://github.com/HansKristian-Work/vkd3d-proton/releases/download/v$VKD3D_VER/vkd3d-proton-$VKD3D_VER.tar.zst
#   tar --zstd -xf /tmp/vkd3d.tar.zst -C /tmp
#   cp /tmp/vkd3d-proton-$VKD3D_VER/x64/*.dll "$WINEPREFIX/drive_c/windows/system32/"
#   WINEDLLOVERRIDES="d3d12=n,b" wineboot -u
# The override is what makes d3d12.dll resolve to vkd3d-proton instead of Wine's
# stub. Without it a D3D12 program stops at device creation with
# DXGI_ERROR_UNSUPPORTED, which reads like a driver problem and is not one.
set -eu

die() { echo "xbox-wine: $*" >&2; exit 1; }

CONFIG=""
EXE=""
SECONDS_TO_RUN=120
FRAMES=""

while [ $# -gt 0 ]; do
    case "$1" in
        --config) CONFIG=$2; shift 2 ;;
        --exe) EXE=$2; shift 2 ;;
        --seconds) SECONDS_TO_RUN=$2; shift 2 ;;
        --frames) FRAMES=$2; shift 2 ;;
        -h|--help) sed -n '2,20p' "$0"; exit 0 ;;
        *) die "unknown argument: $1" ;;
    esac
done

[ -n "$EXE" ] || die "--exe is required"
[ -f "$EXE" ] || die "no such executable: $EXE"
# shellcheck source=/dev/null
# POSIX `sh`'s `.' searches PATH when the name has no slash, so `. config.env`
# fails even when the file is in the current directory. Absolutise first.
abs_config() {
    case "$1" in
        /*) printf '%s\n' "$1" ;;
        *) printf '%s/%s\n' "$(pwd)" "$1" ;;
    esac
}
if [ -n "$CONFIG" ]; then
    CONFIG=$(abs_config "$CONFIG")
    # shellcheck source=/dev/null
    [ -f "$CONFIG" ] && . "$CONFIG"
fi

export WINEPREFIX=${WINEPREFIX:-$HOME/.wine-xbox}
export WINEDEBUG=${WINEDEBUG:--all}
[ -d "$WINEPREFIX" ] || wineboot -i

# The game reads its files through the VFS; give it the disc folder explicitly.
if [ -n "${XBOX_DATA_DIR:-}" ] && [ -d "$XBOX_DATA_DIR" ]; then
    PS3BASE_DISC_DIR=$(cd -- "$XBOX_DATA_DIR" && pwd)
    export PS3BASE_DISC_DIR
    echo "== disc: $PS3BASE_DISC_DIR"
fi
if [ -n "$FRAMES" ]; then
    mkdir -p "$FRAMES"
    export PS3BASE_DUMP_FRAMES=200 PS3BASE_FRAME_DIR="$FRAMES"
fi

echo "== wine $EXE for ${SECONDS_TO_RUN}s"
timeout --foreground "$SECONDS_TO_RUN" wine "$EXE"
rc=$?
# timeout(1) returns 124 when the run was still alive at the end: that is the
# SUCCESS shape for a game (it does not exit by itself). A crash returns 1-127.
case $rc in
    0)   echo "== the program exited by itself" ;;
    124) echo "== still running at ${SECONDS_TO_RUN}s (expected shape)" ; rc=0 ;;
    *)   echo "== exited early: rc=$rc (read the log, do not guess)" ;;
esac
exit $rc
