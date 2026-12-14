# Changelog

## Unreleased

- Recalculate slice tail metadata when splitting, merging, creating or changing bounds, preserving the selected bounds, PCM and untouched records.

## 0.1.0 — 14 December 2026

First release of ESX Library Editor, a native editor for Korg ESX-1 and ESX-1SD
libraries. It includes the sample, pattern, Song and global settings editors,
with sample playback. Pattern and Song playback are not included.

### Libraries

- Open `.esx` files or drop them on the window, with checks on signatures, sizes and audio addresses.
- New empty ESX-1 or ESX-1SD library (File › New Library…).
- Save to a copy with read-back verification and atomic replacement; the open file is never overwritten.
- Shared Undo/Redo for samples, patterns, Songs and global settings, kept after saving.
- On macOS: file name, tags and location from the window title.

### Samples

- List with search, filters and counts; waveform with zoom down to single frames.
- Start, End and Loop start markers; Stretch Step and Play Level.
- 16-bit PCM mono/stereo WAV import, WAV export, replace, delete, copy, move, swap and clipboard, also across libraries.
- Sample preview honouring Start/End, loop and Play Level.
- Manual slice editor: bounds, split, merge, length in steps and renumbering of pattern references, with single-slice preview.

### Pattern

- 256 patterns with search and bank filter; name, BPM and pattern parameters.
- Sequencer with steps, notes, gate, Accent, part state and motion sequences (add, edit, delete).
- Part sound parameters, FX1–FX3 effects, sample assignment with preview (▶) of the assigned sample.
- Clipboard and management of patterns, parts and step blocks; copying, moving and swapping patterns updates the Songs.

### Song

- 64 Songs: name, BPM, Tempo Lock, Mute Hold, next Song.
- Position chain with pattern and transpose; insert, delete and move keep recorded events.

### Global settings

- Memory Protect, arpeggiator, Audio In, clock and MIDI messages, pitch bend, channels, part MIDI notes, control change map and Pattern Set.

### Interface

- English user interface; decimal values use a point (a comma is still accepted when typing BPM).
- Smooth scrolling in the Global, Samples, Pattern and slice panels: the scrolled contents move as one view and trackpad deltas are coalesced.

### Not included in this version

- Pattern and Song playback (renderer, effects, filters, motion, time-stretch, Valve Force), still in development on the `main` branch.
- Audio In part, automatic slice transient detection.

### Verification

- macOS 14+ on Apple Silicon, static wxWidgets 3.3.4.
- 12 CTest engine suites and native UI tests (Pattern, Song, step blocks, slices, Global, waveform) on the factory library, read-only.
- Not yet done: testing on a physical ESX-1 and interactive testing on Windows and Linux. Always keep a copy of your original libraries.
