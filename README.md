# gushchizm

A C++20 terminal player inspired by Cubic Player for DOS.
Play MP3, FLAC and WAV with seven live visualizers.

![Ridge spectral landscape, Deck spectrum and Vector stereo scope](docs/preview.gif)

## Install

Download and extract the ZIP, then run the installer inside.

| Download | Installer | Install folder |
| --- | --- | --- |
| [macOS 12+ · Apple Silicon & Intel](https://github.com/budgerigan/gushchizm/releases/latest/download/gushchizm-macos-universal.zip) | `Install.command` | `~/.local/bin` |
| [Windows x64](https://github.com/budgerigan/gushchizm/releases/latest/download/gushchizm-windows-x64.zip) | `install-windows.cmd` | `%LOCALAPPDATA%\Programs\gushchizm` |

Both installers work offline and update your user `PATH` (zsh or bash on macOS).
Reopen your terminal and run **`gushchizm`** from any folder.
The builds are unsigned by a publisher and may trigger an OS warning.

```sh
gushchizm
gushchizm --demo
gushchizm "song.flac"
```

`1–3` Ridge, Deck, Vector · `4–7` Spectrum, Scope, History, Split · `C` Palette · `F` Fullscreen<br>
`Space` Pause · `←/→` Seek · `+/−` Volume · `O` Files · `Tab` Queue · `?` Help · `Q` Quit

## Build from source

Requires CMake 3.20+ and Xcode Command Line Tools or Visual Studio 2022 with C++. [miniaudio](https://github.com/mackron/miniaudio) is included.

Run `./build-macos.sh --install` or `.\build-windows.cmd --install`. Omit `--install` for a portable build.
