# ESX Library Editor

A native desktop editor for **Korg ESX-1 / ESX-1SD** sample libraries (`.esx` files).

![Pattern editor](docs/screenshots/pattern.png)

## Download

Get the package for your system from the **[latest release](https://github.com/geovnn/esx-library-editor/releases/latest)**. Nothing else to install.

| System | Package |
| --- | --- |
| macOS 14+ on Apple Silicon | `ESX-Library-Editor-0.1.0-macOS-arm64.zip` |
| Windows 10/11 x64 | `ESX-Library-Editor-0.1.0-Windows-x64.zip` |
| Windows 11 on ARM | `ESX-Library-Editor-0.1.0-Windows-arm64.zip` |
| Linux x86_64 (glibc 2.34+, GTK 3) | `ESX-Library-Editor-0.1.0-Linux-x86_64.tar.gz` |
| Linux arm64 (glibc 2.34+, GTK 3) | `ESX-Library-Editor-0.1.0-Linux-arm64.tar.gz` |

The apps are not notarized or code-signed. On macOS, right-click the app the first time and choose **Open**. On Windows, if SmartScreen appears, choose **More info › Run anyway**. On Linux, extract the archive and run `./esx-library-editor`. It works on Ubuntu 22.04+, Debian 12+ and Fedora 35+.

## Features

- **Samples** — browse, search and filter; waveform with zoom; Start/End/Loop markers, Stretch Step and Play Level; import/export 16-bit WAV; replace, delete, copy, move and swap, also between libraries.
- **Slices** — manual slice editor (bounds, split, merge, length in steps) that keeps pattern references in sync and recalculates tail metadata for edited regions.
- **Patterns** — name, BPM and parameters; step sequencer with notes, gates and Accent; part parameters, FX1–FX3 and motion sequences; copy/paste of patterns, parts and step blocks.
- **Songs** — name, BPM, Tempo Lock, Mute Hold, next Song and the position chain; recorded events follow their positions.
- **Global settings** — MIDI, arpeggiator, Audio In, part notes, control change map and Pattern Set.
- **Sample preview** with markers, loop and Play Level.
- **Safe editing** — full Undo/Redo; changes are written only with *File › Save ESX Copy*, after a read-back check. The file you opened is never overwritten.

Not included yet: pattern and Song playback, the Audio In part, automatic slice detection.

> **Note:** not yet tested on a physical ESX-1. Keep a copy of your original libraries.

## Screenshots

| Samples | Song |
| --- | --- |
| ![Samples](docs/screenshots/samples.png) | ![Song](docs/screenshots/song.png) |

| Global settings | Slice editor |
| --- | --- |
| ![Global settings](docs/screenshots/global.png) | ![Slice editor](docs/screenshots/slices.png) |

## Documentation

The [user guide](docs/user-guide.md) covers every editor, keyboard shortcut and file format detail. Changes are listed in the [changelog](CHANGELOG.md).

## Building

Requires CMake 3.24+, a C++17 compiler and wxWidgets 3.2+ (on Linux also the GTK development packages).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Useful options: `-DwxWidgets_CONFIG_EXECUTABLE=/path/to/wx-config`, `-DESX_BUILD_GUI=OFF` (engine and `esx-inspect` command-line tool only), `-DESX_BUILD_GUI_TESTS=ON` (native UI tests; they need a desktop session and an ESX library). Release builds for Windows and Linux are tested in virtual machines (automated and native UI tests); only macOS has also been tried by hand.

## Credits

The ESX format was studied through skratchdot's [Open Electribe Editor](https://github.com/skratchdot/open-electribe-editor). This is a new implementation in C++ with wxWidgets.

## License

[MIT](LICENSE). The bundled wxWidgets library and its components keep their own licences, included in the app.
