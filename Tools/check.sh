#!/usr/bin/env bash
# Tools/check.sh - the gate for every stage (IMPLEMENTATION_PLAN.md §2). Release build.
#
#   build -> RawDubTests -> contract regressions -> known failures (ceiling + per-ID list)
#         -> audio-thread allocation check (demos) -> launch smoke (Tools/launch-smoke.sh) -> golden renders -> block-size error vs baseline
#
# Goldens and block sizes run on the TRACKED demos only (git ls-files 'demos/*.json',
# copied to a temporary directory), so untracked local demos in demos/ (for example
# Steppers149_Machines.json, which uses local sample paths) never reach RawDubBaseline.
#
# Usage: Tools/check.sh            (from anywhere inside the repo)
set -u
cd "$(git -C "$(dirname "$0")" rev-parse --show-toplevel)" || exit 2

KNOWN_FAILURES_MAX=22                       # ceiling on FAIL lines of `RawDubRegressions known-failures`
GOLDEN=Tools/baseline/golden-mac-arm64.txt  # Mac arm64; the Linux golden is left unchanged
BLOCKS=Tools/baseline/blocks-mac-arm64.txt  # block-size error (max and RMS) vs the 512-frame render
KNOWN_LIST=Tools/baseline/known-failures.txt  # one ID per known failing check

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
step "audio-thread allocations: zero while rendering the demos" "$R" realtime "$DEMOS"

echo "== launch smoke (the app starts and keeps running)"
"$(dirname "$0")/launch-smoke.sh" >"$LOG" 2>&1; rc=$?
cat "$LOG"
case $rc in
    0)  summary+=("PASS  launch smoke: the app starts and keeps running") ;;
    77) summary+=("SKIP  launch smoke: $(head -1 "$LOG")") ;;
    *)  summary+=("FAIL  launch smoke: the app crashed or exited at startup"); fail=1 ;;
esac

echo "== RawDubRegressions known-failures (identified one by one)"
"$R" known-failures >"$LOG" 2>&1
# ID = "<group> | <label>" of every FAIL line, measured values stripped.
awk '/^== /{next} /^[0-9]+ of [0-9]+ checks/{next} /^[^ ]/ && NF {g=$0; next}
     /^  FAIL /{l=$0; sub(/^  FAIL /,"",l); sub(/ - .*/,"",l); print g " | " l}' "$LOG" | LC_ALL=C sort >"$LOG.now"
grep -v '^#' "$KNOWN_LIST" | LC_ALL=C sort >"$LOG.listed"
kf=$(wc -l <"$LOG.now" | tr -d ' ')
newf=$(LC_ALL=C comm -13 "$LOG.listed" "$LOG.now")
gone=$(LC_ALL=C comm -23 "$LOG.listed" "$LOG.now")
rm -f "$LOG.now" "$LOG.listed"
if [ -n "$newf" ]; then
    summary+=("FAIL  NEW known-failure IDs (not in $KNOWN_LIST):"); fail=1
    while IFS= read -r l; do summary+=("        + $l"); done <<<"$newf"
fi
if [ "$kf" -gt "$KNOWN_FAILURES_MAX" ]; then
    summary+=("FAIL  known failures grew: $kf > $KNOWN_FAILURES_MAX"); fail=1
fi
if [ -n "$gone" ]; then
    summary+=("NOTE  RESOLVED known failures, now passing; delete them from $KNOWN_LIST:")
    while IFS= read -r l; do summary+=("        - $l"); done <<<"$gone"
fi
[ -z "$newf" ] && [ "$kf" -le "$KNOWN_FAILURES_MAX" ] && summary+=("PASS  known failures: $kf (ceiling $KNOWN_FAILURES_MAX, no new IDs)")

# D10 grep guard (S7a): the UI may not write step data or pattern operations
# straight into the engine; those go through EditController. Categories are
# added by S7b (parameters, mixing) and S7c (curves, sections, song).
echo "== edit-path guard: MainComponent.cpp has no direct step/pattern/parameter/mixing writes"
if grep -nE 'Pattern(Slot)?\(\)\.(toggle|setLevel|setSemitoneOffset|setChordIsMinor|setActiveLength|setOn|clearAll)|engine\.(setCurrent[A-Za-z]*PatternIndex|make[A-Za-z]*PatternUnique|pasteToCurrent[A-Za-z]*Pattern)|bank<[^>]*>\(\)\.(setCurrentIndex|pasteClipboardToCurrent|forkCurrentIntoFreeSlot)' Source/MainComponent.cpp >"$LOG"; then
    summary+=("FAIL  edit-path guard: direct engine writes in MainComponent.cpp (use EditController):"); fail=1
    while IFS= read -r l; do summary+=("        $l"); done <"$LOG"
else
    summary+=("PASS  edit-path guard (step data and pattern operations)")
fi
# S7b: parameters and mixing. Any atomic store, mute or preset applied from
# the UI must be an EditController call.
if grep -nE '\.store \(|->store \(|setMuted \(|applyPreset \(' Source/MainComponent.cpp | grep -vE 'edit\.' >"$LOG"; then
    summary+=("FAIL  edit-path guard: direct parameter/mixing writes in MainComponent.cpp (use EditController):"); fail=1
    while IFS= read -r l; do summary+=("        $l"); done <"$LOG"
else
    summary+=("PASS  edit-path guard (parameters, presets, volume, mute, sends, delay)")
fi
# S7c: DRAW and arrangement. Curve and override mutators, section save/recall/
# duplicate/clear and song edits. With S7c every covered category is guarded:
# MainComponent.cpp writes engine state only through EditController (tempo,
# transport and sample loading excepted by decision).
if grep -nE 'setPointValue|setPointPosition|insertPoint|removePoint|removeCurve|getOrCreateCurve|getOrCreateOverride|removeOverride|resetToValue|engine\.(recallGlobalPattern|saveCurrentAsGlobalPattern|copySectionVoicingOverrides|clearGlobalPattern|addSongSection|removeSongSection|moveSongSection)|songSectionAt \(.*\)\.(label|globalPatternSlot|repeatCount)' Source/MainComponent.cpp | grep -vE 'edit\.' >"$LOG"; then
    summary+=("FAIL  edit-path guard: direct curve/section/song writes in MainComponent.cpp (use EditController):"); fail=1
    while IFS= read -r l; do summary+=("        $l"); done <"$LOG"
else
    summary+=("PASS  edit-path guard (curves, section overrides, sections, song)")
fi

step "golden renders ($GOLDEN)" "$B" check "$DEMOS" "$GOLDEN"
step "block-size error vs baseline ($BLOCKS)" "$B" blocks "$DEMOS" "$BLOCKS"

echo; echo "---- check.sh summary ----"
printf '%s\n' "${summary[@]}"
[ $fail -eq 0 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit $fail
