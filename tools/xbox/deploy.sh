#!/bin/sh
# tools/xbox/deploy.sh -- install a package on a console in developer mode,
# from Linux, through the Xbox Device Portal's HTTP API.
#
#   tools/xbox/deploy.sh --config <game xbox.env> --host 192.168.1.50 \
#                        --user <portal user> --package dist/app.msix [--cert app.cer]
#
# The password is read from XBOX_DEVICE_PASSWORD, never from the command line:
# a password in argv is in the process list and in the shell history.
#
# NOT VERIFIED ON A CONSOLE as of 2026-12-08: the console was not available.
# The two endpoints below are the ones the Device Portal web page uses; if one
# answers 404 or 400, do the same step by hand in the browser (Apps -> Add),
# then report the exact request here so this script can be corrected.
#
# What the console must be set up with first (once):
#   Dev Home -> Remote Access Settings -> Enable Xbox Device Portal, and a
#   username/password. The address is https://<ip>:11443/ (self-signed: -k).
set -eu

die() { echo "xbox-deploy: $*" >&2; exit 1; }

CONFIG="" HOST="" USER_NAME="" PACKAGE="" CERT=""
while [ $# -gt 0 ]; do
    case "$1" in
        --config) CONFIG=$2; shift 2 ;;
        --host) HOST=$2; shift 2 ;;
        --user) USER_NAME=$2; shift 2 ;;
        --package) PACKAGE=$2; shift 2 ;;
        --cert) CERT=$2; shift 2 ;;
        -h|--help) sed -n '2,20p' "$0"; exit 0 ;;
        *) die "unknown argument: $1" ;;
    esac
done

[ -n "$HOST" ] || die "--host <console ip> is required"
[ -n "$PACKAGE" ] && [ -f "$PACKAGE" ] || die "--package <msix> is required"
[ -n "$USER_NAME" ] || die "--user <portal user> is required"
: "${XBOX_DEVICE_PASSWORD:?set XBOX_DEVICE_PASSWORD (never pass a password as an argument)}"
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

BASE="https://$HOST:11443"

csrf=$(curl -sS -k -u "$USER_NAME:$XBOX_DEVICE_PASSWORD" "$BASE/api/auth/csrf-token" \
       | sed -n 's/.*"CSRF-Token"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p')
[ -n "$csrf" ] || die "no CSRF token from $BASE (wrong host, portal disabled, or wrong password)"

if [ -n "$CERT" ]; then
    [ -f "$CERT" ] || die "no such certificate: $CERT"
    echo "== trusting certificate $CERT"
    # The console refuses a package it cannot verify (0x80073CF0).
    curl -sS -k -u "$USER_NAME:$XBOX_DEVICE_PASSWORD" -H "X-CSRF-Token: $csrf" \
         -F "file=@$CERT" "$BASE/api/app/packagemanager/certificate" \
         || die "certificate upload failed"
fi

echo "== installing $(basename "$PACKAGE")"
curl -sS -k -u "$USER_NAME:$XBOX_DEVICE_PASSWORD" -H "X-CSRF-Token: $csrf" \
     -F "file=@$PACKAGE" "$BASE/api/app/packagemanager/package" \
     -o /tmp/xbox-deploy.json -w 'http %{http_code}\n' || die "upload failed"
cat /tmp/xbox-deploy.json

# A successful upload only means the console accepted the bytes. The app shows
# up in the console's app list; launching it there is the real test, and the
# first launch is the one to watch.
echo "== uploaded. On the console: Dev Home -> Apps -> $(printf '%s' "${XBOX_PUBLISHER_DISPLAY:-the app}") -> Launch"
