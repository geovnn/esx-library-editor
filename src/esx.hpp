#pragma once
#include <array>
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
    std::vector<int> patterns;
    double seconds() const { return double(frames) / rate; }
    std::string slot() const;
};
struct Pattern {
    int number = 0, bars = 1;
    std::string name;
    double tempo = 120;
    std::vector<int> samples;
    std::array<std::uint16_t, 14> assignments{};
    std::string slot() const;
};
struct Song {
    int number = 0, length = 1, events = 0;
    std::string name;
    double tempo = 120;
};
struct DeletionPreview {
    std::vector<int> numbers;
    std::vector<int> patterns; // Unique affected pattern slots, not part count.
    std::size_t audioBytes = 0, storageBytes = 0;
};
class Document {
public:
    static Document load(const std::filesystem::path& path);
    static Document parse(std::vector<std::uint8_t> bytes);
    const std::vector<Sample>& samples() const { return samples_; }
    const std::vector<Pattern>& patterns() const { return patterns_; }
    const std::vector<Song>& songs() const { return songs_; }
    const std::vector<std::string>& warnings() const { return warnings_; }
    const std::vector<std::uint8_t>& originalBytes() const { return bytes_; }
    std::size_t audioBytes() const;
    std::int16_t amplitude(const Sample& sample, std::size_t frame, int channel) const;
    std::vector<std::uint8_t> wav(const Sample& sample) const;
    bool renameSample(std::size_t sampleIndex, const std::string& name);
    bool canUndo() const { return historyPosition_ != 0; }
    bool canRedo() const { return historyPosition_ != history_.size(); }
    bool undo();
    bool redo();
    bool isModified() const;
    void markSaved() { savedNames_ = names_; savedImports_ = imports_; savedRemoved_ = removed_; }
    std::vector<int> freeSlots(int channels) const;
    int assignmentCount(int sampleNumber) const;
    int importWav(WavAudio audio, const std::string& name, int sampleNumber = -1);
    std::size_t replacementAudioBytes(int sampleNumber, const WavAudio& audio) const;
    bool replaceWav(int sampleNumber, WavAudio audio);
    DeletionPreview previewDeletion(const std::vector<int>& sampleNumbers) const;
    // Assigned slots require explicit consent; pattern references are retained.
    bool deleteSamples(const std::vector<int>& sampleNumbers, bool allowAssigned = false);
    std::vector<std::uint8_t> serialize() const;
    // Writes an atomically replaced, verified copy. Never overwrites the file
    // used to load this document. The caller marks the save point on success.
    void saveCopy(const std::filesystem::path& destination, bool overwriteCopy = false) const;
private:
    using NameBytes = std::array<std::uint8_t, 8>;
    struct Edit {
        int number;
        std::optional<NameBytes> before, after;
        std::shared_ptr<const WavAudio> beforeAudio, afterAudio;
        bool beforeRemoved = false, afterRemoved = false;
    };
    void applyName(int number, const NameBytes& value);
    void rebuildSamples();
    void applyEdit(const Edit& change, bool forward);
    std::vector<std::uint8_t> bytes_;
    std::map<int,NameBytes> names_, savedNames_;
    // Audio overrides for both new and replaced samples, keyed by hardware slot.
    std::map<int,std::shared_ptr<const WavAudio>> imports_, savedImports_;
    // Deleted original slots stay distinct from audio newly imported there.
    std::set<int> removed_, savedRemoved_;
    std::vector<std::vector<Edit>> history_;
    std::size_t historyPosition_ = 0;
    std::filesystem::path origin_;
    std::vector<Sample> samples_;
    std::vector<Sample> baseSamples_;
    std::vector<Pattern> patterns_;
    std::vector<Song> songs_;
    std::vector<std::string> warnings_;
};
} // namespace esx
