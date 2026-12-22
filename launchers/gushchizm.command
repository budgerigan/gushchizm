#!/bin/sh
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
if [ "$#" -eq 0 ]; then
    cd "$HOME"
fi
exec "$here/gushchizm" "$@"
