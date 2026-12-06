#!/bin/sh
# Launcher for the portable Linux folder.
HERE="$(dirname "$(readlink -f "$0")")"
exec "$HERE/usr/bin/haste2ctl" "$@"
