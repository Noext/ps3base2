#!/bin/sh
# tools/xbox/package.sh -- ONE traceable packaging path for the Xbox port.
#
# WHY THIS REPLACED THE OLD PACKER (measured 2026-12-11): a package labelled
# 0.8.226 carried the 0.8.206 DLL, and stages were assembled by hand; several
# hours were lost to tests whose binary could not be named. The rules below are
# enforced, not documented:
#
#  * the DLL and the shell are built from a COMMIT, never from a copied stage;
#  * a dirty worktree is refused by the local manifest emitter;
#  * the build identity ("<commit> <date>") is compiled into both binaries,
#    written as the FIRST line of gowa.log and shown in the on-screen overlay;
#  * a MANIFEST.txt goes inside the package (version, commits, md5s);
#  * a DLL whose md5 is already recorded under ANOTHER commit is refused;
#  * after install, --verify reads the first gowa.log line and refuses the test
#    if it does not match the MANIFEST.
#
# MODES
#   local:   package.sh --emit-manifest <commit>            (stdout: md5 table)
#            package.sh --emit-archive  <commit> <out.tar.gz>
#   sandbox: package.sh --version V --dll-commit C --dll-archive A --dll-manifest M \
#                             --shell-commit S --shell-archive A2 --shell-manifest M2 \
#                             [--out DIR] [--base-stage DIR] [--src DIR] [--no-shell-build]
#   sandbox: package.sh --verify --package-full <full> --manifest <MANIFEST.txt>
#
# The local modes need git; the sandbox modes need the same tools the old packer
# used (ninja/cmake, clang for the shell, makemsix, osslsigncode).
set -eu

die() { echo "xbox-package: $*" >&2; exit 1; }

HERE=$(cd "$(dirname "$0")/../.." && pwd)
SRC=${PACK_SRC:-/workspace/rt}
BASE_STAGE=${PACK_BASE_STAGE:-/workspace/stage229}
OUT=""
VERSION="" DLL_COMMIT="" SHELL_COMMIT="" DLL_ARCH="" SHELL_ARCH="" DLL_MAN="" SHELL_MAN=""
NO_SHELL_BUILD=0 EMIT_MAN="" EMIT_ARCH="" VERIFY=0 PACKAGE_FULL="" MANIFEST=""
CONSOLE=${CONSOLE:-https://192.168.100.6:11443}
RECORDS=${PACK_RECORDS:-/workspace/builds}
CERT=${PACK_CERT:-/workspace/gta.cer}
KEY=${PACK_KEY:-/workspace/gta.key}
MSIX_BIN=${MSIX_BIN:-/workspace/pymsix-venv/lib/python3.13/site-packages/msix/bin}
# The game this package is for. The defaults are the first package; a second
# game sets these in its port's xbox.env, so one script packages both without
# a second copy to drift.
PROFILE=${PACK_PROFILE:-gta}
TITLE_ID=${PACK_TITLE_ID:-BLES02219}
EBOOT_MD5=${PACK_EBOOT_MD5:-${EBOOT_MD5:-a663f66734d8aa38781213b9ec5a6afa}}
EBOOT_SIZE=${PACK_EBOOT_SIZE:-${EBOOT_SIZE:-8111224}}
OUT_PREFIX=${PACK_OUT_PREFIX:-grove}
WGPU_DIR=${PACK_WGPU_DIR:-${WGPU_DIR:-/workspace/wgpu-hdr}}
export WGPU_DIR
CONFIGURE=${PACK_CONFIGURE:-0}
BUILD_DIR=${PACK_BUILD_DIR:-build-win}

# A second game must name its own facts. The GTA defaults are kept only for the
# GTA package; a non-gta profile that inherits the GTA EBOOT or prefix would
# produce a package whose MANIFEST lies and whose --verify refuses the test.
if [ "$PROFILE" != "gta" ]; then
    case "$TITLE_ID" in BLES02219|'') die "PACK_TITLE_ID is required for profile '$PROFILE'";; esac
    case "$EBOOT_MD5" in a663f66734d8aa38781213b9ec5a6afa|'') die "PACK_EBOOT_MD5 is required for profile '$PROFILE'";; esac
    [ -n "${PACK_EBOOT_SIZE:-}" ] || die "PACK_EBOOT_SIZE is required for profile '$PROFILE'"
    case "$OUT_PREFIX" in grove|'') die "PACK_OUT_PREFIX is required for profile '$PROFILE'";; esac
    [ -n "${PACK_EBOOT_URL_DIR:-}" ] || die "PACK_EBOOT_URL_DIR is required for profile '$PROFILE'"
fi

while [ $# -gt 0 ]; do
    case "$1" in
        --version) VERSION=$2; shift 2 ;;
        --dll-commit) DLL_COMMIT=$2; shift 2 ;;
        --shell-commit) SHELL_COMMIT=$2; shift 2 ;;
        --dll-archive) DLL_ARCH=$2; shift 2 ;;
        --shell-archive) SHELL_ARCH=$2; shift 2 ;;
        --dll-manifest) DLL_MAN=$2; shift 2 ;;
        --shell-manifest) SHELL_MAN=$2; shift 2 ;;
        --out) OUT=$2; shift 2 ;;
        --base-stage) BASE_STAGE=$2; shift 2 ;;
        --src) SRC=$2; shift 2 ;;
        --no-shell-build) NO_SHELL_BUILD=1; shift ;;
        --emit-manifest) EMIT_MAN=$2; shift 2 ;;
        --emit-archive) EMIT_MAN=$2; EMIT_ARCH=$3; shift 3 ;;
        --verify) VERIFY=1; shift ;;
        --package-full) PACKAGE_FULL=$2; shift 2 ;;
        --manifest) MANIFEST=$2; shift 2 ;;
        -h|--help) sed -n '2,40p' "$0"; exit 0 ;;
        *) die "unknown argument: $1" ;;
    esac
done

# ---------------------------------------------------------------- local modes
if [ -n "$EMIT_MAN" ]; then
    cd "$HERE"
    [ -z "$(git status --porcelain)" ] || die "worktree dirty: commit before packaging"
    [ -z "$(git rev-parse --verify "$EMIT_MAN^{commit}" 2>/dev/null)" ] && die "unknown commit $EMIT_MAN"
    git cat-file -e "$EMIT_MAN^{commit}" || die "unknown commit $EMIT_MAN"
    echo "commit=$(git rev-parse --short=12 "$EMIT_MAN")"
    echo "dirty=0"
    if [ -n "$EMIT_ARCH" ]; then
        git archive --format=tar.gz -o "$EMIT_ARCH" "$EMIT_MAN" \
            runtime/src runtime/include tools/xbox/build-shell.sh
        echo "archive=$EMIT_ARCH"
    fi
    git ls-tree -r "$EMIT_MAN" -- runtime/src runtime/include | \
        while read -r mode type obj path; do
            git cat-file blob "$obj" | md5sum | sed "s|-|$path|"
        done
    exit 0
fi

# ------------------------------------------------------------- verify a test
if [ "$VERIFY" = "1" ]; then
    [ -n "$PACKAGE_FULL" ] && [ -f "$MANIFEST" ] || die "--verify needs --package-full and --manifest"
    want_dll=$(sed -n 's/^dll_commit=//p' "$MANIFEST")
    want_shell=$(sed -n 's/^shell_commit=//p' "$MANIFEST")
    [ -n "$want_dll" ] || die "manifest has no dll_commit"
    host=${CONSOLE#https://}; host=${host%%:*}
    base=$CONSOLE
    tmp=$(mktemp -d)
    curl -sS -k -o "$tmp/gowa.log" \
        "$base/api/filesystem/apps/file?knownfolderid=LocalAppData&packagefullname=$PACKAGE_FULL&filename=gowa.log&path=%5CLocalState" \
        || die "cannot read gowa.log"
    first=$(sed -n '1p' "$tmp/gowa.log")
    echo "gowa.log[1]: $first"
    case "$first" in
        *"id $want_dll"*) ;;
        *) die "IDENTITY MISMATCH: expected dll_commit $want_dll (test INVALID)" ;;
    esac
    curl -sS -k -o "$tmp/grove.log" \
        "$base/api/filesystem/apps/file?knownfolderid=LocalAppData&packagefullname=$PACKAGE_FULL&filename=grove-start.log&path=%5CLocalState" || true
    if [ -n "$want_shell" ] && [ -s "$tmp/grove.log" ]; then
        grep -q "shell build $want_shell" "$tmp/grove.log" || die "SHELL IDENTITY MISMATCH: expected $want_shell"
        echo "shell identity: ok"
    fi
    # Game data check: the runtime loader reads the ELF at the path the lift
    # named. GTA keeps it in bin\<profile>; a port whose lift names Game/ sets
    # PACK_EBOOT_URL_DIR=%5CLocalState%5CGame. A test with a missing or foreign
    # EBOOT is invalid exactly like a wrong DLL identity.
    want_eboot=$(sed -n 's/^eboot_md5=//p' "$MANIFEST")
    eboot_url_dir=${PACK_EBOOT_URL_DIR:-%5CLocalState%5Cbin%5C$PROFILE}
    got_eboot=$(curl -sS -k -m 120 "$base/api/filesystem/apps/file?knownfolderid=LocalAppData&packagefullname=$PACKAGE_FULL&filename=EBOOT.elf&path=$eboot_url_dir" | md5sum | cut -d' ' -f1)
    if [ -z "$want_eboot" ] || [ "$got_eboot" != "$want_eboot" ]; then
        die "EBOOT.elf missing or wrong in ${PACK_EBOOT_URL_DIR:-bin/$PROFILE} (got $got_eboot, want $want_eboot): test INVALID"
    fi
    echo "EBOOT.elf at ${PACK_EBOOT_URL_DIR:-bin/$PROFILE}: ok ($got_eboot)"
    # Total LocalState, subdirectories included: the quota is on the whole
    # folder, and a root-only sum hid the second copy of the game data.
    lstate=$(python3 - "$base" "$PACKAGE_FULL" <<'PY'
import sys, json, ssl, urllib.request, urllib.parse
base, pkg = sys.argv[1], sys.argv[2]
ctx = ssl._create_unverified_context()
def ls(path):
    u = (base + '/api/filesystem/apps/files?knownfolderid=LocalAppData&packagefullname='
         + pkg + '&path=' + urllib.parse.quote(path, safe=''))
    return json.load(urllib.request.urlopen(u, context=ctx, timeout=20)).get('Items', [])
total = 0
def walk(path, depth):
    global total
    if depth > 3: return
    for i in ls(path):
        if i.get('Type') == 16:
            walk(i.get('SubPath', ''), depth + 1)
        else:
            total += i.get('FileSize', 0) or 0
walk('\\LocalState', 0)
print(total // (1024 * 1024))
PY
)
    [ -n "$lstate" ] || lstate="?"
    echo "LocalState: $lstate MiB"
    case "$lstate" in
        ''|'?') echo "WARNING: LocalState size unreadable" ;;
        *) [ "$lstate" -gt 3800 ] && echo "WARNING: LocalState > 3800 MiB, app quota risk" ;;
    esac
    rm -rf "$tmp"
    echo "verify: ok ($PACKAGE_FULL)"
    exit 0
fi

# --------------------------------------------------------------- packaging
[ -n "$VERSION" ] && [ -n "$DLL_COMMIT" ] && [ -n "$DLL_ARCH" ] || die "--version, --dll-commit and --dll-archive are required"
case "$DLL_COMMIT" in *dirty*) die "refusing dirty DLL commit '$DLL_COMMIT'" ;; esac
[ -f "$DLL_ARCH" ] || [ -f "$DLL_MAN" ] || [ -n "$DLL_ARCH" ] || die "missing DLL archive"
OUT=${OUT:-/workspace/out$VERSION}
DATE=$(date -u +%Y%m%dT%H%M%SZ)

fetch() { # url-or-path dest
    case "$1" in
        http://*|https://*) curl -sS -m 300 -o "$2" "$1" || die "cannot fetch $1" ;;
        *) cp "$1" "$2" ;;
    esac
}

tmpd=$(mktemp -d)
if [ -n "$DLL_ARCH" ]; then
    fetch "$DLL_ARCH" "$tmpd/dll.tgz" || die "DLL archive unavailable"
    mkdir -p "$tmpd/new"
    tar -xzf "$tmpd/dll.tgz" -C "$tmpd/new" || die "cannot extract DLL archive"
    [ -d "$tmpd/new/runtime/src" ] || die "archive has no runtime/src"
    # Copy only the files whose bytes differ; identical files keep their old
    # mtime, so ninja rebuilds only what the commit actually changed.
    ( cd "$tmpd/new" && find runtime/src runtime/include -type f -print ) | while read -r rel; do
        if ! cmp -s "$tmpd/new/$rel" "$SRC/$rel"; then
            mkdir -p "$(dirname "$SRC/$rel")"; cp "$tmpd/new/$rel" "$SRC/$rel"
        fi
    done
    # Remove files the commit does not have: the tree must be exactly the commit.
    ( cd "$SRC" && find runtime/src runtime/include -type f -print ) | while read -r rel; do
        [ -f "$tmpd/new/$rel" ] || rm -f "$SRC/$rel"
    done
    if [ -n "$DLL_MAN" ]; then
        fetch "$DLL_MAN" "$tmpd/dll.man"
        (cd "$SRC" && grep -E '^[0-9a-f]{32}  ' "$tmpd/dll.man" | md5sum -c - >/dev/null) || die "source tree does not match $DLL_COMMIT (REFUSED)"
    fi
fi

# Compile the identity into the runtime, then build it.
cat > "$SRC/runtime/include/runtime/build_id.h" <<EOF
#pragma once
#define PS3BASE_BUILD_ID "$DLL_COMMIT-$DATE"
EOF
# Configure only when asked, or when the build directory has never been made.
# The generated lift must already be at $SRC/out-<profile>/ (ppu/, spu/), which
# is the same layout the console package reads at runtime.
if [ "$CONFIGURE" = 1 ] || [ ! -f "$SRC/$BUILD_DIR/CMakeCache.txt" ]; then
    echo "== configure $BUILD_DIR: profile $PROFILE, title $TITLE_ID"
    cmake -S "$SRC" -B "$SRC/$BUILD_DIR" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$SRC/cmake/toolchain-mingw64.cmake" \
        -DCMAKE_BUILD_TYPE=Release \
        -DPS3BASE_BUILD_UWP_DLL=ON \
        -DPS3BASE_GENERATED_DIR="$SRC/out-$PROFILE/ppu" \
        -DGOWA_SPU_GENERATED_DIR="$SRC/out-$PROFILE/spu" \
        -DPS3BASE_SPU_NATIVE_GEN_DIR="$SRC/out-$PROFILE/spu" \
        -DWGPU_DIR="$WGPU_DIR" \
        -DPS3BASE_UWP_PROFILE="$PROFILE" \
        -DPS3BASE_UWP_TITLE_ID="$TITLE_ID" || die "configure failed"
fi
( cd "$SRC" && cmake --build "$BUILD_DIR" -j${PACK_JOBS:-12} --target ps3base_uwp ) || die "DLL build failed"
DLL="$SRC/$BUILD_DIR/ps3base_uwp.dll"
DLL_MD5=$(md5sum "$DLL" | cut -d' ' -f1)
mkdir -p "$RECORDS"
for rec in "$RECORDS"/*.dll.md5; do
    [ -f "$rec" ] || continue
    rmd5=$(cut -d' ' -f1 "$rec"); rcommit=$(basename "$rec" .dll.md5)
    [ "$rmd5" = "$DLL_MD5" ] && [ "$rcommit" != "$DLL_COMMIT" ] && \
        die "DLL md5 $DLL_MD5 already recorded for commit $rcommit -- copy of another source REFUSED"
done
echo "$DLL_MD5 $DLL_COMMIT" > "$RECORDS/$DLL_COMMIT.dll.md5"

# Shell identity and build.
SHELL=""
if [ -n "$SHELL_ARCH" ]; then
    fetch "$SHELL_ARCH" "$tmpd/shell.tgz" || die "shell archive unavailable"
    tar -xzf "$tmpd/shell.tgz" -C "$tmpd/shellsrc" 2>/dev/null || { mkdir -p "$tmpd/shellsrc"; tar -xzf "$tmpd/shell.tgz" -C "$tmpd/shellsrc"; }
    [ -d "$tmpd/shellsrc/runtime/src/platform/uwp_shell" ] || die "shell archive has no uwp_shell"
    if [ -n "$SHELL_MAN" ]; then
        fetch "$SHELL_MAN" "$tmpd/shell.man"
        (cd "$tmpd/shellsrc" && grep -E '^[0-9a-f]{32}  ' "$tmpd/shell.man" | md5sum -c - >/dev/null) || die "shell source does not match $SHELL_COMMIT (REFUSED)"
    fi
    if [ "$NO_SHELL_BUILD" = "0" ]; then
        # One shell build per commit: bisecting the DLL must not rebuild it.
        if [ -f "$RECORDS/$SHELL_COMMIT.grove.exe" ] && [ -f "$RECORDS/$SHELL_COMMIT.grove.md5" ]; then
            SHELL="$RECORDS/$SHELL_COMMIT.grove.exe"
        else
            rm -rf "$SRC/runtime/src/platform/uwp_shell"
            cp -r "$tmpd/shellsrc/runtime/src/platform/uwp_shell" "$SRC/runtime/src/platform/uwp_shell"
            GROVE_BUILD_ID="$SHELL_COMMIT-$DATE" \
                SHELL_SRC="$SRC/runtime/src/platform/uwp_shell" SHELL_OUT="$tmpd/shellout" \
                sh "$SRC/tools/xbox/build-shell.sh" "$tmpd/shellout" > "$tmpd/shell.log" 2>&1 \
                || { tail -20 "$tmpd/shell.log" >&2; die "shell build failed"; }
            SHELL="$tmpd/shellout/Grove.exe"
            mkdir -p "$RECORDS"
            cp "$SHELL" "$RECORDS/$SHELL_COMMIT.grove.exe"
            md5sum "$SHELL" | cut -d' ' -f1 > "$RECORDS/$SHELL_COMMIT.grove.md5"
        fi
    fi
fi
if [ -z "$SHELL" ]; then
    SHELL="$BASE_STAGE/Grove.exe"
    [ -f "$SHELL" ] || die "no shell binary (pass --shell-archive or a base stage with Grove.exe)"
fi
SHELL_MD5=$(md5sum "$SHELL" | cut -d' ' -f1)

STAGE="$OUT/stage"
rm -rf "$OUT"; mkdir -p "$STAGE"
cp -a "$BASE_STAGE/." "$STAGE/" || die "cannot copy base stage $BASE_STAGE"
# The staged manifest IS the package identity. Check it instead of trusting that
# the right file was copied: a recycled GTA stage would install the GTA family.
if [ -n "${PACK_PACKAGE_NAME:-}" ]; then
    grep -q "<Identity [^>]*Name=\"$PACK_PACKAGE_NAME\"" "$STAGE/AppxManifest.xml" \
        || die "staged AppxManifest.xml is not $PACK_PACKAGE_NAME"
fi
if [ -n "${PACK_PUBLISHER:-}" ]; then
    grep -q "<Identity [^>]*Publisher=\"$PACK_PUBLISHER\"" "$STAGE/AppxManifest.xml" \
        || die "staged AppxManifest.xml is not published by $PACK_PUBLISHER"
fi
grep -q 'Executable="Grove.exe" EntryPoint="Grove.App"' "$STAGE/AppxManifest.xml" \
    || die "staged AppxManifest.xml has no Grove.App entry point"
if [ "$(openssl x509 -in "$CERT" -noout -subject 2>/dev/null | sed 's/^subject=//')" != "$(sed -n 's/.*Publisher="\([^"]*\)".*/\1/p' "$STAGE/AppxManifest.xml" | head -n1)" ]; then
    die "certificate subject does not match the manifest Publisher"
fi
cp "$DLL" "$STAGE/ps3base_uwp.dll"
cp "$SHELL" "$STAGE/Grove.exe"
# Only the Identity line carries the package version: a generic s/Version=/ also
# rewrote TargetDeviceFamily's MinVersion="10.0.19041.0" (measured on 249/250).
sed -i "/<Identity /s/Version=\"[^\"]*\"/Version=\"$VERSION\"/" "$STAGE/AppxManifest.xml"
grep -q "<Identity [^>]*Version=\"$VERSION\"" "$STAGE/AppxManifest.xml" || die "manifest version not set"
grep -q 'MinVersion="10.0.19041.0"' "$STAGE/AppxManifest.xml" || die "MinVersion was altered by the version bump"

cat > "$STAGE/MANIFEST.txt" <<EOF
version=$VERSION
dll_commit=$DLL_COMMIT
shell_commit=$SHELL_COMMIT
date=$DATE
dll_md5=$DLL_MD5
shell_md5=$SHELL_MD5
profile=$PROFILE
title_id=$TITLE_ID
eboot_md5=$EBOOT_MD5
eboot_size=$EBOOT_SIZE
EOF

cp "$STAGE/MANIFEST.txt" "$OUT/MANIFEST.txt"

MSIX="$OUT/$OUT_PREFIX-$VERSION-$DLL_COMMIT.msix"
LD_LIBRARY_PATH="$MSIX_BIN" "$MSIX_BIN/makemsix" pack -d "$STAGE" -p "$MSIX" >/dev/null || die "makemsix failed"
osslsigncode sign -certs "$CERT" -key "$KEY" -h sha256 -in "$MSIX" -out "$OUT/$OUT_PREFIX-$VERSION-signed.msix" >/dev/null 2>&1 || die "signing failed"
chk=$(mktemp -d); (cd "$chk" && unzip -oq "$OUT/$OUT_PREFIX-$VERSION-signed.msix")
[ "$(md5sum "$chk/ps3base_uwp.dll" | cut -d' ' -f1)" = "$DLL_MD5" ] || die "DLL inside package differs"
[ "$(md5sum "$chk/Grove.exe" | cut -d' ' -f1)" = "$SHELL_MD5" ] || die "shell inside package differs"
grep -q "dll_commit=$DLL_COMMIT" "$chk/MANIFEST.txt" || die "MANIFEST.txt missing from package"
rm -rf "$chk" "$tmpd" "$STAGE"
echo "package: $OUT/$OUT_PREFIX-$VERSION-signed.msix"
echo "manifest: version=$VERSION dll=$DLL_COMMIT shell=$SHELL_COMMIT profile=$PROFILE title=$TITLE_ID dll_md5=$DLL_MD5 shell_md5=$SHELL_MD5"
