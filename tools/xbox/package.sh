#!/bin/sh
# tools/xbox/package.sh -- build the MSIX package of a ported title.
#
#   tools/xbox/package.sh --config <game xbox.env> --binary <ps3base.exe> \
#                          [--out dist] [--sign <pfx>]
#
# It stages: the executable, the title's data files, an AppxManifest.xml
# generated from the config, and the two images the manifest requires. Then it
# calls makeappx.exe (and signtool.exe when --sign is given).
#
# makeappx/signtool come from the Windows SDK and run on Windows, or under Wine
# if the SDK is installed in the prefix. This script does not install them: if
# they are absent it prints the exact command to run and stops with 2.
#
# Sideloading a package the console does not trust fails with 0x80073CF0; the
# certificate must be installed on the console first (deploy.sh does both).
set -eu

die() { echo "xbox-package: $*" >&2; exit 1; }

CONFIG="" BINARY="" OUT="dist" SIGN=""
while [ $# -gt 0 ]; do
    case "$1" in
        --config) CONFIG=$2; shift 2 ;;
        --binary) BINARY=$2; shift 2 ;;
        --out) OUT=$2; shift 2 ;;
        --sign) SIGN=$2; shift 2 ;;
        -h|--help) sed -n '2,18p' "$0"; exit 0 ;;
        *) die "unknown argument: $1" ;;
    esac
done

[ -n "$CONFIG" ] || die "--config is required"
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
[ -f "$CONFIG" ] || die "no such config: $CONFIG"
# shellcheck source=/dev/null
. "$CONFIG"
[ -n "$BINARY" ] && [ -f "$BINARY" ] || die "--binary <exe> is required"

: "${XBOX_PACKAGE_NAME:?}" "${XBOX_PUBLISHER:?}" "${XBOX_PUBLISHER_DISPLAY:?}"
VERSION=${XBOX_VERSION:-1.0.0.0}
ARCH=x64

STAGE="$OUT/stage"
rm -rf "$OUT"
mkdir -p "$STAGE/Assets" "$STAGE/Game"

cp "$BINARY" "$STAGE/"
# The title's data files. They stay OUT of git in every repository; the package
# is the only place they are copied to, and it stays on the owner's machines.
if [ -n "${XBOX_DATA_FILES:-}" ]; then
    for f in $XBOX_DATA_FILES; do
        src="${XBOX_DATA_DIR:-.}/$f"
        [ -f "$src" ] || die "missing data file: $src"
        cp "$src" "$STAGE/Game/"
    done
fi

for asset in icon splash; do
    var=$(echo "XBOX_$(echo $asset | tr a-z A-Z)")
    eval "path=\${$var:-}"
    if [ -z "$path" ] || [ ! -f "$path" ]; then
        die "$var must name an existing PNG (icons are 44x44, 150x150, 620x300; a sideload tolerates one file for all three, a Store submission does not)"
    fi
    ext=$asset
    cp "$path" "$STAGE/Assets/$ext.png"
done

# AppxManifest.xml. Every field here has a reason:
#  - Application/EntryPoint names the class the UWP bootstrap hands to the
#    framework (an IFrameworkViewSource implementation, e.g. "App"). It is NOT
#    filled by this script: it belongs to the UWP entry written in step 4, and a
#    wrong value fails at ACTIVATION with 0x8027025B, not at packaging.
#    XBOX_UWP_ENTRY overrides the placeholder;
#  - TargetDeviceFamily Windows.Universal with MinVersion 10.0.19041.0: what the
#    Series X|S accepts for a sideloaded UWP app;
#  - runFullTrust is NOT requested: it is refused on Xbox, and a port that needs
#    it is not a UWP app any more;
#  - no capability at all: the title needs no network, no library and no device.
cat > "$STAGE/AppxManifest.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<Package xmlns="http://schemas.microsoft.com/appx/manifest/foundation/windows10"
         xmlns:uap="http://schemas.microsoft.com/appx/manifest/uap/windows10"
         xmlns:rescap="http://schemas.microsoft.com/appx/manifest/foundation/windows10/restrictedcapabilities" IgnorableNamespaces="rescap">
  <Identity Name="$XBOX_PACKAGE_NAME" Publisher="$XBOX_PUBLISHER" Version="$VERSION" ProcessorArchitecture="$ARCH" />
  <Properties>
    <DisplayName>$XBOX_PUBLISHER_DISPLAY</DisplayName>
    <PublisherDisplayName>$XBOX_PUBLISHER_DISPLAY</PublisherDisplayName>
    <Logo>Assets\icon.png</Logo>
  </Properties>
  <Dependencies>
    <TargetDeviceFamily Name="Windows.Universal" MinVersion="10.0.19041.0" MaxVersionTested="10.0.22621.0" />
  </Dependencies>
  <Resources><Resource Language="fr-fr" /></Resources>
  <Applications>
    <Application Id="App" Executable="ps3base.exe" EntryPoint="${XBOX_UWP_ENTRY:-App}">
      <uap:VisualElements DisplayName="$XBOX_PUBLISHER_DISPLAY" Description="$XBOX_GAME_NAME"
                          BackgroundColor="#101010" Square150x150Logo="Assets\icon.png"
                          Square44x44Logo="Assets\icon.png" />
    </Application>
  </Applications>
  <!-- 0.8.144.0 (mesure console): sans cette capacite, l app tourne en
       mode App (2-4 coeurs partages, ~45% GPU) au lieu du mode Game
       (4 coeurs exclusifs + 2 partages, GPU plein) -- Microsoft Learn
       "System resources for UWP apps and games on Xbox". Le namespace
       rescap est declare ci-dessous; IgnorableNamespaces le rend
       tolere par les validateurs qui ne le connaissent pas. -->
  <Capabilities>
    <rescap:Capability Name="expandedResources" />
  </Capabilities>
</Package>
EOF

MSIX="$OUT/$XBOX_PACKAGE_NAME-$VERSION-$ARCH.msix"

# Three ways to go from the staged folder to a package, in the order a Linux
# machine can actually use:
#   1. the MSIX SDK (Microsoft's own cross-platform packer, the same code as
#      makeappx): use it when present -- MSIX_PACK, or makemsix on PATH;
#   2. makeappx.exe, when this runs on Windows;
#   3. otherwise say exactly what to run elsewhere.
# Measured 2026-12-08: the MSIX SDK packs and osslsigncode signs, both on Linux.
PACK=""
if [ -n "${MSIX_PACK:-}" ] && [ -x "${MSIX_PACK}" ]; then PACK="$MSIX_PACK";
elif command -v makemsix >/dev/null 2>&1; then PACK=$(command -v makemsix); fi

if [ -n "$PACK" ]; then
    "$PACK" pack -d "$STAGE" -p "$MSIX" >/dev/null || exit 3
    echo "xbox-package: packed with the MSIX SDK: $MSIX"
elif command -v makeappx.exe >/dev/null 2>&1; then
    makeappx.exe pack /d "$STAGE" /p "$MSIX" /o || exit 3
else
    echo "xbox-package: no packer found (MSIX SDK or makeappx.exe)." >&2
    echo "  staged at: $STAGE" >&2
    echo "  on Linux:  pip install pymsix, or build github.com/microsoft/msix-packaging," >&2
    echo "             then re-run with MSIX_PACK=/path/to/makemsix" >&2
    echo "  on Windows: makeappx.exe pack /d \"$STAGE\" /p \"$MSIX\" /o" >&2
    exit 2
fi

if [ -n "$SIGN" ]; then
    [ -f "$SIGN" ] || die "no such certificate: $SIGN"
    if command -v osslsigncode >/dev/null 2>&1; then
        osslsigncode sign -pkcs12 "$SIGN" -pass "${XBOX_CERT_PASSWORD:?set XBOX_CERT_PASSWORD}" \
            -h sha256 -in "$MSIX" -out "$MSIX.tmp" >/dev/null || exit 4
        mv "$MSIX.tmp" "$MSIX"
        echo "xbox-package: signed with osslsigncode"
    elif command -v signtool.exe >/dev/null 2>&1; then
        signtool.exe sign /fd SHA256 /a /f "$SIGN" /p "$XBOX_CERT_PASSWORD" "$MSIX" || exit 4
    else
        echo "xbox-package: no signing tool (osslsigncode or signtool.exe)" >&2
        exit 4
    fi
fi
echo "== package: $MSIX"
