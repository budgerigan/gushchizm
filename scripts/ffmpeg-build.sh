#!/bin/sh
# Linux release dependency. Use the unmodified upstream source for both architectures.
# Run from a clean directory, or put ffmpeg-7.1.6.tar.xz there for an offline build.
set -eu
version=7.1.6
src="ffmpeg-$version"
archive="$src.tar.xz"
prefix="$PWD/ffmpeg"
if [ ! -f "$archive" ]; then
    curl -fL --retry 4 --retry-all-errors --connect-timeout 20 --max-time 180 \
        "https://ffmpeg.org/releases/$archive" -o "$archive"
fi
echo "d1406dea139dba8b99409d78222272fe25fe30cc5dad7e11c70874f45e4ed17f  $archive" | sha256sum --check
tar -xf "$archive"
cd "$src"
./configure --prefix="$prefix" \
    --disable-autodetect --disable-network --disable-doc --disable-programs \
    --disable-debug --disable-static --enable-shared --disable-x86asm \
    --disable-avdevice --disable-avfilter --disable-swscale --disable-postproc \
    --disable-everything --enable-protocol=file --enable-demuxer=aac,mov \
    --enable-parser=aac --enable-decoder=aac,alac --enable-swresample
make -j"$(nproc)"
make install
mkdir -p "$prefix/licenses"
cp COPYING.LGPLv2.1 "$prefix/licenses/ffmpeg-LGPL-2.1.txt"
cp LICENSE.md "$prefix/licenses/ffmpeg-LICENSE.md"
