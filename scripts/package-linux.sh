#!/bin/bash
# Called from the project root after CMake and CTest.
set -euo pipefail
case "$(uname -m)" in
    x86_64) arch=x64 ;;
    aarch64) arch=arm64 ;;
    *) echo "Unsupported release architecture" >&2; exit 1 ;;
esac
pkg="gushchizm-linux-$arch"
mkdir -p "$pkg/lib"
cmake --install build --prefix "$PWD/build/stage" --config Release
cp build/stage/bin/gushchizm README.md install-linux.sh "$pkg/"
cp -R build/licenses "$pkg/"
cp ffmpeg/licenses/* scripts/ffmpeg-build.sh "$pkg/licenses/"
# Copy only the four runtime libraries under their SONAME, without development symlinks.
for lib in ffmpeg/lib/*.so.*; do
    if [[ "$lib" =~ [.]so[.][0-9]+$ ]]; then
        cp -L "$lib" "$pkg/lib/"
    fi
done
strip --strip-unneeded "$pkg/gushchizm" "$pkg/lib/"*.so.*
tar -czf "$pkg.tar.gz" "$pkg"

mkdir -p unpacked
tar -xzf "$pkg.tar.gz" -C unpacked
player="$PWD/unpacked/$pkg/gushchizm"
test -x "$player"
test -x "$(dirname "$player")/install-linux.sh"
# The package must be relocatable without the build tree or a system FFmpeg.
unset LD_LIBRARY_PATH
ldd "$player" | tee build/dependencies.txt
for lib in libavformat libavcodec libavutil libswresample; do
    grep -F "=> $PWD/unpacked/$pkg/lib/$lib.so." build/dependencies.txt
done
"$player" --version
sh tests/install-linux.sh "$player"
