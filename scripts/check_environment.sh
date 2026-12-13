#!/bin/sh
set -eu
uname -srm
missing=0
for tool in cc make pkg-config; do
    command -v "$tool" || { echo "Missing $tool"; missing=1; }
done
for lib in gtk+-3.0 cairo glib-2.0; do
    if version=$(pkg-config --modversion "$lib"); then
        echo "$lib $version"
    else
        missing=1
    fi
done
echo "DISPLAY=${DISPLAY:-unset (core only)}"
for tool in ps fstat ktrace kdump xdpyinfo Xvfb; do
    command -v "$tool" || echo "$tool unavailable (optional)"
done
if [ "$missing" -ne 0 ]; then
    echo 'NetBSD: install comp set, then pkgin install gtk3+ cairo pkgconf'
fi
exit "$missing"
