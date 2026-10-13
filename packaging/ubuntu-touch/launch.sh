#!/bin/sh
# Ubuntu Touch launcher. Points a bundled Qt 6 at itself, since the click's
# copy of Qt is not where Qt expects to find its own plugins and QML modules.
#
# First FP4 startup was observed 2026-08-30; each new artifact still needs
# confined launch acceptance. QT_DEBUG_PLUGINS=1 enables plugin diagnostics.
set -e

# No external commands: the confinement profile denies exec of host
# coreutils (readlink/dirname died with Permission denied — observed on a
# real FP4, exit 126). lomiri-app-launch sets APP_DIR to the click root and
# starts us there, so pure-shell fallback chains cover every launch path.
DIR="${APP_DIR:-${0%/*}}"
[ "$DIR" = "$0" ] && DIR="$PWD"
ARCH_TRIPLET="${ARCH_TRIPLET:-aarch64-linux-gnu}"

# Confinement scopes writes to the PACKAGE's own directories, but
# lomiri-app-launch leaves the XDG variables pointing at the session-wide
# ones (measured on a real FP4: XDG_DATA_HOME=/home/phablet/.local/share).
# Qt then resolves AppDataLocation to ~/.local/share/MatrixClient/... which
# AppArmor denies, and the SDK reports "Rust SDK backend could not be
# initialised" because it cannot create its store.
#
# Scoping them here fixes every writable path at once — store, settings,
# caches, saved media — because they all go through QStandardPaths. The app
# creates the directories itself; no mkdir here, because the profile denies
# exec of host coreutils.
PKG="${APP_ID%%_*}"
[ -n "$PKG" ] || PKG="lightning.thomasredstone"
export XDG_DATA_HOME="$HOME/.local/share/$PKG"
export XDG_CACHE_HOME="$HOME/.cache/$PKG"
export XDG_CONFIG_HOME="$HOME/.config/$PKG"

export LD_LIBRARY_PATH="$DIR/lib/$ARCH_TRIPLET:$DIR/lib:${LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$DIR/qt6/plugins"
export QT_QPA_PLATFORM_PLUGIN_PATH="$DIR/qt6/plugins/platforms"
export QML2_IMPORT_PATH="$DIR/qt6/qml"
export QML_IMPORT_PATH="$DIR/qt6/qml"

# Lomiri is a Wayland compositor. If the platform plugin cannot load, the
# next thing to try is QT_QPA_PLATFORM=wayland-egl.
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-wayland}"

# Narrow/touch layout is owned by QML FormFactor, not launcher overrides.

[ -x "$DIR/bin/lightning-matrix" ] || {
    printf '%s\n' "Lightning UT: packaged executable missing; reinstall a complete compatible click" >&2
    exit 1
}
exec "$DIR/bin/lightning-matrix" --backend=rust "$@"
