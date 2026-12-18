#!/bin/bash
# P1 benchmark harness. Standalone: builds with clang++, touches nothing in Source/ or build/.
#   Tools/bench/run.sh [OUTDIR] [E2DIR]      OUTDIR default /tmp/bassv2_bench; E2DIR holds mapM5.npy (only needed to regenerate coeffs.h and for parity)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="${1:-/tmp/bassv2_bench}"; E2="${2:-$HOME/Music/RawDub Analysis/bass_v2/E2}"
PY="${PYTHON:-$HOME/.venvs/rawdub-analysis/bin/python}"
mkdir -p "$OUT/dump"
clang++ -std=c++17 -O3 -march=native -Wall -Wextra -o "$OUT/bassv2_bench" "$HERE/bassv2_bench.cpp"
"$OUT/bassv2_bench" design 44100; "$OUT/bassv2_bench" design 48000; "$OUT/bassv2_bench" design 96000
"$OUT/bassv2_bench" accuracy 44100
"$OUT/bassv2_bench" soak 44100 120
for fs in 44100 48000 96000; do "$OUT/bassv2_bench" bench $fs > "$OUT/bench_$fs.log"; done
"$OUT/bassv2_bench" dump "$OUT/dump" 44100
"$PY" "$HERE/parity.py" "$E2" "$OUT/dump"
echo "logs in $OUT"
