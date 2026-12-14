# ESX Library Editor

A native desktop editor for **Korg ESX-1 / ESX-1SD** sample libraries (`.esx` files).

![Pattern editor](docs/screenshots/pattern.png)

## Download

**[ESX Library Editor 0.1.0 for macOS](https://github.com/geovnn/esx-library-editor/releases/latest)** — macOS 14+ on Apple Silicon, no other software to install.

The app is not notarized: on first launch, right-click it and choose **Open**.

## Features

- **Samples** — browse, search and filter; waveform with zoom; Start/End/Loop markers, Stretch Step and Play Level; import/export 16-bit WAV; replace, delete, copy, move and swap, also between libraries.
- **Slices** — manual slice editor (bounds, split, merge, length in steps) that keeps pattern references in sync.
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

Useful options: `-DwxWidgets_CONFIG_EXECUTABLE=/path/to/wx-config`, `-DESX_BUILD_GUI=OFF` (engine and `esx-inspect` command-line tool only), `-DESX_BUILD_GUI_TESTS=ON` (native UI tests; they need a desktop session and an ESX library). The code also builds on Windows and Linux, but 0.1.0 has only been tested on macOS.

## Credits

The ESX format was studied through skratchdot's [Open Electribe Editor](https://github.com/skratchdot/open-electribe-editor). This is a new implementation in C++ with wxWidgets.

## License

[MIT](LICENSE). The bundled wxWidgets library and its components keep their own licences, included in the app.
