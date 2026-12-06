#!/bin/sh
# Launcher for the portable Linux folder.
HERE="$(dirname "$(readlink -f "$0")")"
# Only the X11 platform plugin is bundled; it runs through XWayland on Wayland desktops.
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-xcb}"
exec "$HERE/usr/bin/haste2-control" "$@"
