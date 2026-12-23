#!/bin/sh
set -eu
unset CDPATH
cd "$(dirname "$0")"
if [ "$#" -gt 1 ] || { [ "$#" -eq 1 ] && [ "$1" != "--install" ]; }; then
    echo 'Usage: ./build-linux.sh [--install]' >&2
    exit 2
fi

cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-linux --config Release --parallel
ctest --test-dir build-linux -C Release --output-on-failure
cmake --install build-linux --prefix "$PWD/build-linux/local" --config Release
cp build-linux/local/bin/gushchizm ./gushchizm
if [ "${1:-}" = "--install" ]; then
    exec sh ./install-linux.sh
fi
echo "Ready. Launch with ./gushchizm --demo or install with ./install-linux.sh"
