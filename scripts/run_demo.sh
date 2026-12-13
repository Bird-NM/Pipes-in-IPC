#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
: "${DISPLAY:?Start X11 first}"
make all
exec ./bin/ipc_studio
