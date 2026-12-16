#!/usr/bin/env bash
# Tools/check.sh - the gate for every stage (IMPLEMENTATION_PLAN.md §2). Release build.
#
#   build -> RawDubTests -> contract regressions -> known-failure count (must not grow)
#         -> golden renders -> block-size report
#
# Goldens and block sizes run on the TRACKED demos only (git ls-files 'demos/*.json',
# copied to a temporary directory), so untracked local demos in demos/ (for example
# Steppers149_Machines.json, which uses local sample paths) never reach RawDubBaseline.
#
# Usage: Tools/check.sh            (from anywhere inside the repo)
set -u
cd "$(git -C "$(dirname "$0")" rev-parse --show-toplevel)" || exit 2

KNOWN_FAILURES_MAX=22                       # RawDubRegressions known-failures: FAIL lines; lower it as defects are fixed
GOLDEN=Tools/baseline/golden-mac-arm64.txt  # Mac arm64; the Linux file is stale (see its header)

ART=build
R=$ART/RawDubRegressions_artefacts/Release/RawDubRegressions
T=$ART/RawDubTests_artefacts/Release/RawDubTests
B=$ART/RawDubBaseline_artefacts/Release/RawDubBaseline

DEMOS=$(mktemp -d "${TMPDIR:-/tmp}/rawdub-demos.XXXXXX")
LOG=$(mktemp "${TMPDIR:-/tmp}/rawdub-check.XXXXXX")
trap 'rm -rf "$DEMOS" "$LOG"' EXIT
git ls-files 'demos/*.json' | while IFS= read -r f; do cp "$f" "$DEMOS/"; done

fail=0
declare -a summary
step() {  # step <label> <command...>
    local label=$1; shift
    echo "== $label"
    if "$@" >"$LOG" 2>&1; then summary+=("PASS  $label")
    else summary+=("FAIL  $label"); fail=1; tail -40 "$LOG"; fi
}

step "configure (Release)" cmake -S . -B "$ART" -DCMAKE_BUILD_TYPE=Release
step "build" cmake --build "$ART" --target RawDubPrototype RawDubTests RawDubRegressions RawDubBaseline RawDubRender RawDubDemo -j8
step "RawDubTests" "$T"
step "RawDubRegressions (contract)" "$R"

echo "== RawDubRegressions known-failures (report only)"
"$R" known-failures >"$LOG" 2>&1
kf=$(grep -c '^  FAIL' "$LOG")
if [ "$kf" -le "$KNOWN_FAILURES_MAX" ]; then summary+=("PASS  known failures: $kf (max $KNOWN_FAILURES_MAX)")
else summary+=("FAIL  known failures grew: $kf > $KNOWN_FAILURES_MAX"); fail=1; fi

step "golden renders ($GOLDEN)" "$B" check "$DEMOS" "$GOLDEN"

echo "== block-size invariance (report only)"
"$B" blocks "$DEMOS" >"$LOG" 2>&1; rc=$?
nd=$(grep -c ' differs ' "$LOG"); ni=$(grep -c ' identical ' "$LOG")
if [ $rc -eq 0 ]; then summary+=("INFO  blocks: $ni identical, $nd differ (rms ~1e-5, report only)")
else summary+=("FAIL  blocks: RawDubBaseline exited $rc"); fail=1; tail -20 "$LOG"; fi

echo; echo "---- check.sh summary ----"
printf '%s\n' "${summary[@]}"
[ $fail -eq 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit $fail
