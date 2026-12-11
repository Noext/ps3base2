#!/bin/sh
# Build the UWP shell (Grove.exe) for the Xbox, from Linux.
#
# WHY THIS SCRIPT EXISTS: this source tree is the ONE home of the shell. Before it
# was versioned anywhere, a working shell was lost in a sandbox and had to be
# rewritten from memory -- which cost a regression. Every shell version installed
# on a console must be a commit, with its package version in the message.
#
# Usage: tools/xbox/build-shell.sh [out-dir]
# Needs: clang (driver-mode=cl), lld-link, and an xwin SDK tree at $XWIN,
#        plus the wgpu headers/import lib at $WGPU_DIR.
set -eu

HERE=$(cd "$(dirname "$0")/../.." && pwd)
SRC=${SHELL_SRC:-$HERE/runtime/src/platform/uwp_shell}
OUT=${1:-${SHELL_OUT:-$HERE/build/shell}}
XWIN=${XWIN:-/workspace/xwin}
WGPU_DIR=${WGPU_DIR:-/workspace/wgpu-hdr}

# $SRC/generated holds the midlrt + cppwinrt OUTPUT (App.g.h, module.g.cpp,
# winrt/Grove.h, winrt/impl/*.h, winrt/fast_forward.h). It is versioned on
# purpose: producing it needs the Windows tooling (midlrt under Wine + cppwinrt),
# which is a whole other setup, and a shell that cannot be rebuilt is how a
# working shell was lost once already (see the header note above). Regenerating
# them is documented in docs/xbox/README.md 5.9; the files are small (~130 KB) and
# change only when the IDL does.
INC="-I$SRC/generated -I$SRC -I$XWIN/crt/include -I$XWIN/sdk/include/ucrt -I$XWIN/sdk/include/shared"
INC="$INC -I$XWIN/sdk/include/um -I$XWIN/sdk/include/cppwinrt -I$XWIN/sdk/include/winrt"
# clang-cl ignores -isystem (GCC syntax) and drops its argument, which then
# looks like a source file to compile: "/I" is the switch clang-cl understands.
INC="$INC -I$WGPU_DIR/include"

mkdir -p "$OUT"
FLAGS="--driver-mode=cl --target=x86_64-pc-windows-msvc -mcx16 /std:c++20 /EHsc /MT"
FLAGS="$FLAGS /D_WIN32_WINNT=0x0A00 /DUNICODE /D_UNICODE /O2 /c"
# Identity compiled into the shell: package.sh passes the commit. A shell built
# by hand keeps "unversioned", which package.sh refuses.
if [ -n "${GROVE_BUILD_ID:-}" ]; then
    FLAGS="$FLAGS /DGROVE_BUILD_ID=\"${GROVE_BUILD_ID}\""
fi

OBJS=
# Sources are compiled from PATHS RELATIVE to SRC (clang-cl on a
# case-sensitive filesystem rejects absolute input paths with
# "no input files" -- measured in Harbor). panel_dx is REQUIRED since
# 0.8.130 (CopyResource path); module.g.cpp carries the activation
# factory. 0.8.186 Grove.exe md5 0845fdddfd6024492440a292495929bb.
cd "$SRC"
for f in main our_app panel_gpu panel_dx shellerr logfile; do
    [ -f "$f.cpp" ] || continue
    clang $FLAGS $INC "$f.cpp" /Fo"$OUT/$f.obj"
    OBJS="$OBJS $OUT/$f.obj"
done
clang $FLAGS $INC generated/module.g.cpp /Fo"$OUT/module.obj"
OBJS="$OBJS $OUT/module.obj"

lld-link /nologo /SUBSYSTEM:WINDOWS,6.02 /ENTRY:wWinMainCRTStartup /MACHINE:X64 \
    /APPCONTAINER /OUT:"$OUT/Grove.exe" \
    /libpath:"$XWIN/crt/lib/x86_64" /libpath:"$XWIN/sdk/lib/ucrt/x86_64" \
    /libpath:"$XWIN/sdk/lib/um/x86_64" \
    $OBJS "$WGPU_DIR/lib/libwgpu_native.dll.a" \
    windowsapp.lib libcmt.lib libvcruntime.lib libucrt.lib ole32.lib runtimeobject.lib

ls -l "$OUT/Grove.exe"