#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
if [ "$(uname -s)" != NetBSD ]; then
    echo 'Use this check inside the NetBSD guest.'
    exit 1
fi
export PATH="/usr/pkg/bin:/usr/X11R7/bin:$PATH"
export PKG_CONFIG_PATH="/usr/pkg/lib/pkgconfig:/usr/pkg/share/pkgconfig:/usr/X11R7/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
sh scripts/check_environment.sh
make
make test
