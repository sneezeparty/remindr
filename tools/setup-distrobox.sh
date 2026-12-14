#!/usr/bin/env bash
# Creates the `remindr-dev` Fedora distrobox and installs Remindr's build dependencies.
# Runs entirely as your user; `sudo` below is the container's own passwordless sudo, not the host's.
set -euo pipefail
BOX=${REMINDR_BOX:-remindr-dev}
if ! distrobox list | awk -F'|' '{gsub(/ /,"",$2); print $2}' | grep -qx "$BOX"; then
    distrobox create --yes --name "$BOX" --image registry.fedoraproject.org/fedora-toolbox:45
fi
distrobox enter "$BOX" -- sudo dnf install -y \
    cmake ninja-build gcc-c++ extra-cmake-modules \
    qt6-qtbase-devel qt6-qtwayland-devel \
    kf6-kwindowsystem-devel kf6-kstatusnotifieritem-devel kf6-kglobalaccel-devel kf6-karchive-devel \
    plasma-integration breeze-icon-theme plasma-breeze-qt6 \
    dbus-daemon appstream
echo "Distrobox '$BOX' is ready. Build with: ./tools/build.sh"
