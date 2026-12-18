#!/usr/bin/env bash
# Tools/launch-smoke.sh - launch the app, check that it is still running a few seconds later, stop it.
# A regression safeguard for crashes in the MainComponent constructor, which no other test builds
# (S14: UI arrays sized for 4 drum slots were indexed with 16).
#
#   exit 0  app survived          exit 1  app exited or crashed (its exit code is printed)
#   exit 77 skipped: no GUI session here (not macOS, no WindowServer, or RAWDUB_SMOKE=0)
#
# Usage: Tools/launch-smoke.sh [seconds=6]      (run from anywhere inside the repo)
cd "$(git -C "$(dirname "$0")" rev-parse --show-toplevel)" || exit 2
SECS=${1:-6}
APP="build/RawDubPrototype_artefacts/Release/Raw Dub Prototype.app/Contents/MacOS/Raw Dub Prototype"

[ "${RAWDUB_SMOKE:-1}" = "0" ] && { echo "skipped: RAWDUB_SMOKE=0"; exit 77; }
[ "$(uname -s)" = "Darwin" ] || { echo "skipped: not macOS"; exit 77; }
pgrep -x WindowServer >/dev/null 2>&1 || { echo "skipped: no WindowServer (no GUI session)"; exit 77; }
[ -x "$APP" ] || { echo "app binary not built: $APP"; exit 1; }

LOG=$(mktemp "${TMPDIR:-/tmp}/rawdub-launch.XXXXXX")
"$APP" >"$LOG" 2>&1 &
PID=$!                      # only this process is ever stopped
sleep "$SECS"
if kill -0 "$PID" 2>/dev/null; then
    kill "$PID" 2>/dev/null; wait "$PID" 2>/dev/null
    echo "app still running after ${SECS}s (pid $PID), stopped it"
    rm -f "$LOG"; exit 0
fi
wait "$PID"; rc=$?
echo "app exited within ${SECS}s with code $rc (139 = segfault, 134 = abort)"; tail -20 "$LOG"
rm -f "$LOG"; exit 1
