#!/usr/bin/env bash
# Configure (once) and build COLOSSUS.  Usage: scripts/build.sh [target ...]
# Full output goes to logs/build.log; only errors/warnings are echoed.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs
BUILD_DIR="${BUILD_DIR:-build}"
if [ ! -f "$BUILD_DIR/build.ninja" ]; then
    LAUNCHER=()   # ccache only speeds up rebuilds: used when it is installed
    if command -v ccache > /dev/null; then
        LAUNCHER=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
    fi
    # (The expansion below is for macOS' bash 3.2, where an empty array is "unbound".)
    cmake -S . -B "$BUILD_DIR" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER=/usr/bin/clang \
        -DCMAKE_CXX_COMPILER=/usr/bin/clang++ \
        ${LAUNCHER[@]+"${LAUNCHER[@]}"} \
        > logs/configure.log 2>&1 || { tail -40 logs/configure.log; exit 1; }
fi
TARGETS=("$@")
if [ ${#TARGETS[@]} -eq 0 ]; then TARGETS=(all); fi
set +e
cmake --build "$BUILD_DIR" --target "${TARGETS[@]}" > logs/build.log 2>&1
status=$?
set -e
grep -E "error|warning:" logs/build.log | grep -v "^ninja: build stopped" | head -60 || true
if [ $status -ne 0 ]; then
    echo "BUILD FAILED (see logs/build.log)"; tail -5 logs/build.log; exit $status
fi
echo "BUILD OK: ${TARGETS[*]}"
