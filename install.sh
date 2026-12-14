#!/usr/bin/env bash
# User-level installer for Remindr. Never uses sudo on the host.
#
#   ./install.sh               Build and install the Flatpak for your user (recommended on Bazzite)
#   ./install.sh --bundle      Same, and also write remindr.flatpak (a single file you can copy to another machine)
#   ./install.sh --distrobox   Developer install: build in the remindr-dev distrobox, launch through distrobox
#   ./install.sh --uninstall   Remove either install (your tasks and saved files are kept)
set -euo pipefail
cd "$(dirname "$0")"
APP_ID=local.remindr.tasks
BOX=${REMINDR_BOX:-remindr-dev}
BIN_DIR="${REMINDR_BIN_DIR:-$HOME/.local/bin}"
LIB_DIR="${REMINDR_LIB_DIR:-$HOME/.local/lib/remindr}"
DATA_DIR="${REMINDR_DATA_DIR:-${XDG_DATA_HOME:-$HOME/.local/share}}"
MODE=flatpak
BUNDLE=0
for arg in "$@"; do
    case "$arg" in
        --distrobox) MODE=distrobox ;;
        --bundle) BUNDLE=1 ;;
        --uninstall) MODE=uninstall ;;
        -h|--help) sed -n '2,8p' "$0"; exit 0 ;;
        *) echo "Unknown option: $arg" >&2; exit 2 ;;
    esac
done

write_cli_wrapper() { # $1 = command line to exec
    mkdir -p "$BIN_DIR"
    cat > "$BIN_DIR/remindr" <<WRAP
#!/bin/sh
# Installed by Remindr's install.sh. Lets you run \`remindr --toggle\` etc. from a shell or a custom shortcut.
$1 "\$@"
WRAP
    chmod +x "$BIN_DIR/remindr"
}

case "$MODE" in
flatpak)
    command -v flatpak >/dev/null || { echo "flatpak is required" >&2; exit 1; }
    flatpak --user remote-add --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
    flatpak --user install -y --noninteractive flathub org.flatpak.Builder
    # The builder fetches org.kde.Sdk//6.11 and org.kde.Platform//6.11 for your user if they're missing.
    flatpak run org.flatpak.Builder --user --install --force-clean --install-deps-from=flathub \
        --state-dir=.flatpak-builder .flatpak-build flatpak/$APP_ID.yml
    if [ "$BUNDLE" = 1 ]; then
        flatpak run org.flatpak.Builder --export-only --repo=repo .flatpak-build flatpak/$APP_ID.yml
        flatpak build-bundle repo remindr.flatpak $APP_ID --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo
        echo "Wrote $(pwd)/remindr.flatpak  (install elsewhere with: flatpak install --user remindr.flatpak)"
    fi
    write_cli_wrapper "exec flatpak run $APP_ID"
    echo
    echo "Installed. The launcher and icon are exported to $DATA_DIR/flatpak/exports/share."
    echo "Start it from the app menu (\"Remindr\") or run: flatpak run $APP_ID"
    ;;
distrobox)
    command -v distrobox >/dev/null || { echo "distrobox is required" >&2; exit 1; }
    ./tools/setup-distrobox.sh
    ./tools/build.sh
    STAGE=$(mktemp -d)
    trap 'rm -rf "$STAGE"' EXIT
    distrobox enter "$BOX" -- cmake --install build --prefix "$STAGE" >/dev/null
    # The binary is linked against the container's Qt, so it lives outside PATH and is started through distrobox.
    install -Dm755 "$STAGE/bin/remindr" "$LIB_DIR/remindr"
    write_cli_wrapper "unset LD_LIBRARY_PATH QT_PLUGIN_PATH QML2_IMPORT_PATH; exec distrobox enter $BOX -- \"$LIB_DIR/remindr\""
    install -Dm644 "$STAGE/share/icons/hicolor/scalable/apps/$APP_ID.svg" "$DATA_DIR/icons/hicolor/scalable/apps/$APP_ID.svg"
    install -Dm644 "$STAGE/share/metainfo/$APP_ID.metainfo.xml" "$DATA_DIR/metainfo/$APP_ID.metainfo.xml"
    sed "s|^Exec=remindr|Exec=$BIN_DIR/remindr|" "$STAGE/share/applications/$APP_ID.desktop" > "$STAGE/app.desktop"
    install -Dm644 "$STAGE/app.desktop" "$DATA_DIR/applications/$APP_ID.desktop"
    command -v update-desktop-database >/dev/null && update-desktop-database "$DATA_DIR/applications" || true
    echo
    echo "Installed (distrobox mode). Start \"Remindr\" from the app menu or run: $BIN_DIR/remindr"
    ;;
uninstall)
    "$BIN_DIR/remindr" --quit 2>/dev/null || true
    flatpak --user uninstall -y --noninteractive $APP_ID 2>/dev/null || true
    rm -f "$BIN_DIR/remindr" "$LIB_DIR/remindr" \
        "$DATA_DIR/applications/$APP_ID.desktop" "$DATA_DIR/icons/hicolor/scalable/apps/$APP_ID.svg" \
        "$DATA_DIR/metainfo/$APP_ID.metainfo.xml" "${XDG_CONFIG_HOME:-$HOME/.config}/autostart/$APP_ID.desktop"
    rmdir "$LIB_DIR" 2>/dev/null || true
    echo "Removed Remindr. Your tasks and settings were kept:"
    echo "  native:  $DATA_DIR/$APP_ID  and  ${XDG_CONFIG_HOME:-$HOME/.config}/$APP_ID"
    echo "  flatpak: $HOME/.var/app/$APP_ID"
    echo "The shortcut entry can be removed in System Settings → Keyboard → Shortcuts → Remindr."
    ;;
esac
