#!/usr/bin/env bash
# CPU benchmark: default preset, every factory preset and a stress case at
# 48 kHz / 128 samples.  Full table in logs/bench.txt.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs
scripts/build.sh ColossusTests > logs/bench-build.txt 2>&1 || { cat logs/bench-build.txt; exit 1; }
BIN="build/ColossusTests_artefacts/Release/ColossusTests"
"$BIN" "[.bench]" --success > logs/bench.txt 2>&1 || true
sed -n '/CPU at 48 kHz/,/worst factory preset/p' logs/bench.txt | sed -E 's/^ +//'
