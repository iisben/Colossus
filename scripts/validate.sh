#!/usr/bin/env bash
# Plug-in validation on the INSTALLED bundles (an AU is only visible to macOS
# once installed): scripts/install.sh, then pluginval at strictness 10 on the
# VST3 and the AU, then auval.  Full logs in logs/.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
mkdir -p logs
scripts/install.sh "$@"
sleep 3
VST3="$HOME/Library/Audio/Plug-Ins/VST3/Colossus.vst3"
AU="$HOME/Library/Audio/Plug-Ins/Components/Colossus.component"

PV="$ROOT/tools/pluginval/pluginval.app/Contents/MacOS/pluginval"
if [ ! -x "$PV" ]; then
    mkdir -p tools/pluginval
    curl -sSL -o tools/pluginval_macOS.zip "https://github.com/Tracktion/pluginval/releases/latest/download/pluginval_macOS.zip"
    unzip -q -o tools/pluginval_macOS.zip -d tools/pluginval
fi
status=0
for p in "$VST3" "$AU"; do
    name="$(basename "$p")"
    if "$PV" --strictness-level 10 --timeout-ms 600000 --validate "$p" > "logs/pluginval-$name.txt" 2>&1; then
        echo "pluginval level 10 PASSED: $name"
    else
        echo "pluginval level 10 FAILED: $name"; grep -E "!!!|FAILED" "logs/pluginval-$name.txt" | head -20; status=1
    fi
done
if auval -v aufx Clss Bnra > logs/auval.txt 2>&1; then
    echo "auval PASSED: aufx Clss Bnra"
else
    echo "auval FAILED"; grep -E "FAIL|ERROR" logs/auval.txt | head -20; status=1
fi
exit $status
