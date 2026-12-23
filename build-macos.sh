#!/bin/sh
set -eu
cd "$(dirname "$0")"
cmake -S . -B build-mac -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-mac --config Release --parallel
ctest --test-dir build-mac -C Release --output-on-failure
cmake --install build-mac --prefix "$PWD/build-mac/local" --config Release
cp build-mac/local/bin/gushchizm ./gushchizm
cp launchers/*.command .
chmod +x gushchizm.command Demo.command
if [ "${1:-}" = "--install" ]; then
    exec sh ./install-macos.sh
fi
echo "Ready. Launch with ./gushchizm --demo or install with ./install-macos.sh"
