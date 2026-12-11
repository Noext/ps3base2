#!/usr/bin/env bash
# Every test executable the build produces must be registered with ctest, or a
# test exists that nobody runs. Three separate gaps hid in this tree that way:
#
#   1. tests/*.cpp with no add_executable at all (never compiled)
#   2. add_executable targets that failed to link (never produced a binary)
#   3. add_executable targets with no add_test (compiled, never run)
#
# Each looked green because the missing check was not in the list. This script
# makes the gap a number instead of an impression.
#
# The list of candidates is the executables that actually exist in the build
# directory, not ninja's target list: that list also contains static libraries
# and glslang targets, which are not tests and have no add_test.
#
# Deliberately NOT registered (excluded from the check):
#   ps3base       -- the game, not a test
#   pipeline_cost -- a benchmark whose exit code IS its verdict
#   spu_bench     -- a benchmark, same reason
#   spu_live      -- a benchmark, same reason
#   wgpu_smoke    -- needs a GPU and a display
#   vdec_test     -- needs a game asset
#   spu_conformance -- takes <dir> <rpcs3 output>; needs conformance vectors
#                      that this checkout does not carry
#   *_conformance -- some need a generated header absent from a clean checkout
#
# Usage: tools/check-tests.sh [build-dir]   (default: .)
set -u

BUILD="${1:-.}"
if [ ! -f "$BUILD/CMakeCache.txt" ]; then
    echo "check-tests: $BUILD is not a CMake build directory" >&2
    exit 2
fi

TMP="${TMPDIR:-/tmp}"

# What ctest knows about.
ctest --test-dir "$BUILD" -N 2>/dev/null \
    | grep -oE 'Test +#[0-9]+: [a-zA-Z0-9_]+' | sed 's/.*: //' | sort -u > "$TMP/ct.$$"

# Executables that exist on disk in the build root. A target that failed to link
# is absent, which is exactly the gap that hides a dead check.
find "$BUILD" -maxdepth 1 -type f -executable -printf '%f\n' 2>/dev/null | sort -u > "$TMP/ex.$$"

EXCLUDE='^(ps3base|pipeline_cost|spu_bench|spu_live|wgpu_smoke|vdec_test|spu_conformance)$'
unregistered=$(comm -23 "$TMP/ex.$$" "$TMP/ct.$$" | grep -vE "$EXCLUDE" | tr '\n' ' ')
registered=$(wc -l < "$TMP/ct.$$" | tr -d ' ')
built=$(wc -l < "$TMP/ex.$$" | tr -d ' ')

echo "check-tests: $registered registered with ctest, $built executables on disk"
if [ -n "$(echo $unregistered | tr -d ' ')" ]; then
    echo "check-tests: FAIL -- executables not registered with ctest: $unregistered" >&2
    rm -f "$TMP/ct.$$" "$TMP/ex.$$"
    exit 1
fi

# The other direction: a test REGISTERED with ctest whose binary is absent is
# reported as "Not Run" rather than as a failure, and a suite that counts it as a
# row still looks green. ctest needs a WORKING_DIRECTORY that exists and a binary
# that exists; neither is checked by ctest itself before it runs.
missing=""
for t in $(cat "$TMP/ct.$$"); do
    case "$t" in
        lift_stamp|crash_stack|ppu_dispatch_table|ppu_seed_forms|ppu_run_extent_table|export_coverage|export_coverage_gate|check_tests|inline_hook_codegen|check_hle_read_guards_selftest|check_hle_write_guards_selftest|check_hle_guard_budget|check_guard_headers_used|check_range_extents|check_stub_success|build_id_generator|error_codes_ref|check_no_game_conditions)
            continue ;;   # scripts, not build-dir executables
    esac
    [ -x "$BUILD/$t" ] || missing="$missing $t"
done

rm -f "$TMP/ct.$$" "$TMP/ex.$$"
if [ -n "$(echo $missing | tr -d " ")" ]; then
    echo "check-tests: FAIL -- registered with ctest but not built: $missing" >&2
    exit 1
fi
echo "check-tests: clean -- every built executable is registered, and every registered one is built"
exit 0
