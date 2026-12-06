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

# Optional telemetry, switched on PER DEVICE by dropping a file — because
# an app launched from the grid has no shell to export anything from, and
# baking the switch into the click would turn "opt in" into "on for
# everyone who installs this build".
#
#   $XDG_CONFIG_HOME/telemetry.env      (i.e. ~/.config/<pkg>/telemetry.env)
#     LIGHTNING_TELEMETRY=1
#     LIGHTNING_OTEL_ENDPOINT=http://127.0.0.1:4318
#
# No file, no telemetry — which is also true if the file exists and says
# nothing this parser recognises. The file is inside the app's own confined
# directory, so nothing else on the device can write it.
#
# Parsed, never sourced: `.` on a file would execute whatever it contains,
# and a switch is not worth an arbitrary-code path. Only these two keys are
# honoured, the endpoint must look like a URL, and everything else is
# ignored. `read` is a shell builtin, which matters because the profile
# denies exec of host coreutils.
TELEMETRY_ENV="$XDG_CONFIG_HOME/telemetry.env"
if [ -r "$TELEMETRY_ENV" ]; then
    while IFS='=' read -r _key _value || [ -n "$_key" ]; do
        case "$_key" in
        LIGHTNING_TELEMETRY)
            [ "$_value" = "1" ] && export LIGHTNING_TELEMETRY=1
            ;;
        LIGHTNING_OTEL_ENDPOINT)
            case "$_value" in
            http://*|https://*) export LIGHTNING_OTEL_ENDPOINT="$_value" ;;
            esac
            ;;
        # The Rust SDK's own sanitized tracing (crate=level filters), read
        # by the same env-filter a desktop run uses. Restricted to filter
        # syntax: letters, digits and the separators tracing uses.
        RUST_LOG)
            case "$_value" in
            *[!A-Za-z0-9_:=,\[\]]*) ;;
            *) export RUST_LOG="$_value" ;;
            esac
            ;;
        esac
    done < "$TELEMETRY_ENV"
fi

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
