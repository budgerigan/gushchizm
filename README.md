# gushchizm

A C++20 terminal player inspired by Cubic Player for DOS.
Seven live visualizers. Plays MP3, FLAC, WAV, AIFF, Ogg Vorbis, Opus,
AAC, M4A (AAC or ALAC) and tracker modules (MOD, XM, S3M, IT).

![Ridge spectral landscape, Deck spectrum and Vector stereo scope](docs/preview.gif)

## Install

Extract the archive for your platform and run the installer inside.

| Download | Installer | Install folder |
| --- | --- | --- |
| [macOS 12+ · Apple Silicon & Intel](https://github.com/budgerigan/gushchizm/releases/latest/download/gushchizm-macos-universal.zip) | `Install.command` | `~/.local/bin` |
| [Linux x86-64](https://github.com/budgerigan/gushchizm/releases/latest/download/gushchizm-linux-x64.tar.gz) | `./install-linux.sh` | `~/.local/bin` |
| [Linux ARM64](https://github.com/budgerigan/gushchizm/releases/latest/download/gushchizm-linux-arm64.tar.gz) | `./install-linux.sh` | `~/.local/bin` |
| [Windows x64](https://github.com/budgerigan/gushchizm/releases/latest/download/gushchizm-windows-x64.zip) | `install-windows.cmd` | `%LOCALAPPDATA%\Programs\gushchizm` |

The installers work offline and update your user `PATH` (bash or zsh on Unix).
Reopen your terminal and run **`gushchizm`** from any folder.

Linux requires glibc 2.35+ and PulseAudio (including PipeWire-Pulse) or ALSA.
The Linux packages include [FFmpeg](https://ffmpeg.org/) libraries under LGPL 2.1 or later.
[Matching source](https://github.com/budgerigan/gushchizm/releases/latest/download/ffmpeg-7.1.6.tar.xz).

Windows N needs the Media Feature Pack for AAC and ALAC.
The builds are unsigned by a publisher and may trigger an OS warning.

```sh
gushchizm
gushchizm --demo
gushchizm "song.flac"
```

`1–3` Ridge, Deck, Vector · `4–7` Spectrum, Scope, History, Split · `C` Palette · `F` Fullscreen<br>
`Space` Pause · `←/→` Seek · `+/−` Volume · `O` Files · `L` Drives · `Tab` Queue · `?` Help · `Q` Quit

Press **L** to switch drives, **Enter** to open one, **R** to refresh the list or **Esc** to go back.
Backspace at the root of a drive also opens the list.

## Build from source

Use CMake 3.20+ and a C++20 compiler. The first build downloads Xiph libraries and libxmp-lite.
Run `./build-linux.sh --install`, `./build-macos.sh --install` or `.\build-windows.cmd --install`.
Omit `--install` for a local build.

Linux source builds need pkg-config and FFmpeg 5.1+ development libraries
(`libavformat-dev libavcodec-dev libavutil-dev libswresample-dev` on Debian/Ubuntu).
