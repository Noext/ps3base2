#!/bin/sh
# tools/xbox/deploy.sh -- talk to a console in developer mode, from Linux,
# through the Xbox Device Portal's HTTP API.
#
#   tools/xbox/deploy.sh --check  --config <game xbox.env> [--host <ip>]
#   tools/xbox/deploy.sh --config <game xbox.env> [--host <ip>] \
#                        --package dist/app.msix [--cert app.cer] [--user <name>]
#   tools/xbox/deploy.sh --screenshot [--host <ip>] [--out shot.png]
#
# --screenshot captures what the console is showing right now, through
# GET /ext/screenshot (PNG 1920x1080). This is the visual proof of a trial: the
# app must be in the foreground, so launch it, wait a few seconds, then capture.
# Mind what the picture contains: Dev Home shows the owner's accounts, so do not
# keep such a capture in a repository.
#
# --check is READ-ONLY: it asks the console who it is and what is installed,
# and changes nothing. Run it first; it is the cheap proof that the address,
# the certificate and the API paths are right.
#
# Without --check the script uploads the certificate (if one is given) and the
# package. That INSTALLS software on the console: do not run it without an
# explicit go-ahead from whoever owns the console.
#
# Authentication is OPTIONAL. Measured on a Series X (2026-12-08): the portal
# answered /api/os/info, /api/app/packagemanager/packages and
# /api/resourcemanager/systemperf with 200 and no credentials, and
# /api/auth/csrf-token did not exist (404). So the script uses credentials only
# when --user is given, and a CSRF token only when the console offers one.
#
# The password, when there is one, is read from XBOX_DEVICE_PASSWORD, never
# from the command line: a password in argv is in the process list and in the
# shell history.
set -eu

die() { echo "xbox-deploy: $*" >&2; exit 1; }

CONFIG="" HOST="" USER_NAME="" PACKAGE="" CERT="" CHECK=0 LAUNCH=0 SHOT="" OUT="shot.png"
while [ $# -gt 0 ]; do
    case "$1" in
        --config) CONFIG=$2; shift 2 ;;
        --host) HOST=$2; shift 2 ;;
        --user) USER_NAME=$2; shift 2 ;;
        --package) PACKAGE=$2; shift 2 ;;
        --cert) CERT=$2; shift 2 ;;
        --check) CHECK=1; shift ;;
        --launch) LAUNCH=1; shift ;;
        --screenshot) SHOT=1; shift ;;
        --out) OUT=$2; shift 2 ;;
        -h|--help) sed -n '2,26p' "$0"; exit 0 ;;
        *) die "unknown argument: $1" ;;
    esac
done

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
[ -n "$HOST" ] || HOST=${XBOX_HOST:-}
[ -n "$HOST" ] || die "no console address: --host <ip> or XBOX_HOST in the config"

BASE="https://$HOST:11443"
AUTH=""
if [ -n "$USER_NAME" ]; then
    : "${XBOX_DEVICE_PASSWORD:?set XBOX_DEVICE_PASSWORD when --user is used}"
    AUTH="$USER_NAME:$XBOX_DEVICE_PASSWORD"
fi

# One curl wrapper, so every call carries the same options and the same
# optional credentials. --fail-with-body is not in older builds; -f is enough
# for a status, and the body is kept for the installer's reply.
gw() {
    if [ -n "$AUTH" ]; then
        curl -sS -k -m 60 -u "$AUTH" "$@"
    else
        curl -sS -k -m 60 "$@"
    fi
}

echo "== console at $BASE"
info=$(gw -w '\n%{http_code}' "$BASE/api/os/info") || die "no answer from $BASE (wrong address, portal off, or TLS refused)"
code=$(printf '%s' "$info" | tail -n1)
[ "$code" = "200" ] || die "/api/os/info answered http $code"
printf '%s\n' "$info" | sed '$d' | sed 's/^/   /'

pkgs=$(gw -D /tmp/xbox-hdr.txt -w '\n%{http_code}' "$BASE/api/app/packagemanager/packages") || die "packages call failed"
code=$(printf '%s' "$pkgs" | tail -n1)
[ "$code" = "200" ] || die "/api/app/packagemanager/packages answered http $code"
count=$(printf '%s' "$pkgs" | sed '$d' | grep -o '"PackageFullName"' | wc -l | tr -d ' ')
echo "== $count installed packages readable through the API"

# The CSRF token comes as a COOKIE scoped to /api/app/packagemanager/, set by that
# GET (measured on a Series X, 2026-12-08). /api/auth/csrf-token does not exist
# there (404), and a POST carrying only one of the two forms is refused with a
# bare 403: BOTH the Cookie header and X-CSRF-Token must carry the same value.
csrf=$(sed -n 's/^[Ss]et-[Cc]ookie: CSRF-Token=//p' /tmp/xbox-hdr.txt | tr -d '\r' | head -n1)
if [ -n "$csrf" ]; then
    echo "== CSRF token read from the packages call"
else
    echo "== no CSRF cookie offered; posting without one (see guide if it answers 403)"
fi

if [ "$SHOT" = "1" ]; then
    # GET /ext/screenshot: the whole 1920x1080 screen, PNG. Documented at
    # learn.microsoft.com/windows/uwp/xbox-apps/wdp-media-capture-api.
    #
    # A capture proves something only under a protocol, and that protocol was
    # learned the hard way: one picture can land on the start screen, on Dev Home
    # after the app died, or on a stale frame. So: wait until the app's process
    # has been alive for a while, take N captures a few seconds apart, then check
    # the process again. Anything less is not evidence.
    app=${XBOX_PACKAGE_NAME:-}
    shots=${XBOX_SHOTS:-3}
    wait_alive=${XBOX_ALIVE_SECONDS:-15}
    if [ -n "$app" ]; then
        echo "== waiting for an app of $app to stay alive for ${wait_alive}s"
        i=0
        while [ "$i" -lt "$((wait_alive / 3))" ]; do
            sleep 3
            i=$((i + 1))
            alive=$(curl -sS -k -m 15 "$BASE/api/resourcemanager/processes" | tr ',' '\n' | grep -c "$app" || true)
            [ "${alive:-0}" -gt 0 ] || die "the app is not running: nothing to capture (launch it first)"
        done
    fi
    n=1
    while [ "$n" -le "$shots" ]; do
        out=$OUT
        [ "$shots" -gt 1 ] && out=$(printf '%s' "$OUT" | sed "s/\([.][a-z]*\)$/-$n\1/")
        curl -sS -k -m 60 -o "$out" -w 'screenshot http %{http_code} %{size_download} bytes -> '"$out"'\n' \
            "$BASE/ext/screenshot" || die "screenshot failed"
        [ -s "$out" ] || die "the console returned an empty picture"
        n=$((n + 1))
        [ "$n" -le "$shots" ] && sleep 3
    done
    if [ -n "$app" ]; then
        alive=$(curl -sS -k -m 15 "$BASE/api/resourcemanager/processes" | tr ',' '\n' | grep -c "$app" || true)
        if [ "${alive:-0}" -gt 0 ]; then
            echo "== the app is still running after the captures"
        else
            die "the app died during the captures: the pictures prove nothing"
        fi
    fi
    exit 0
fi
if [ "$CHECK" = "1" ]; then
    perf=$(gw -w '\n%{http_code}' "$BASE/api/resourcemanager/systemperf") || true
    if [ "$(printf '%s' "$perf" | tail -n1)" = "200" ]; then
        echo "== memory as the console reports it:"
        printf '%s' "$perf" | sed '$d' | sed 's/,/\n/g' | grep -E 'AvailablePages|CommitLimit|CommittedPages|PageSize' | sed 's/^ *//;s/^/   /'
    fi
    echo "== read-only check done; nothing was changed"
    exit 0
fi

# One POST helper. Two things measured on a Series X (2026-12-08) are baked in:
#  - both the CSRF cookie and the X-CSRF-Token header must carry the same value,
#    or the console answers a bare 403;
#  - a large multipart body over HTTP/2 with curl's default `Expect:` header is
#    refused with 403 too; --http1.1 -H 'Expect:' answers 202.
gw_post() {
    _path=$1
    shift
    if [ -n "$csrf" ]; then
        _out=$(gw --http1.1 -H 'Expect:' -H "Cookie: CSRF-Token=$csrf" -H "X-CSRF-Token: $csrf" "$@" -w '\n%{http_code}' "$BASE$_path")
    else
        _out=$(gw --http1.1 -H 'Expect:' "$@" -w '\n%{http_code}' "$BASE$_path")
    fi
    _code=$(printf '%s' "$_out" | tail -n1)
    printf '%s' "$_out" | sed '$d'
    case "$_code" in
        2??) return 0 ;;
        *) echo "xbox-deploy: POST $_path answered http $_code" >&2; return 1 ;;
    esac
}

# Wait for the deploy to finish and report what the console says. A 202 only
# means the request was accepted; the verdict is here, and it carries the error
# code that explains a refusal (0x8007000B, 0x80073CF0, ...).
deploy_state() {
    _i=0
    while [ "$_i" -lt 30 ]; do
        _s=$(gw -w '\n%{http_code}' "$BASE/api/app/packagemanager/state")
        _c=$(printf '%s' "$_s" | tail -n1)
        _b=$(printf '%s' "$_s" | sed '$d')
        case "$_b" in
            *'"Success" : true'*) echo "== deploy state: $_b"; return 0 ;;
            *'"Success" : false'*) echo "== deploy state: $_b" >&2; return 1 ;;
        esac
        [ "$_c" = "200" ] || { echo "== state http $_c" >&2; return 1; }
        _i=$((_i + 1))
        sleep 4
    done
    echo "== deploy state: still running after $((_i * 4)) s" >&2
    return 1
}

if [ "$LAUNCH" = "1" ]; then
    # The AUMID is PackageFamilyName!AppId, and THIS API wants it base64-encoded
    # in a query parameter, with an empty body (measured: a plain value answers
    # 'Failed to decode expected base64 encoded parameter', no body answers 411).
    name=${XBOX_PACKAGE_NAME:-}
    [ -n "$name" ] || die "XBOX_PACKAGE_NAME is needed to find the app (config)"
    entry=$(printf '%s' "$pkgs" | sed '$d' | tr ',' '\n' | grep -A12 "\"PackageFamilyName\" : \"$name\"" | grep -o '"PackageRelativeId" : "[^"]*"' | head -n1 | sed 's/.*: "//;s/"$//')
    [ -n "$entry" ] || die "$name is not installed on this console"
    appid=$(printf '%s' "$entry" | base64 -w0 | sed 's/+/%2B/g;s|/|%2F|g;s/=/%3D/g')
    echo "== launching $entry"
    if ! gw_post "/api/taskmanager/app?appid=$appid" -d ''; then
        # E_ABORT with NO process alive means the console still believes the app is
        # running; nothing on the API side clears it (DELETE taskmanager/process has
        # no target, applications/terminate answers 404). The last resort is a reboot,
        # which needs an empty body WITH Content-Length: 0 (a bare POST answers 411).
        echo "== launch refused; checking for a live process before the last resort"
        alive=$(curl -sS -k -m 15 "$BASE/api/resourcemanager/processes" | tr ',' '\n' | grep -c "$name" || true)
        if [ "${alive:-0}" -eq 0 ]; then
            echo "== no process alive: restarting the console (POST /api/control/restart)"
            curl -sS -k -m 120 -X POST -H "Cookie: CSRF-Token=$csrf" -H "X-CSRF-Token: $csrf"                 -H 'Content-Length: 0' -o /dev/null -w 'restart http %{http_code}\n'                 "$BASE/api/control/restart" || die "restart request failed"
            echo "== console restarting; wait for the portal, then launch again"
            exit 0
        fi
        die "launch refused while the app is alive: close it on the console"
    fi
    echo "== launch request accepted"
    exit 0
fi

[ -n "$PACKAGE" ] && [ -f "$PACKAGE" ] || die "--package <msix> is required (or use --check / --launch)"

if [ -n "$CERT" ]; then
    [ -f "$CERT" ] || die "no such certificate: $CERT"
    echo "== uploading certificate $CERT"
    gw_post /api/app/packagemanager/certificate -F "file=@$CERT" || die "certificate upload failed"
fi

echo "== installing $(basename "$PACKAGE") -- this modifies the console"
gw_post "/api/app/packagemanager/package?package=$(basename "$PACKAGE")" -F "file=@$PACKAGE" || die "upload refused"
deploy_state || die "deploy failed (the exact code is above)"

echo "== installed. Launch it with: $0 --launch --config <config> --host <ip>"
