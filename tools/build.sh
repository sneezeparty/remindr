#!/usr/bin/env bash
# Builds Remindr inside the remindr-dev distrobox (or directly if already inside a container).
set -euo pipefail
cd "$(dirname "$0")/.."
if [ ! -e /run/.containerenv ] && [ ! -e /.dockerenv ]; then
    exec distrobox enter remindr-dev -- "$PWD/tools/build.sh" "$@"
fi
unset LD_LIBRARY_PATH QT_PLUGIN_PATH QML2_IMPORT_PATH  # never pick up host Qt plugins/overlays
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX="$HOME/.local" -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
