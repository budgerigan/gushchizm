# gushchizm

A C++20 terminal music player for macOS and Windows, inspired by Cubic Player for DOS.
Play MP3, FLAC and WAV files with a live spectrum, stereo oscilloscope or spectrogram.

![gushchizm cycling through its four visualizer modes](docs/preview.gif)

## Build and run

Requires CMake 3.20+ and a C++20 compiler. [miniaudio](https://github.com/mackron/miniaudio) is included.

| Platform | Build and test | Play the demo |
| --- | --- | --- |
| macOS · Xcode Command Line Tools | `./build-macos.sh` | `./gushchizm --demo` |
| Windows x64 · Visual Studio 2022 with C++ | `.\build-windows.cmd` | `.\gushchizm.exe --demo` |

Pass a file or folder to play it, or run without arguments to browse.

`1–4` Change view · `Space` Pause · `←/→` Seek · `+/−` Volume · `Tab` Queue · `?` Help · `Q` Quit
