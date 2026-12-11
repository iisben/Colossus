#!/usr/bin/env bash
# Build COLOSSUS (universal, ad-hoc signed) and install it for the current user:
#   VST3       -> ~/Library/Audio/Plug-Ins/VST3/Colossus.vst3
#   AU         -> ~/Library/Audio/Plug-Ins/Components/Colossus.component
#   Standalone -> ~/Applications/Colossus.app
# Only Colossus' own bundles are replaced.  Usage: scripts/install.sh [--no-build]
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs
if [ "${1:-}" != "--no-build" ]; then
    scripts/build.sh Colossus_VST3 Colossus_AU Colossus_Standalone > logs/install-build.txt 2>&1 || { tail -20 logs/install-build.txt; exit 1; }
fi
ART="build/Colossus_artefacts/Release"

install_bundle() {   # $1 = built bundle, $2 = destination folder
    local src="$1" dest="$2/$(basename "$1")"
    [ -d "$src" ] || { echo "missing $src (build first)"; exit 1; }
    mkdir -p "$2"
    rsync -a --delete "$src/" "$dest/"
    echo "installed $(basename "$src") -> $2"
}
install_bundle "$ART/VST3/Colossus.vst3"           "$HOME/Library/Audio/Plug-Ins/VST3"
install_bundle "$ART/AU/Colossus.component"        "$HOME/Library/Audio/Plug-Ins/Components"
install_bundle "$ART/Standalone/Colossus.app"      "$HOME/Applications"

# Make macOS rescan Audio Units so hosts see the new build at once.
killall -9 AudioComponentRegistrar 2>/dev/null || true
