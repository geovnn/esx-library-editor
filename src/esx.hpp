#pragma once
#include <array>
#include <bitset>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include "wav.hpp"
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace esx {
constexpr std::size_t audioBase = 0x250000;
constexpr std::size_t maxAudioBytes = 0x1800000;
struct Sample {
    int number = 0; // 0..255 mono, 256..383 stereo
    std::string name;
    std::uint32_t frames = 0, rate = 44100, start = 0, end = 0;
    std::optional<std::uint32_t> loop;
    std::array<std::size_t, 2> pcmOffset{};
    int channels = 1, stretch = 255, level = 0;
    bool slice = false;
    int slices = 0; // Mono header byte 37: slices used in the slice table.
    // Tuning in cents (mono header bytes 32-33, stereo 36-37: bit 15 sign,
    // bits 8-14 semitones, bits 0-7 cents). Measured on an ESX-1: notes are
    // read at 44100 Hz x 2^(tune/1200) at the original pitch, so a sample
    // whose tuning matches its rate (to the cent) plays at exactly that
    // rate. Factory synth and instrument samples are tuned so their loops
    // sound in tune.
    int tune = 0;
    double playbackRate() const;
    std::vector<int> patterns;
    double seconds() const { return double(frames) / rate; }
    double rangeSeconds() const { return start<=end && end<frames?double(end-start+1)/rate:0; }
    std::optional<std::uint32_t> previewLoopStart() const {
        if(channels==1 && loop && start<=*loop && *loop<end && end<frames) return *loop-start;
        return {};
    }
    double previewElapsed(double elapsed) const;
    std::string slot() const;
};
// One entry of the mono slice table (0x1b4200, 2048 bytes per sample, 16
// bytes per slice). Inferred from the factory data, not from Korg: bytes 0-3
// start frame, 8-11 frames to play; bytes 4-7 and 12-15 are not understood.
// In all 638 factory slices start+length stays below the next slice start.
// step: the step of the slice sample (0..slice steps-1) the slice sounds on in
// the Slice part, nearest to its start (-1 without slice steps). Also
// inferred: with it, 89.6% of the factory Slice part steps land on a slice.
// The tuning stored for a sample of `rate` Hz by the importer: it plays at
// its own rate.
int tuneForRate(std::uint32_t rate);
struct SampleSlice { std::uint32_t start = 0, length = 0; int step = -1; };
struct Pattern {
    int number = 0, bars = 1;
    // Raw header values (byte offsets within the 4280-byte pattern):
    // 10 swing (0..25 = 50..75%), 11 length/beat/roll, 12 FX chain,
    // 13 last step (0..15 = 1..16), 14 arpeggiator scale (bits 0-4),
    // 15 arpeggiator center note. Out-of-range values are kept as read.
    int swing = 0, beat = 0, rollType = 0, fxChain = 0, lastStep = 16, arpScale = 0, arpCenter = 60;
    // Bytes 16..23, big-endian part status masks (Korg MIDI Implementation
    // TABLE22): bits 0-13 follow the 14 sample parts, bit 14 is Audio In.
    // [0] mute/solo (bit 15 = 1: Solo mode, bits inverted), [1] swing on,
    // [2] output bus (1 = L/R, 0 = 3/4), [3] accent on.
    std::array<std::uint16_t, 4> partStatus{};
    std::string name;
    double tempo = 120;
    std::vector<int> samples;
    std::array<std::uint16_t, 14> assignments{};
    std::string slot() const;
};
std::string patternPartName(int part);
enum class PartFamily { Drum, Keyboard, Stretch, Slice };
PartFamily patternPartFamily(int part);
std::size_t patternPartOffset(int part);
std::size_t patternPartSize(int part);
bool patternSampleCompatible(int part,const Sample& sample);
// Paired parts retain their assignments when their partner uses stereo.
int patternStereoMaster(const Pattern& pattern,int part);
struct PatternData {
    std::array<std::uint8_t, 4280> bytes{};
    bool operator==(const PatternData& other) const { return bytes == other.bytes; }
    bool operator!=(const PatternData& other) const { return bytes != other.bytes; }
};
struct PartData {
    PartFamily family = PartFamily::Drum;
    std::vector<std::uint8_t> bytes;
    bool operator==(const PartData& other) const { return family == other.family && bytes == other.bytes; }
    bool operator!=(const PartData& other) const { return !(*this == other); }
};
enum class PatternTransferMode { Copy, Move, Swap };
// Part index 0..13 as patternPartName, 14 = Audio In.
constexpr int patternStatusParts = 15;
std::string patternStatusPartName(int part);
enum class PatternPartFlag { Mute, Swing, OutputLR, Accent };
// Step sequencer rows: 0..13 as patternPartName, 14 = Audio In, 15 = Accent.
// Each row holds 128 steps as 8 pages of 16 (Korg MIDI Implementation
// TABLE23: byte 0 bit 0 = step 1). Pages past Length and steps past Last step
// are masked by the ESX-1 but kept in the file.
constexpr int patternStepRows = 16;
constexpr int patternStepCount = 128;
constexpr int patternStepsPerPage = 16;
using PatternSteps = std::bitset<patternStepCount>;
std::string patternStepRowName(int row);
// Keyboard rows (9, 10) store one note byte per step instead of a bitmap
// (TABLE7: MSB set = step off). Off steps keep their pitch in the low 7 bits,
// so switching a step off and on again restores the same note, as on the
// ESX-1. Keyboard rows and Audio In (14) also store one gate byte per step.
bool patternRowHasNotes(int row);
bool patternRowHasGates(int row);
// Gate byte (0..255) as a length in steps, *T7-1: 0.25 to 32 in quarter steps,
// then half steps to 64, then whole steps to 128. 1.0 = exactly one step.
double patternGateSteps(int gate);
std::string patternGateLabel(int gate); // "0,75", "1,00", "128,00"
std::string patternNoteName(int note);  // 0..127 = C-1..G9, e.g. 60 = "C4"
struct PatternStep { bool on = false; int note = -1; int gate = -1; };
// One change to one step; unset fields are kept. note needs a Keyboard row,
// gate a Keyboard or Audio In row.
struct PatternStepEdit {
    int step = 0;
    std::optional<bool> on = {};
    std::optional<int> note = {};
    std::optional<int> gate = {};
};
// A rectangular selection uses inclusive storage indices (0..127). Columns
// beyond Last step are skipped, so a block spans musical steps across bars.
struct StepBlockRegion {int firstRow=0,lastRow=0,firstStep=0,lastStep=0;};
enum class StepBlockRowKind { Triggers, Keyboard, AudioIn };
StepBlockRowKind stepBlockRowKind(int row);
struct StepBlock {
    struct Row {StepBlockRowKind kind=StepBlockRowKind::Triggers;std::vector<PatternStep> steps;};
    std::vector<Row> rows;
    int width() const {return rows.empty()?0:static_cast<int>(rows.front().steps.size());}
};
// Sound parameters of each sequencer row (TABLE6 Drum, TABLE7 Keyboard,
// TABLE8 Stretch/Slice, TABLE9 Audio In, TABLE10 Accent). Values are the raw
// stored values: 0..127 (Pitch, EG Intensity and Mod Depth centred on 64, Pan
// 64 = centre, Glide 0 = Off), FilterType 0..3 (LPF/HPF/BPF/BPF+), AmpEg 0..1
// (Gate/EG), ModType 0..4 (Saw/Square/Triangle/S&H/EG), ModDest 0..3
// (Pitch/Cutoff/Amp/Pan; Audio In 1..3), FxSelect 0..2 (FX1..FX3),
// MotionStatus 0..2 (Off/Smooth/TrigHold; Accent 0 or 2), flags 0..1.
// Only the parameter's own bits are written: reserved bits are kept.
enum class PartParameter {
    Pitch, Glide, StartPoint, Level, Pan, Reverse, Roll,
    FilterType, Cutoff, Resonance, EgIntensity, AmpEg, EgTime,
    ModType, ModDest, ModSpeed, ModDepth, BpmSync, FxSend, FxSelect, MotionStatus
};
constexpr int partParameterCount = 21;
bool patternPartHasParameter(int row, PartParameter parameter);
std::pair<int,int> patternPartParameterRange(int row, PartParameter parameter);
bool patternPartParameterValid(int row, PartParameter parameter, int value);
// Slice number of Drum and Keyboard parts (TABLE6/TABLE7 byte 2): -1 = All
// (MSB set: the whole slice sample plays as one shot), otherwise the slice
// 0..127, shown as 1..128 on the ESX-1.
bool patternPartHasSlice(int row);
// Pattern effects FX1..FX3 (TABLE11 at pattern bytes 1148, 1152, 1156): type
// 0..15 (TABLE24), Edit 1 and Edit 2 0..127, motion sequence switch 0..1.
constexpr int patternEffectCount = 3;
constexpr int patternEffectTypes = 16;
enum class EffectParameter { Type, Edit1, Edit2, Motion };
std::string patternEffectTypeName(int type);
// Name of Edit 1 or 2 for an effect type, as on the ESX-1 (TABLE24).
std::string patternEffectEditName(int type, int edit);
// Display of an Edit value: signed for EQ gains and the Talking Mod offset
// (64 = 0); for BPM-synchronised delay times the step division, assuming the
// 14 divisions of *T24-1 split 0..127 evenly as Korg's other value tables do.
std::string patternEffectEditText(int type, int edit, int value);
// Motion sequences (TABLE12 at pattern bytes 1160 + 130 * slot, 24 slots).
// Each used slot names the recorded parameter with an operation number
// (TABLE25: part * 0x20 + parameter for the parts, 0x1e0 Accent level,
// 0x1e4 + 4 * fx + 1 or 2 for effect edits; 0xffff = empty) and holds one
// value per step in the 0..127 scale of the MIDI controls (e.g. Filter Type
// 0..31 = LPF). A set MSB means no value on that step; its low bits are kept,
// as the ESX-1 does.
constexpr int patternMotionSlots = 24;
constexpr int patternMotionEmpty = 0xffff;
struct PatternMotion {
    int slot = 0;
    int operation = patternMotionEmpty;
    std::array<int, patternStepCount> values{}; // -1 = no value
};
// Sequencer row (0..15) of a recorded parameter, or -1 for effects.
int patternMotionRow(int operation);
// Effect 0..2 of a recorded effect edit, or -1.
int patternMotionEffect(int operation);
// Part parameter a part or Accent operation records (Accent: Level); none for
// effects or operations that cannot be recorded.
std::optional<PartParameter> patternMotionParameter(int operation);
// "Drum 2 · Level", "FX1 · Edit 1"; throws for operations that cannot be recorded.
std::string patternMotionName(int operation);
// A value as the ESX-1 shows it: signed, L/C/R, On/Off, filter or LFO names.
std::string patternMotionValueText(int operation, int value);
// All recordable operation numbers (TABLE25 "Motion Seq" column), ascending.
std::vector<int> patternMotionOperations();
// One change to one step of a motion sequence: value 0..127, or -1 to clear it.
struct PatternMotionEdit { int step = 0; int value = -1; };
enum class PatternParameter { Length, Beat, RollType, Swing, FxChain, LastStep, ArpScale, ArpCenterNote };
// Valid range of the user-facing value of each parameter.
std::pair<int,int> patternParameterRange(PatternParameter parameter);
struct SongReference {
    int song = 0;
    std::vector<int> positions;
    bool operator==(const SongReference& other) const { return song == other.song && positions == other.positions; }
};
struct PatternTransferPreview {
    int source = 0, destination = 0;
    PatternTransferMode mode = PatternTransferMode::Copy;
    bool sourceIsInit = false, destinationIsInit = false;
    std::vector<SongReference> sourceSongs, destinationSongs;
    std::size_t sourceSongPositions = 0, destinationSongPositions = 0;
};
// Songs (TABLE16: 64 x 528 bytes at 0x130000). Each position plays a
// pattern (0..255 = A.01..D.64) transposed by a note offset (-24..+24).
// Recorded song events (TABLE17-21, 8 bytes, at most 20000 for all songs)
// are packed at 0x138400 in song order, each naming its song position.
constexpr int songCount = 64;
constexpr int songMaxPositions = 256;
constexpr int songMaxEvents = 20000;
struct SongPosition {
    int pattern = 0, noteOffset = 0;
    bool operator==(const SongPosition& other) const { return pattern == other.pattern && noteOffset == other.noteOffset; }
    bool operator!=(const SongPosition& other) const { return !(*this == other); }
};
struct Song {
    int number = 0, length = 1, events = 0;
    std::string name;
    double tempo = 120;
    bool tempoLock = false, muteHold = false;
    int nextSong = 0; // 0 = Off, 1..64 = song 01..64
    std::vector<SongPosition> positions; // length entries
    std::string slot() const;
};
enum class SongParameter { TempoLock, MuteHold, NextSong };
// Global parameters (TABLE13: 192 bytes at 0x20). User-facing values:
// MemoryProtect 0/1, ArpControl 0/1 (Normal/Reverse), AudioInMode 0/1
// (L/Mono, Stereo), MidiClock 0..2 (Int/Ext/Auto), the four MIDI enable
// flags 0/1 (bits 0-3 of byte 5, other bits kept), PitchBendRange -12..+12
// (stored +12), MIDI channels 1..16 (stored 0..15).
enum class GlobalParameter {
    MemoryProtect, ArpControl, AudioInMode, MidiClock,
    NoteEnable, SysExEnable, ControlChangeEnable, ProgramChangeEnable,
    PitchBendRange, Keyboard1Channel, Keyboard2Channel, DrumChannel
};
constexpr int globalParameterCount = 12;
std::pair<int,int> globalParameterRange(GlobalParameter parameter);
// Drum note numbers (TABLE27): 13 parts, notes 0..127.
constexpr int globalDrumNotes = 13;
std::string globalDrumNotePart(int index); // "Drum 1" .. "Audio In"
// Control change assign map (TABLE28): 33 controls, CC 1-5, 7-31, 33-37, 39-95.
constexpr int globalControls = 33;
std::string globalControlName(int index);  // "Mod Speed" .. "FX Chain"
bool globalControlNumberValid(int cc);
// Pattern Set (TABLE13 bytes 64-191): 128 patterns (0..255), 8 groups of
// the 16 step keys.
constexpr int patternSetSlots = 128;
struct DeletionPreview {
    std::vector<int> numbers;
    std::vector<int> patterns; // Unique affected pattern slots, not part count.
    std::size_t audioBytes = 0, storageBytes = 0;
};
struct TransferPreview {
    int source = 0, destination = 0;
    bool move = false;
    std::size_t audioBytesBefore = 0, audioBytesAfter = 0, storageBytesAfter = 0;
    std::vector<int> sourcePatterns, destinationPatterns;
    std::size_t assignmentsToUpdate = 0;
};
// Self-contained snapshot of a sample as stored in an ESX file: header,
// mono slice table and complete audio blocks. It can be pasted into the
// same library or into another one without converting the audio.
struct SampleClip {
    Sample metadata;
    std::vector<std::uint8_t> header, slice;
    std::array<std::vector<std::uint8_t>, 2> blocks;
};
enum class SampleTransferMode { Copy, Move, Swap };
// ESX-1 (SmartMedia) and ESX-1SD libraries share one layout; only their
// signatures differ.
enum class LibraryFormat { Esx1, Esx1Sd };
struct SampleBatchPreview {
    SampleTransferMode mode = SampleTransferMode::Copy;
    std::vector<std::pair<int,int>> plan; // source -> destination, or clip index -> destination for pastes
    std::size_t audioBytesBefore = 0, audioBytesAfter = 0, storageBytesAfter = 0;
    std::vector<int> sourcePatterns;      // Patterns using the sources (unique, sorted).
    std::vector<int> destinationPatterns; // Patterns that will start using a new sound (unique, sorted).
    std::size_t assignmentsToUpdate = 0;
};
class Document {
public:
    static Document load(const std::filesystem::path& path);
    static Document parse(std::vector<std::uint8_t> bytes);
    // A new empty library: no samples, 256 Init patterns, 64 empty songs,
    // default global settings. It has no file of origin until saved.
    static Document blank(LibraryFormat format);
    // The model the file was written for, from its signature; none when
    // the signature is unknown.
    std::optional<LibraryFormat> format() const;
    const std::vector<Sample>& samples() const { return samples_; }
    const std::vector<Pattern>& patterns() const { return patterns_; }
    const std::vector<Song>& songs() const { return songs_; }
    const std::vector<std::string>& warnings() const { return warnings_; }
    const std::vector<std::uint8_t>& originalBytes() const { return bytes_; }
    std::size_t audioBytes() const;
    std::int16_t amplitude(const Sample& sample, std::size_t frame, int channel) const;
    std::vector<std::uint8_t> wav(const Sample& sample) const;
    std::vector<std::uint8_t> previewWav(const Sample& sample) const;
    bool setSampleRange(std::size_t sampleIndex, std::uint32_t start, std::uint32_t end);
    // Mono only. A loop point equal to End is the ESX loop-off sentinel.
    bool setSampleLoop(std::size_t sampleIndex, std::uint32_t loop);
    bool setSampleStretch(std::size_t sampleIndex, int steps); // 0 = Off, 1..128
    bool setSamplePlayLevel(std::size_t sampleIndex, int decibels); // 0 or +12 dB
    bool renameSample(std::size_t sampleIndex, const std::string& name);
    bool renamePattern(std::size_t patternIndex,const std::string& name);
    bool setPatternTempo(std::size_t patternIndex,int tenthsBpm); // 200..3000
    bool setPatternSample(std::size_t patternIndex,int part,int sampleNumber); // -1 = Off
    // User-facing values: Length 1..8 bars, Beat 0..3 (16, 32, 8Tri, 16Tri),
    // RollType 0..2 (2, 3, 4), Swing 50..75 %, FxChain 0..3, LastStep 1..16,
    // ArpScale 0..30, ArpCenterNote 0..127. Only the parameter's own bits are
    // written; step data beyond Length/Last Step is kept (masked, as on the
    // ESX-1). Changing Beat between straight and triplet resets Last Step to
    // 16 or 12 in the same undo step, like the instrument.
    bool setPatternParameter(std::size_t patternIndex, PatternParameter parameter, int value);
    int patternParameter(std::size_t patternIndex, PatternParameter parameter) const;
    bool patternSoloMode(std::size_t patternIndex) const;
    // Per-part status flags (TABLE22 bit order). When bit 15 of the mute mask
    // marks Solo mode, the mask lists soloed parts instead of muted ones:
    // patternPartFlag(Mute) then reports false, patternPartSoloed reports the
    // soloed parts, and Mute edits are refused so the raw mask stays intact.
    bool patternPartFlag(std::size_t patternIndex, PatternPartFlag flag, int part) const;
    bool patternPartSoloed(std::size_t patternIndex, int part) const;
    bool setPatternPartFlag(std::size_t patternIndex, PatternPartFlag flag, int part, bool on);
    PatternSteps patternSteps(std::size_t patternIndex, int row) const;
    // Replaces a whole row in one undo step; only changed bytes are recorded.
    bool setPatternSteps(std::size_t patternIndex, int row, const PatternSteps& steps);
    bool setPatternStep(std::size_t patternIndex, int row, int step, bool on);
    // Step state with note (Keyboard rows) and gate (Keyboard, Audio In); -1
    // when the row has no such data.
    PatternStep patternStep(std::size_t patternIndex, int row, int step) const;
    int patternPartParameter(std::size_t patternIndex, int row, PartParameter parameter) const;
    int patternEffectParameter(std::size_t patternIndex, int effect, EffectParameter parameter) const;
    // Used motion slots, in file order.
    std::vector<PatternMotion> patternMotions(std::size_t patternIndex) const;
    // Applies all edits to one used slot as one undo step.
    bool editPatternMotion(std::size_t patternIndex, int slot, const std::vector<PatternMotionEdit>& edits);
    // Adds an empty recording (no value on any step) for a recordable parameter,
    // keeping the used slots packed and ordered by operation number as in the
    // factory data, and switches the part or effect Motion on (Smooth for parts)
    // if it was off, in the same undo step. Returns the new slot.
    int addPatternMotion(std::size_t patternIndex, int operation);
    // Removes a recording and packs the following ones; Motion switches are kept.
    bool removePatternMotion(std::size_t patternIndex, int slot);
    bool setPatternEffectParameter(std::size_t patternIndex, int effect, EffectParameter parameter, int value);
    bool setPatternPartParameter(std::size_t patternIndex, int row, PartParameter parameter, int value);
    int patternPartSlice(std::size_t patternIndex, int row) const;
    // Slices of the sample assigned to a Drum or Keyboard part; 0 when it is
    // not a slice sample (or Off, stereo, missing).
    int patternPartSliceCount(std::size_t patternIndex, int row) const;
    // Slice table of a mono slice sample, as it would be saved (copies carry
    // their own table; imported audio may have a manually created one). Empty for other samples.
    std::vector<SampleSlice> sampleSlices(const Sample& sample) const;
    // Slice indices are zero-based; endpoints inclusive. Structural edits
    // remap Drum/Keyboard references in the same undo action.
    bool setSampleSliceRange(int number,int slice,std::uint32_t start,std::uint32_t end);
    bool splitSampleSlice(int number,int slice,std::uint32_t frame);
    bool mergeSampleSlices(int number,int left);
    bool createSampleSlices(int number,int steps=16);
    bool setSampleSliceSteps(int number,int steps);
    struct SliceReference {int pattern,row,before,after;};
    std::vector<SliceReference> previewSliceRemap(int number,int slice,bool split) const;
    // Steps the whole slice sample spans (mono header byte 39, inferred:
    // e.g. 16 for a one-bar loop); 0 when unknown or not a slice sample.
    int sampleSliceSteps(const Sample& sample) const;
    // Needs a slice sample on the part, as on the ESX-1; a slice must exist in
    // it. All sets only the MSB, keeping the low bits.
    bool setPatternPartSlice(std::size_t patternIndex, int row, int slice);
    // Applies all edits as one undo step; only changed bytes are recorded.
    bool editPatternSteps(std::size_t patternIndex, int row, const std::vector<PatternStepEdit>& edits);
    StepBlock copyPatternStepBlock(std::size_t patternIndex,StepBlockRegion region) const;
    // Clears triggers only, preserving the note/gate data of off steps.
    bool clearPatternStepBlock(std::size_t patternIndex,StepBlockRegion region);
    // Empty when the entire block fits and all row formats match. Paste never
    // truncates a block, extends Length, or changes masked steps.
    std::string patternStepBlockPasteProblem(std::size_t patternIndex,int row,int step,const StepBlock& block) const;
    bool pastePatternStepBlock(std::size_t patternIndex,int row,int step,const StepBlock& block);
    std::vector<SongReference> patternSongReferences(int patternIndex) const;
    bool isInitPattern(std::size_t patternIndex) const;
    PatternData copyPattern(std::size_t patternIndex) const;
    bool pastePattern(std::size_t patternIndex, const PatternData& data);
    bool resetPattern(std::size_t patternIndex);
    PatternTransferPreview previewPatternTransfer(int source, int destination, PatternTransferMode mode) const;
    bool transferPattern(int source, int destination, PatternTransferMode mode, bool updateSongs = true, bool allowOverwrite = false);
    PartData copyPatternPart(std::size_t patternIndex, int part) const;
    bool pastePatternPart(std::size_t patternIndex, int part, const PartData& data);
    bool resetPatternPart(std::size_t patternIndex, int part);
    bool swapPatternParts(std::size_t patternIndex, int firstPart, int secondPart);
    // Songs. An empty name stores eight spaces, as the blank factory songs.
    bool renameSong(std::size_t songIndex, const std::string& name);
    bool setSongTempo(std::size_t songIndex, int tenthsBpm); // 200..3000
    bool setSongParameter(std::size_t songIndex, SongParameter parameter, int value); // 0/1, NextSong 0..64
    bool setSongPosition(std::size_t songIndex, int position, SongPosition value);
    // Recorded events per position of a song (size = length).
    std::vector<int> songPositionEvents(std::size_t songIndex) const;
    // Empty when the event area is laid out as the ESX-1 writes it (counts
    // within 20000, every event on an existing position of its song);
    // otherwise why positions cannot be inserted, removed or moved.
    std::string songEventProblem() const;
    // Structural edits keep the recorded events with their positions: events
    // after an inserted or removed position are renumbered, the events of a
    // removed position are deleted and the following songs' events packed.
    bool insertSongPosition(std::size_t songIndex, int position, SongPosition value);
    bool removeSongPosition(std::size_t songIndex, int position);
    bool moveSongPosition(std::size_t songIndex, int from, int to);
    // Raw values out of range are returned as stored; writes refuse them.
    int globalParameter(GlobalParameter parameter) const;
    bool setGlobalParameter(GlobalParameter parameter, int value);
    int globalDrumNote(int index) const;
    bool setGlobalDrumNote(int index, int note);
    int globalControlNumber(int index) const;
    bool setGlobalControlNumber(int index, int cc);
    int patternSetPattern(int slot) const;
    bool setPatternSetPattern(int slot, int pattern);
    std::size_t undoDepth() const {return historyPosition_;}
    bool canUndo() const { return historyPosition_ != 0; }
    bool canRedo() const { return historyPosition_ != history_.size(); }
    bool undo();
    bool redo();
    bool isModified() const;
    void markSaved();
    std::vector<int> freeSlots(int channels) const;
    int assignmentCount(int sampleNumber) const;
    int importWav(WavAudio audio, const std::string& name, int sampleNumber = -1);
    std::size_t replacementAudioBytes(int sampleNumber, const WavAudio& audio) const;
    bool replaceWav(int sampleNumber, WavAudio audio);
    DeletionPreview previewDeletion(const std::vector<int>& sampleNumbers) const;
    // Assigned slots require explicit consent; pattern references are retained.
    bool deleteSamples(const std::vector<int>& sampleNumbers, bool allowAssigned = false);
    TransferPreview previewTransfer(int source, int destination, bool move) const;
    // Both operations target an empty slot in the same mono/stereo bank.
    // Moves remap every source reference. Existing empty-target references
    // require explicit consent because they will start using the new sound.
    bool transferSample(int source, int destination, bool move, bool allowAssignedDestination = false);
    // Free slots of the sources' bank, from firstDestination onward, one per
    // source in ascending source order. All sources must share one bank.
    std::vector<std::pair<int,int>> planSampleTransfer(const std::vector<int>& sources, int firstDestination) const;
    // Copy/Move: every destination must be free (a Move may also target a
    // slot vacated by the same batch). Moves remap all pattern references.
    // Swap: a single pair of occupied slots in the same bank; references are
    // exchanged so every pattern keeps playing the same sound.
    SampleBatchPreview previewSampleBatch(const std::vector<std::pair<int,int>>& plan, SampleTransferMode mode) const;
    bool transferSamples(const std::vector<std::pair<int,int>>& plan, SampleTransferMode mode, bool allowAssignedDestination = false);
    SampleClip copySample(int sampleNumber) const;
    // Free slots without pattern assignments in each clip's bank, starting at
    // startNumber (wrapping around the bank). Throws when the bank is full.
    std::vector<int> planPaste(const std::vector<SampleClip>& clips, int startNumber = 0) const;
    SampleBatchPreview previewPaste(const std::vector<SampleClip>& clips, const std::vector<int>& destinations) const;
    bool pasteSamples(const std::vector<SampleClip>& clips, const std::vector<int>& destinations, bool allowAssignedDestination = false);
    std::vector<std::uint8_t> serialize() const;
    // Writes an atomically replaced, verified copy. Never overwrites the file
    // used to load this document. The caller marks the save point on success.
    void saveCopy(const std::filesystem::path& destination, bool overwriteCopy = false) const;
    // Called after the OS successfully moves the loaded source. Keep that
    // file protected without changing contents, history or the save point.
    void relocateOrigin(const std::filesystem::path& path);
private:
    using NameBytes = std::array<std::uint8_t, 8>;
    using StoredSample = SampleClip;
    struct SampleRange {
        std::uint32_t start, end;
        std::optional<std::uint32_t> loop;
        bool operator==(const SampleRange& other) const { return start==other.start && end==other.end && loop==other.loop; }
        bool operator!=(const SampleRange& other) const { return !(*this==other); }
    };
    struct SampleParameters {
        std::optional<std::uint8_t> stretch,level;
        bool operator==(const SampleParameters& other) const {return stretch==other.stretch && level==other.level;}
        bool operator!=(const SampleParameters& other) const {return !(*this==other);}
    };
    struct SliceData {
        std::array<std::uint8_t,3> flags{};
        std::array<std::uint8_t,2048> table{};
    };
    struct Edit {
        int number;
        std::optional<NameBytes> before, after;
        std::shared_ptr<const WavAudio> beforeAudio, afterAudio;
        bool beforeRemoved = false, afterRemoved = false;
        std::shared_ptr<const StoredSample> beforeCopy, afterCopy;
        std::optional<SampleRange> beforeRange={}, afterRange={};
        bool changesRange=false;
        std::optional<SampleParameters> beforeParameters={},afterParameters={};
        bool changesParameters=false;
        std::shared_ptr<const SliceData> beforeSlices={},afterSlices={};
        bool changesSlices=false;
    };
    struct AssignmentEdit { std::size_t offset; std::uint16_t before, after; };
    struct PatternByteEdit {std::size_t offset;std::uint8_t before,after;};
    struct HistoryEntry { std::vector<Edit> samples; std::vector<AssignmentEdit> assignments;std::vector<PatternByteEdit> patternBytes={}; };
    bool commitPatternHeader(std::size_t index,int field,const std::vector<std::uint8_t>& value);
    bool commitPatternBytes(std::size_t index,const std::vector<std::pair<std::size_t,std::uint8_t>>& fields);
    void applyPatternBytes(const std::vector<PatternByteEdit>& changes,bool forward);
    std::uint8_t effectiveRawByte(std::size_t offset) const;
    std::array<std::uint8_t, 4280> effectivePatternBytes(std::size_t index) const;
    void stagePatternRange(HistoryEntry& entry, std::size_t index, std::size_t relStart, std::size_t relEnd, const std::uint8_t* data) const;
    void stageSongRemap(HistoryEntry& entry, int source, int destination, bool swap) const;
    bool commitPatternHistory(HistoryEntry entry);
    void applyName(int number, const NameBytes& value);
    void rebuildSamples();
    void rebuildPatterns();
    void rebuildSongs();
    bool commitRawBytes(const std::map<std::size_t,std::uint8_t>& bytes);
    // Rewrites one song's positions (with its length) and events.
    bool commitSongLayout(std::size_t songIndex, const std::vector<SongPosition>& positions, const std::vector<std::array<std::uint8_t,8>>& events);
    std::vector<std::array<std::uint8_t,8>> songEvents(std::size_t songIndex) const;
    void applyAssignments(const std::vector<AssignmentEdit>& changes, bool forward);
    void applyEdit(const Edit& change, bool forward);
    void captureRangeChange(Edit& change, std::optional<SampleRange> after = {});
    bool commitRange(const Sample& sample, SampleRange range);
    void captureParameterChange(Edit& change, std::optional<SampleParameters> after = {});
    void captureSliceChange(Edit& change,std::shared_ptr<const SliceData> after={});
    SliceData sliceData(int number) const;
    bool commitSlices(int number,SliceData data,const std::vector<SliceReference>& remap={});
    bool commitParameters(const Sample& sample, SampleParameters parameters);
    std::shared_ptr<const StoredSample> snapshotSample(int number, const std::vector<std::uint8_t>& bytes) const;
    SampleBatchPreview previewLayout(const std::map<int,std::shared_ptr<const StoredSample>>& placed, const std::set<int>& vacated, const std::map<int,int>& remap) const;
    bool commitLayout(const std::map<int,std::shared_ptr<const StoredSample>>& placed, std::set<int> vacated, const std::map<int,int>& remap);
    std::vector<std::uint8_t> bytes_;
    std::map<int,NameBytes> names_, savedNames_;
    // Audio overrides for both new and replaced samples, keyed by hardware slot.
    std::map<int,std::shared_ptr<const WavAudio>> imports_, savedImports_;
    // Deleted original slots stay distinct from audio newly imported there.
    std::set<int> removed_, savedRemoved_;
    std::map<int,std::shared_ptr<const StoredSample>> copies_, savedCopies_;
    std::map<int,SampleRange> ranges_, savedRanges_;
    std::map<int,SampleParameters> parameters_, savedParameters_;
    std::map<int,std::shared_ptr<const SliceData>> slices_,savedSlices_;
    std::map<std::size_t,std::uint16_t> assignmentOverrides_, savedAssignments_;
    std::map<std::size_t,std::uint8_t> patternOverrides_,savedPatternOverrides_;
    std::shared_ptr<const std::vector<std::uint8_t>> savedBytes_;
    std::vector<HistoryEntry> history_;
    std::size_t historyPosition_ = 0;
    std::filesystem::path origin_;
    std::vector<Sample> samples_;
    std::vector<Sample> baseSamples_;
    std::vector<Pattern> patterns_;
    std::vector<Song> songs_;
    std::vector<std::string> warnings_;
};
} // namespace esx
