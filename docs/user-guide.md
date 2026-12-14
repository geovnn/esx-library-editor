# ESX Library Editor — user guide

Detailed reference for ESX Library Editor 0.1.0. For a quick overview, downloads and build instructions see the [README](../README.md).

## Features

- Open a `.esx` file or drop it on the window, with checks on signatures, sizes and audio addresses.
- Create a new empty library for ESX-1 or ESX-1SD (File › New Library…, Cmd/Ctrl+N).
- List of the samples present, search by name or slot, and mono/stereo/unassigned filters. Each filter entry shows the number of results in parentheses, updated while searching.
- Waveform of the real audio, with both channels for stereo samples.
- Draggable Start/End markers above the waveform, with playback of the chosen range; export of the full sample as 16-bit PCM WAV at the sample rate stored in the file.
- Stretch Step and Play Level editable from choice menus, saved in the ESX copy with Undo/Redo.
- Waveform zoom down to single frames, scrolling and marker adjustment with the arrow keys.
- Manual editor for mono slices: regions on the waveform, single-slice playback, bounds, split/merge and renumbering of pattern references, with Undo/Redo.
- Editor for the 256 patterns: search by name/slot, A–D filter, editable title and BPM, pattern parameters (length, beat, last step, swing, roll type, FX chain, arpeggiator scale and center note), per-part sample details and assignment, preview, link to the Samples tab, clipboard and management of patterns (copy, cut, paste, initialize, copy/move/swap with Song update) and parts (copy, cut, paste, swap, initialize).
- Editor for the 64 Songs: name, tempo, Tempo Lock, Mute Hold, next Song and position chain (pattern and transpose), with insertion, deletion and moving of positions that keep recorded events.
- Instrument global settings: Memory Protect, arpeggiator, Audio In mode, clock and MIDI messages, pitch bend, channels, part MIDI notes, control change map and Pattern Set.
- Audio memory meter, which accounts for the double cost of stereo samples.
- Renaming of existing samples, with names of 1 to 8 printable ASCII characters, without accents and not made only of spaces.
- Undo/redo of changes; unsaved state shown in the title.
- ESX saving to a copy, with read-back verification and atomic replacement of the destination. The loaded file, including copies linked to it through hard links or symlinks, is protected from being overwritten.
- Choice between saving, discarding or cancelling before closing or opening another library with pending changes.
- Import of 16-bit PCM WAV files, mono or stereo, from 8000 to 96000 Hz, into a free slot of the matching bank. The original sample rate and PCM values are kept, without resampling.
- Choice of name and slot before importing, with required/available memory and the number of assignments of the target. By default a free slot without assignments is preferred.
- Undo/redo also for imports, replacements, deletions, copies and moves, together with renames; the memory meter and the pending-changes indicator are updated.
- Replacement of the audio in the same slot: mono with mono, stereo with stereo. Name, level and pattern assignments are kept.
- Comparison of the two waveforms and playback of the current sample and of the new WAV before applying the replacement; list of the patterns involved and memory before/after.

- Single and multiple deletion with a preview of the slots, the audio freed, the space in the file and the patterns involved. Explicit confirmation for assigned samples; a single Undo restores the whole selection.

- Copying and moving one or more samples to free slots of the same bank, keeping audio, name, loop, stretch, slices, level and reserved data. With several samples you choose the first free slot and the others take the next free slots, in the order of the source slots; the selection must be all mono or all stereo. Moving updates every pattern assignment; an empty destination that is already assigned requires explicit confirmation. A single Undo restores the whole operation.
- Swapping two occupied samples of the same bank (“Swap Sample With…”): audio, name and parameters swap slots and the pattern assignments follow the sounds, so every pattern keeps sounding as before.
- Sample clipboard: Copy and Cut keep the complete audio and header; Paste inserts them into the first free, unassigned slots of the bank, starting from the selected sample. The clipboard stays available when opening another library, so samples can be moved between ESX files. Cut asks for the same deletion confirmation as the Delete command.

To open and save a library use the File menu or Cmd/Ctrl+O and Cmd/Ctrl+S. You can also drop the ESX file on the window.

“Import WAV…”, “Export WAV…” and “Delete Samples…” are in the Edit menu. Import: Cmd/Ctrl+I. Export of the selected sample: Cmd/Ctrl+Shift+E. Export and deletion are enabled when the selection is compatible with the operation.

Clicking the waveform of the selected sample plays it from the Start marker up to and including the End marker; if the mono loop is on, once End is reached playback restarts from Loop start and repeats that range until stopped. With the loop Off, or for stereo samples, playback ends at End. A second click stops playback and resets the counter; the next one starts again from the Start marker. While repeating, the cursor returns to the loop marker and the counter shows Loop.

Drag the Start and End labels above the waveform to move the markers: the numbers show positions in audio frames. The two rows stay separate even when the markers are close; hatching highlights the excluded audio. Markers cannot cross each other or go past the limits of the audio. Dragging stops playback; on release a single change is recorded, which Cmd/Ctrl+Z undoes. Esc during a drag cancels it. The counter below the waveform shows the length of the chosen range, while the list and the memory meter still account for the full audio.

Loop start is a third, purple marker, on its own row above the waveform, instead of a field in the properties. For mono samples it is dragged between Start and End; at the End position it shows Off and turns the loop off, and dragging it left turns it on. For stereo samples it shows a grey dash and cannot be edited: the ESX format has no stereo loop field. Dragging the loop is also a single undoable action, saved with Save ESX Copy. Moving the markers or changing sample stops playback.

The inspector waveform supports zoom and scrolling: Cmd/Ctrl+wheel zooms around the pointer; the wheel without modifiers, the horizontal scroll bar or a drag on the body of the waveform scroll the view. A drag does not start or stop playback; a click still does. The −/+ buttons and the −/+ keys zoom in or out around the selected marker, if visible, or around the center of the view. “All”, Home or 0 show the whole sample again. Page Up/Down scroll the view; Esc cancels a drag. Zooming in far enough shows individual PCM values as dots and lines, without reusing the peaks of the overview.

With the focus on the waveform, click a marker’s label or use up/down to select it: the white border shows the active one. Left/right move it by one frame; Shift+left/right by ten, always within the limits and without crossing the other markers. The stereo loop is skipped. Labels of markers out of view stay at the edges with an arrow: clicking them brings the view to the marker without changing it. The times at the edges show the visible range; below the waveform are the length in frames and the duration of the Start/End selection. Space starts or stops playback when the focus is on the waveform.

Zoom does not change PCM, markers, memory, history or the played range: even out of view, playback still honours Start/End, loop and Play Level. Zoom is kept after a marker change and after Undo/Redo on the same sample; changing sample shows the whole sample again. The previews in the replace dialog stay full views without navigation controls.

Markers are saved with Save ESX Copy and do not trim the PCM. An active mono loop outside the new range is moved to the nearest limit; a loop that is off stays off. The other loop/stretch/slice data are kept. Replacing with different audio resets the markers; copying and moving keep the selected range. Playback in the inspector applies Start/End, loop and Play Level, without simulating pattern effects, stretch or slices. The previews in the replace dialog compare the full WAVs without loop, applying the current sample’s Play Level to both.

In the properties, Stretch Step offers Off or 1–128 sixteenths; Play Level offers 0 dB and +12 dB, as in the [Korg ESX-1 manual](https://cdn.korg.com/us/support/download/files/9115fd92cd0b3ba561c37b07703f94a9.pdf). Each choice is an undoable change and is kept with Save ESX Copy, without changing PCM or memory used. Copying and moving keep the parameters; replacing with a different WAV resets Stretch Step to Off and keeps Play Level. For Stretch Step, raw values from 128 to 254 are negative as signed bytes, like Off (255), and are shown as “Off (original value N)”: the factory library uses 128 on some phrase loops (OrgGliss, FR0, FR1, FR8, FR10) and the Stretch parts do not accept them, as with Off. The byte stays unchanged until a new value is chosen. This reading has not yet been verified on the instrument. Other unrecognized Play Level values are shown as “Existing value (N)” and kept the same way. The controls are disabled without a single selection. Sample playback applies Play Level but not stretch.

Playback reserves 12 dB of headroom at 0 dB, following the behaviour described in the [Korg manual, page 20](https://cdn.korg.com/us/support/download/files/9115fd92cd0b3ba561c37b07703f94a9.pdf#page=20): at 0 dB the preview PCM is attenuated by 12 dB, at +12 dB it keeps the original WAV level. The switch therefore adds 12 dB relative without introducing clipping. The processing only affects the temporary playback audio: ESX PCM, WAV export, markers, duration and memory stay unchanged. Unknown Play Level values use the 0 dB headroom in the preview and stay untouched in the file. Changing Play Level stops playback; the next click on the waveform applies the new level, also to the loop.

Right-clicking the list opens the context menu with Export WAV, Replace WAV, Delete Samples, Rename Sample, Copy Sample, Move Sample, Swap Sample With, Edit Slices, Cut, Copy, Paste and Select All. A right-click on an already selected row keeps the multiple selection; on another row it selects that sample. Export, replace, rename and swap require a single sample; delete, copy, move and the clipboard also work on several samples. Select All only includes the results of the current filter. With the focus on the list, Cmd/Ctrl+X, C and V use the sample clipboard. Replace WAV is also in the File menu; the other actions are also in the Edit menu.

For slices, select a mono sample and choose **Edit → Edit Slices…**, also available by right-clicking the sample. The window shows all numbered regions and the list with start, end (inclusive), length and estimated step of the Slice part. A click on the waveform selects the region and places the split point; zoom and scrolling work as in the inspector. Drag Start/End or edit the number fields and choose Apply bounds. The arrow keys move the marker by one frame, with Shift by ten. Regions must stay ordered, inside the audio and without overlaps; existing empty gaps are allowed.

**Play**, Space with the focus on the waveform or a double-click in the list play only the selected slice, once, with the sample’s Play Level; **Stop** stops playback. **Split** splits the region at the given frame, without duplicating or losing frames. **Merge next** also includes any empty gap between the two regions. The limit is 128 slices. Before the numbering changes, a list shows the Drum/Keyboard parts affected and their numbers before/after; confirming applies the table and the references in the same Undo step. All and references that already pointed to missing slices stay identical. Parts pointing to the split slice follow the left half; those pointing to the absorbed slice follow the merged region. The Slice part keeps its own steps.

**Create first slice** creates a region between the markers of the mono sample, imported ones included; it is then split manually. **Length in steps** sets the length used to map the Slice part (1–128). Automatic transient detection is not implemented yet. Changes are immediate; Close keeps the work in memory and **Save ESX Copy** writes it from the main window. Undo/Redo in the slice window works on the changes of the current opening; after closing, everything stays in the shared history. The editor scrolls vertically in small windows.

PCM, audio memory and the other parameters do not change. Splitting, merging, changing bounds and creating a slice recalculate the tail loop point and amplitude coefficient for the affected regions. Your chosen bounds stay exact; untouched regions and unused records keep their bytes. Applying unchanged bounds does not normalize existing metadata. The calculation is derived from the [tail metadata study](slice-fields.md#ricalcolo-nelleditor-con-confini-fissi) and adapted to fixed manual bounds; it does not reproduce the firmware’s full automatic slice generation. Sample preview still plays each slice once. Compatibility of the saved metadata with a physical ESX-1 remains to be verified.

Renaming, copying, moving and replacing samples are in the menus. Renaming is also available directly in the title and with F2.

The bottom bar shows the memory meter on the left and the version on the right. Sample counts are in the filter entries next to the search field. The memory meter shows a bar and the used/available duration in mono-equivalent seconds; when space is short, the label and text are abbreviated. The library name and the pending-changes indicator stay in the window title. Hovering over the bar shows the full texts and the message of the last operation.

In the Pattern inspector, below BPM, each pattern parameter has a choice menu with the values from the [Korg ESX-1 manual](https://cdn.korg.com/us/support/download/files/35a1395f04992adb70f7e12361a3a0e7.pdf): Length 1–8 bars, Beat 16/32/8Tri/16Tri, Last Step 1–16, Swing 50–75%, Roll Type 2/3/4, FX Chain (None, 1→2, 2→3, 1→2→3), 31 arpeggiator scales and Center Note (C4 = 60). Each choice changes only the bits of its own field, is undoable and is saved with Save ESX Copy. When Length or Last Step is reduced, the data of the following steps stay in the file, masked as on the ESX-1, and become active again when the value is restored. As on the instrument, switching Beat between straight and triplet values resets Last Step to 16 or 12, in the same Undo step. Raw out-of-range values are shown as “Existing value (N)” and stay unchanged.

Below the pattern list, the “Sequencer” section gathers everything about the parts, one row per part: Drum 1–7B, Keyboard 1–2, Stretch 1–2, Slice, Audio In and Accent. Each row has, from the left:

- the part name, with ⚠ when the assignment needs attention;
- the sample menu, ▶ to play it and ↗ to open it in the Samples tab (not for Audio In and Accent);
- the four state boxes saved in the pattern: M (muted on load), Sw (the part follows swing), Acc (the part responds to Accent) and Out (L/R or individual outputs 3/4); the Accent row has none;
- the 16 steps of the bar chosen in the “Bar” row 1–8.

Each state box changes a single bit of header bytes 16–23, in the order of TABLE22 of the [official Korg MIDI Implementation](https://github.com/juvation/esx/blob/master/doc/ESX1midiimp.txt). If the pattern was saved in Solo mode (bit 15 of the mute mask), the column becomes “Solo”, shows the soloed parts and cannot be edited; a note above the sequencer lists the soloed parts.

For steps: a click turns a step on or off; dragging along a row repeats the same value, and the whole gesture is a single Undo step. From the keyboard: arrows to move, Space or Return to toggle the step, Page Up/Down to change bar. Right-clicking a row clears the bar or the whole part, or repeats the current bar across all bars of the pattern (with notes and gates for Keyboard and Audio In). Bars beyond Length and steps beyond Last Step are dimmed and cannot be edited, as on the ESX-1, but stay in the file. Accented steps are orange (strong hit). Format as in TABLE23 of the Korg MIDI Implementation: 128 steps in 8 bars of 16, byte 0 bit 0 = step 1.

Keyboard rows show the note name in every active step (if the cell is wide enough); Keyboard and Audio In show under every active step a bar as long as the gate, which continues over the following steps and also from the previous bar. On these rows the first click on an active step selects it and the second turns it off; a step that is off keeps its note, as on the ESX-1 (note byte with the high bit set), and turning it back on restores the same note. Next to the “Sequencer” title, “Note” and “Gate” edit the selected step: choosing a note turns the step on; the gate goes from 0.25 to 128 steps (1.00 = one step; if it reaches the next note the ESX-1 plays legato), with the scale in increments of 0.25, 0.5 and 1 from table *T7-1. Audio In only has the gate, the other rows have neither. From the keyboard, on the selected step: Alt+↑/↓ one semitone, Alt+Shift+↑/↓ one octave, Alt+←/→ the gate (with Shift in larger increments). Right-clicking a Keyboard row transposes the bar or the whole part by a semitone or an octave, including the notes kept in steps that are off; the entry is disabled if a note would leave C-1–G9. Each change is a single Undo step. Format as in TABLE7 (notes at bytes 18–145, gates at bytes 146–273 of the Keyboard part) and TABLE9 (Audio In gates at bytes 28–155).

In the inspector, below the pattern parameters, the “Effects” section shows the pattern’s three effects FX1–FX3: type (Reverb, BPM Sync Delay, Short Delay, Mod Delay, Grain Shifter, Cho/Flg, Phaser, Ring Mod, Talking Mod, Pitch Shifter, Compressor, Distortion, Decimator, EQ, LPF, HPF), the two Edit controls with the names they have on the ESX-1 for that type (for example Time and Level for Reverb, Low Gain and High Gain for EQ) and the motion sequence switch. EQ gains and the Talking Mod Offset are shown from −63 to +63. For BPM Sync Delay and Mod Delay the time is shown as a step division (1/64–1/1): the Korg table lists the 14 divisions without thresholds, which are derived by splitting 0–127 into equal parts as in the other Korg tables, and are not verified on the instrument. Format as in tables TABLE11 (pattern bytes 1148–1159) and TABLE24 of the Korg MIDI Implementation. Parts choose their effect with “FX Send” and “FX Select”; “FX Chain” links the effects together.

Below the effects, the “Part” section shows the sound parameters of the row selected in the sequencer (Audio In and Accent too, selected by clicking their name or steps), grouped as on the ESX-1:

- Sound: level, pan, pitch (Drum, Stretch, Slice) or glide (Keyboard), start point, reverse, roll;
- Filter: type (LPF, HPF, BPF, BPF+), cutoff, resonance, EG int;
- Envelope: Amp EG (Gate or EG) and EG time;
- Modulation: type, destination, speed, depth, BPM sync;
- Effect: send and chosen effect (FX1–FX3);
- Motion sequence: Off, Smooth or TrigHold (Accent: Off or TrigHold).

Each part shows only the parameters it has: Audio In has no pitch, start point or reverse, and modulates only Cutoff, Amp or Pan; Accent has only level and motion. Pitch, EG int and depth are shown from −63 to +63, pan from L64 to R63 with C in the middle. Dragging a slider is a single Undo step; menus and checkboxes write immediately. Only the parameter’s bits are written: reserved bits, which are often non-zero in the factory data, stay unchanged. Format as in tables TABLE6–TABLE10 of the Korg MIDI Implementation.

For Drum and Keyboard, the “Slice” entry at the top of the “Sound” group chooses what plays from the assigned Slice sample: “All” plays the whole sample as a single hit, 1–N a single slice, numbered from 1 like the step keys in the ESX-1 manual. The menu lists only the slices present in the sample; without an assigned Slice sample the entry shows the stored value but cannot be edited, as on the instrument. “All” sets only the high bit of the byte and keeps the other bits. A sample’s slice count is byte 37 of its header, which in the 200 factory samples always matches the slices used in the slice table.

Below the Accent row, the “Motion sequence” lane shows the recorded values of one parameter for the 16 steps of the bar, aligned with the steps. The menu on the left lists the pattern’s recordings (up to 24, for example “Drum 2 · Level” or “FX2 · Edit 1”); selecting a part switches to its first recording. Dragging in the lane draws values (Alt+drag erases them: the step is left without a value and keeps the last value in the file, as on the ESX-1); from the keyboard, ↓ from the Accent row enters the lane, Alt+↑/↓ change the value (by 8 with Shift), Delete erases it. Right-clicking clears the values of the bar or of the whole recording, or repeats the bar across all bars. Each gesture is a single Undo step. Values use the 0–127 scale of MIDI controls and the tooltip shows them as the ESX-1 does (for example LPF/HPF for the filter type, L/C/R for pan, the Edit names of the chosen effect). If the part’s or the effect’s Motion is off, the lane says so: the ESX-1 does not play the recording. The “+” button next to the menu adds a recording: the menu offers the parameters of the selected part first, then the other parts and the effect Edits with the names of the chosen type; parameters already recorded are disabled. The new recording starts without values, is inserted in parameter order as the ESX-1 does and, if the part’s or effect’s Motion was off, turns it on in the same Undo step (Smooth for parts, TrigHold for Accent). The “−” button deletes the recording shown and compacts the following ones; the part’s Motion stays as it was. A pattern holds at most 24 recordings. Format as in tables TABLE12 and TABLE25 of the Korg MIDI Implementation (pattern bytes 1160–4279).

The sequencer uses compact controls to show all 16 rows in a normal window; the divider between the pattern list and the sequencer can be dragged and the sequencer keeps the chosen height: when the window grows again, the space goes to the sequencer first. In small windows the sequencer scrolls vertically and horizontally.

On macOS the title shows the file’s name and native icon: the arrow next to the title opens the AppKit panel with name, Finder tags and location, as in TextEdit. Cmd+click on the title opens the path menu. “File → Rename Library…” and “File → Move Library…” give access to the corresponding operations. The name must keep the .esx extension; moving never replaces an existing destination.

Name and location act on the file associated with the window; tags are Finder metadata of the same file. These operations keep the ESX data and the history: sample changes stay in memory until “Save ESX Copy”. AppKit may save its own metadata by writing back to the file the same bytes already on disk, without serializing the sample changes. Pending metadata are completed before closing, changing library or saving a copy. After “Save ESX Copy” the panel represents the saved copy. On Windows and Linux the title stays “ESX Library Editor — name.esx” with an asterisk for pending changes.

To rename: edit the sample title directly, above the waveform. The slot stays separate and cannot be edited. Return or a focus change confirms, Esc discards unconfirmed text. The name accepts 1 to 8 printable ASCII characters, not only spaces; an invalid name restores the previous one with a message. “Rename Sample…”, a double-click on the row and F2 activate the same editable title. Renaming supports Undo/Redo; the save commands also confirm text still being edited. “Save ESX Copy…” (Cmd/Ctrl+S) opens the destination dialog; an earlier copy can be replaced only after confirming in the dialog. Saving keeps the undo/redo history.

To import: open an ESX library, choose “Edit → Import WAV…” (Cmd/Ctrl+I), then choose the WAV, the name and a free slot. Mono slots are numbered 000–255; stereo slots 000S–127S. Pattern references are not rewritten: if a pattern was already assigned to an empty slot, it will use the sample just imported into that slot.

To replace: select a sample and choose “Replace WAV…” from the right-click menu or the File menu (Cmd/Ctrl+Shift+I), then choose a WAV of the same mono/stereo type. The dialog compares the two audio files and lets you play them, stop playback, cancel or apply. The available memory accounts for the space recovered from the old audio: no free slot is needed. Start and end are reset to the whole WAV, loop/stretch/slices are turned off and the related slice data cleared. Name and level stay unchanged. If sample rate, channels and PCM are identical nothing changes, including the old markers. A replacement can be undone and redone even after saving; the original file stays protected.

To delete: select one or more rows (Cmd/Ctrl+click or Shift+click) and choose “Edit → Delete Samples…”. With the focus on the list, “Edit → Select All” (Cmd/Ctrl+A) only includes the results of the current filter. The preview shows the samples and patterns involved; for assigned slots you must tick the confirmation before deleting. Pattern references stay unchanged and point to the empty slots. The other samples are not renumbered. Save ESX Copy keeps the history, but closing or reopening the library clears it. The freed slots are immediately available for importing new WAVs.

To copy or move: select a single sample and choose “Copy Sample…” (Cmd/Ctrl+Shift+C) or “Move Sample…” (Cmd/Ctrl+Shift+M) from the Edit menu or the right-click menu. The destination belongs to the same mono/stereo bank and is free. The preview shows memory before/after, updated assignments and lists of patterns. Copying keeps the original’s references; moving rewrites every reference to the source so it points to the new slot, then frees the source. If some patterns already pointed to the empty destination, a confirmation is required because they will use the new sound. Copying needs extra memory, including headers and padding; moving keeps the memory used. A single Undo restores sample and assignments.

The number in the Pattern column counts the sample’s assignments in the 256 slots, Init patterns included. It does not count how many patterns actually play it: steps, mutes and effects are not simulated yet.

## Pattern

The list on the left offers search by name or slot and a bank filter A–D. Select a pattern to open the inspector on the right: the title is editable (1–8 printable ASCII characters) and the tempo accepts 20.0–300.0 BPM with one decimal place, written with a point or a comma. Return or a focus change confirms, Esc discards unconfirmed text. The document and the window title flag changes in memory; Save ESX Copy keeps them in a new file, and the original is protected from being overwritten. Saving, changing tab and closing also confirm fields still being edited first.

The sample menu of each sequencer row assigns an existing, compatible sample or Off. The ⚠ symbol next to the name appears only when the assignment needs attention (missing or incompatible sample, unrecognized reference, part silenced by the stereo pair, stereo used as L only): its tooltip explains why, and the menu’s tooltip gives the full details. A click on the row, its state boxes or its steps selects it as the target for part clipboard, swap and initialize; the up/down arrows move the selection and right-click opens the part menu. Missing or unknown references already in the file are shown and kept until changed. Stretch offers samples with Stretch Step on, Slice offers mono samples with slice data; Audio In and Accent have no sample assignment.

As documented in the [Korg manual, page 46](https://cdn.korg.com/us/support/download/files/9115fd92cd0b3ba561c37b07703f94a9.pdf#page=46), a stereo sample on Drum 1/3 or Stretch 1 silences the paired part 2/4 or Stretch 2: the inspector flags it and keeps its assignment. Other parts that receive a stereo sample use only the left channel on the instrument, which the part’s warning reports.

▶ plays the assigned sample with Start/End, loop and Play Level and turns into ■ while playing; a second click stops it, while ▶ on another row switches to that sample. When a single playback ends the button resets and the temporary audio is deleted. Changing pattern or tab, or changing an assignment, stops playback. The preview does not apply the part’s pitch, envelopes, filters, effects or stretch and does not play the full pattern. ↗ (“Show in Samples”) opens the slot in the Samples tab, clearing any filter that would hide it.

Name, BPM and assignments go into the same history as sample operations. Undo/Redo update both tabs and the assignment counts; saving keeps the session history. Moving a sample also remaps assignments that were just changed. Targeted metadata changes write only the bytes of the chosen field; PCM, steps, effects, motion sequences, Songs and reserved data stay intact.

**Clipboard and management of patterns and parts** are also available through the `Pattern` menu, the context-aware `Edit` commands (`Cut`/`Copy`/`Paste` act on the focused widget, without interfering with text fields) and the right-click context menus on the pattern list and the parts table:
- **Patterns**: copy/cut/paste of the whole 4280-byte block (parts, sequences, effects, motion sequences, title, BPM, length), reset to Init, and dialogs for **Copy Pattern To…**, **Move Pattern To…** and **Swap Pattern With…** with a preview and optional update of the references in active Songs.
- **Parts**: copy/cut/paste between parts of the same family (Drum, Keyboard, Stretch, Slice, also across patterns), swap between compatible parts in the same pattern and initialization of a single part.

Full pattern playback is not included in 0.1.0: the only playback available in the Pattern tab is the sample assigned to a part (▶).

### Song

The Song tab lists the 64 Songs with slot, name, tempo, number of positions and recorded events. On the right you edit the selected Song and its positions:

- **Name** (up to 8 characters; empty for an unnamed Song) and **BPM** (20.0–300.0): Return or a focus change confirms, Esc cancels.
- **Tempo Lock** (the Song plays at its own tempo instead of the patterns’ tempo), **Mute Hold** (the mute state carries over from one pattern to the next) and **Next song** (Off or one of the 64 Songs).
- **Positions**: the list shows, for each position, the pattern, the transpose of the Keyboard parts (−24…+24 semitones) and the recorded events. The menus below the list change the pattern and transpose of the selected position. **Insert** adds a copy of the selected position after it, without events; **Delete** (or the Delete key) removes it together with its events, asking for confirmation if it has any; **↑**/**↓** (or Alt+↑/↓) move it with its events. A Song has 1 to 256 positions.

Events recorded on the ESX-1 (mutes, parameters, notes, tempo) cannot be edited, but they follow their positions: inserting, deleting or moving a position renumbers the following events and compacts those of the following Songs, as the instrument writes them. If the event area of the file does not have the expected shape (more than 20000 events or events on positions that do not exist), the positions of Songs with events stay editable but cannot be inserted, deleted or moved. Each change is an Undo step in the shared history. Song playback is not included in 0.1.0. Format as in tables TABLE15–TABLE21 of the Korg MIDI Implementation (Songs at 0x130000, events at 0x138400).

### Global settings

The Global tab shows the Global mode settings stored in the file (TABLE13, 192 bytes at 0x20):

- **General**: Memory Protect, arpeggiator direction (Normal/Reverse), Audio In as L only (mono) or stereo.
- **MIDI**: internal, external or automatic clock; pitch bend from −12 to +12; channels of Keyboard 1, Keyboard 2 and of the Drum/Stretch/Slice/Audio In parts (1–16); receiving and sending notes, System Exclusive, control change and program change.
- **Part MIDI notes**: the note of each of the 13 non-Keyboard parts (TABLE27).
- **Control Change**: the CC number of the 33 controls (TABLE28), among the assignable 1–5, 7–31, 33–37, 39–95.
- **Pattern Set**: the patterns recalled by the 16 step keys in the 8 groups (128 positions). The group-by-group order is derived from the ESX-1 manual (16 keys, groups chosen with the Select keys) and is not verified on the instrument.

Each change is an Undo step and writes a single byte; the four MIDI message switches write only their own bit and reserved bytes stay unchanged. Out-of-range values already in the file are shown as “Existing value” and kept.

## Compact window

At startup the window is sized and positioned within the usable area of the display, accounting for the menu bar and the Dock. A check after it is shown keeps the whole frame on screen, with a safety margin; later manual moves stay free. On smaller screens the minimum size also adapts to the available space.

The main window can be shrunk down to 760 × 520 logical units. In short windows the decorative header is hidden and margins are reduced; with more space it comes back automatically. Search and filter stack vertically when the list is narrow. The sample details scroll separately, so properties, renaming and replacement remain reachable even with little height. The file name and long summaries are truncated with ellipses.

Scrollable panels (Global, the Samples and Pattern inspectors, the slice editor) move their contents as a single view, and trackpad/wheel deltas are coalesced, so scrolling stays smooth even in panels with many controls.

## New library

File › New Library… (Cmd/Ctrl+N) asks for the model, ESX-1 (SmartMedia) or ESX-1SD (SD card), and then the name of the new file. Unsaved changes in the open library must be saved or discarded first, as when opening another file. The library is written, read back for verification and opened. An existing file is never replaced: choose a new name. As with any open library, later changes are kept with Save ESX Copy to another file.

Contents of the empty library:
- no samples, with all 256 mono and 128 stereo slots free;
- 256 Init patterns at 120 BPM, as written by “Initialize Pattern”, with every part set to Off;
- 64 empty Songs;
- Pattern Set from A.01 to B.64 in order;
- global settings as in the Korg libraries examined: Memory Protect off (factory libraries have it on), Audio In Stereo, internal clock, all MIDI messages enabled, pitch bend +2, channels 1, 2 and 10;
- Drum notes and controller map at the default values of the Korg MIDI tables.

The two models have the same structure and differ only in the signatures in the headers (bytes 12–19 and 0x1B000C–0x1B0017). Every ESX-1 and ESX-1SD library examined carries its own model’s signature whatever its contents, so these are not checksums. The empty library matches an SD-format Blank file in the headers, global settings, Songs, sample header and end of the audio area. It differs where that file keeps leftover data: unused areas, empty sample slots, slice tables, Pattern Set; in addition its patterns have an empty name, four-on-the-floor kick on Drum 1 and sample 000. Loading on the ESX-1 has not yet been verified.

## Limitations of this version

The loaded file is opened read-only and kept intact. A single rename keeps every other original byte; import, replace, delete, copy and move rebuild the audio blocks in slot order and update addresses, counters and end of file. The PCM and padding of the other samples, the Songs and unknown sections stay unchanged. Moving changes in the patterns only the exact references to the source slot; all other parts and all other pattern bytes stay unchanged. Only ESX files with contiguous audio blocks and recognized headers are accepted; a different layout is rejected before the document is changed.

Import supports classic 16-bit PCM RIFF WAV. Float, 24/32-bit PCM, WAV extensible, compressed audio, more than two channels and sample rates outside 8–96 kHz are rejected with a message. WAV loop/slice metadata are not transferred: the full audio sample is imported. The capacity check also includes block headers and padding, in addition to PCM memory.

Exported WAVs contain the full audio, without pattern effects, start/end trimming, play level or loop/slice metadata. Sample playback, on the other hand, honours Start/End, loop and Play Level.

On macOS single playback uses AVAudioPlayer; looped playback uses AVAudioEngine/AVAudioPlayerNode with the intro and the repeated buffer queued before starting. The cursor follows the player’s time. Windows/Linux reuse wxSound with native repetition of the looped range and a timer for the first pass: that pass may have a gap depending on the audio backend. Audio output through this fallback has not been checked by ear.

0.1.0 is built with static wxWidgets 3.3.4 for macOS 14 or later (Apple Silicon), Windows 10/11 (x64 and ARM64) and Linux (x86_64 and arm64, glibc 2.34 or later with GTK 3): no Python or wxWidgets installation is needed. The Windows and Linux builds pass the engine suites, the independent verifiers and the native UI tests in virtual machines (Windows 11 ARM64, Debian 12 under Xvfb; the x64/x86_64 builds under emulation); only the macOS build has also been tried by hand.

Not included: pattern and Song playback (with effects, filters, motion, time-stretch and Valve Force), the Audio In part, automatic slice transient detection. Testing on a physical ESX-1 has not been done yet: always keep a copy of your original libraries.

## Building

Requires CMake 3.24+, a C++17 compiler and wxWidgets 3.2 or later with core and base. On Linux you also need the GTK development dependencies and an audio backend compatible with the wxWidgets build.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

To point to an already downloaded wxWidgets source tree, use `-DESX_WX_SOURCE=/path/to/wxWidgets`. To use a specific wx-config, pass `-DwxWidgets_CONFIG_EXECUTABLE=/path/to/wx-config`. To build only the engine and the tools, use `-DESX_BUILD_GUI=OFF`.

Release 0.1.0 is built with static wxWidgets 3.3.4. For a macOS build installed alongside other versions, set a different identifier with `-DESX_BUNDLE_ID=...`. Native UI tests are enabled with `-DESX_BUILD_GUI_TESTS=ON` and require a desktop session and a factory ESX library.

## Layout

- `src/sample_transfer.cpp`: copy and move with sample snapshots and remapping of pattern references.
- `src/esx.*`: UI-independent reading engine, original data kept unchanged, PCM access and WAV conversion.
- `src/file_save.cpp`: writes to a temporary file in the destination folder, syncs, reads back and completes the save atomically. Errors leave the document modified and the previous destination intact.
- `src/wav.*`: WAV reading with checks on RIFF, chunks, format, sample rate, byte rate, alignment and sizes.
- `src/app.cpp`: wxWidgets main window, menus, Samples tab and system playback.
- `src/pattern_panel.hpp`, `src/step_grid.hpp`, `src/step_block.cpp`, `src/pattern_transfer.cpp`: Pattern editor, sequencer, step blocks and transfers.
- `src/song_panel.hpp`: Song editor. `src/global_panel.hpp`: global settings.
- `src/scroll_panel.hpp`: scrolled container with a single content view and coalesced wheel scrolling.
- `src/slice_panel.hpp`, `src/sample_slices.cpp`: slice editor.
- `src/audio_macos.mm`, `src/audio_wx.cpp`: sample playback (AVFoundation on macOS, wxSound elsewhere).
- `src/inspect.cpp`: command-line tool for inspection, export and edits on a copy, deletion included.
- `tests/core_tests.cpp`: synthetic mono/stereo fixture, references, PCM conversion and invalid input cases.
- `tests/slice_tests.cpp`: slice engine, preserved bytes, references, history and mixed operations; it also accepts the path of the factory fixture to check all its slice samples.
- `tests/slice_panel_tests.cpp`: optional native test of the slice editor (factory fixture and path of a new ESX copy).
- `tests/check_slices.py`: independent binary comparison of the copy produced by the native test, with `--fixture`, `--edited` and `--report`.
- `tests/check_real_file.py`: independent check of metadata and WAV exports on a real file supplied locally.
- `tests/check_edits.py`: byte-by-byte comparison of save and rename on a real file, PCM verification and protection of the originals.
- `tests/import_tests.cpp`: WAV, import, replace, mono/stereo and multiple deletion, capacity, references, mixed history and unsupported ESX layouts.
- `tests/check_imports.py`: import on a real file and independent verification of every pre-existing sample, channels, padding, non-audio sections, counters and end markers.

```sh
build/esx-inspect file.esx
build/esx-inspect file.esx --wav 000 sample.wav
build/esx-inspect file.esx --save-copy copy.esx
build/esx-inspect file.esx --rename 000 TEST-BD1 test-rename.esx
build/esx-inspect file.esx --import input.wav 000S Sample imported-copy.esx
build/esx-inspect file.esx --import input.wav auto Sample imported-copy.esx
python3 tests/check_real_file.py --inspect build/esx-inspect --fixture file.esx
python3 tests/check_edits.py --inspect build/esx-inspect --fixture file.esx
python3 tests/check_imports.py --inspect build/esx-inspect --fixture file.esx
```

The app accepts an ESX path as its initial argument. The parser opens files without requiring other extensions or write access.

## Step block selection and clipboard

In the Pattern sequencer, **Shift+drag** selects a rectangle of steps across several rows. **Shift+click** extends the selection from the cursor; **Shift+arrows** also extend it across bars, skipping masked steps. Shift+Page Up/Down extends to the previous/next bar. Selected cells have a purple border and the bars involved are underlined. The “Block” counter shows rows and steps.

With the focus on the grid, **Cmd/Ctrl+C**, **X** and **V** copy, cut and paste the block; the commands are also in the Edit menu and the context menu. **Cmd/Ctrl+A** selects all active steps, **Delete/Backspace** clears the selected triggers, **Esc** deselects. The context menu can also select the bar of every part. Without an explicit selection, the block is the single cell at the cursor.

To choose the destination without changing a step, use **Alt+click** or the arrows. The first normal click after a selection also only places the cursor. Paste starts at the top-left corner of the selection, or at the cursor, and selects the result. This clipboard is internal to the app, separate from the part/pattern/sample clipboards, and stays available when changing pattern or library.

The block holds state, note and gate, including the notes and gates kept by steps that are off. Rows with triggers only (Drum, Stretch, Slice, Accent) are compatible with each other; Keyboard requires Keyboard and Audio In requires Audio In. The whole paste is rejected if a row is not compatible or the block does not fit: no truncation and no automatic increase of Length. Steps masked by Last Step are skipped both when copying and when pasting and stay unchanged. Each Cut, Clear or Paste is a single Undo step; Cut/Clear turn the triggers off while keeping notes and gates. Sample assignments, part parameters and motion sequences stay those of the destination.

## References

The format was studied through the code of the original [Open Electribe Editor v1.2.0](https://github.com/skratchdot/open-electribe-editor/tree/v1.2.0) project by skratchdot, which carries EPL 1.0 headers. This implementation uses a new C++ engine and a new UI. wxWidgets is distributed under the wxWindows Library Licence; the related notices are bundled with the build.

## License

ESX Library Editor is released under the [MIT License](../LICENSE). The bundled wxWidgets library and its third-party components keep their own licences, included in the app under `Contents/Resources/Licenses`.
