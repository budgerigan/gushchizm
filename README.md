# gushchizm

A C++20 terminal player for macOS and Windows, inspired by Cubic Player for DOS.
Play MP3, FLAC and WAV with seven live visualizers.

![Ridge spectral landscape, Deck spectrum and Vector stereo scope](docs/preview.gif)

## Build and run

Requires CMake 3.20+ and a C++20 compiler. [miniaudio](https://github.com/mackron/miniaudio) is included.

| Platform | Build and test | Play the demo |
| --- | --- | --- |
| macOS · Xcode Command Line Tools | `./build-macos.sh` | `./gushchizm --demo` |
| Windows x64 · Visual Studio 2022 with C++ | `.\build-windows.cmd` | `.\gushchizm.exe --demo` |

Pass a file or folder, or run without arguments to browse.

`1–3` Ridge, Deck, Vector · `4–7` Spectrum, Scope, History, Split · `C` Palette · `F` Fullscreen<br>
`Space` Pause · `←/→` Seek · `+/−` Volume · `O` Files · `Tab` Queue · `?` Help · `Q` Quit
