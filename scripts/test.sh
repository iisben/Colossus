#!/usr/bin/env bash
# Builds and runs the offline-render test suite.  Prints one line per failure
# plus a summary; the full log is in logs/test.log.
#   scripts/test.sh            -> every test
#   scripts/test.sh "[tag]"    -> a Catch2 test spec
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs
scripts/build.sh ColossusTests > logs/test-build.txt 2>&1 || { cat logs/test-build.txt; exit 1; }
BIN="build/ColossusTests_artefacts/Release/ColossusTests"
[ -x "$BIN" ] || BIN="$(find build -type f -name ColossusTests -perm -u+x | head -1)"
set +e
"$BIN" --reporter compact "$@" > logs/test.log 2>&1
status=$?
set -e
grep -E "failed|FAIL|error" logs/test.log | head -80 || true
grep -E "All tests passed|test cases|Failed" logs/test.log | tail -1
exit $status
