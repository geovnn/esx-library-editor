#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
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
private:
    std::vector<std::uint8_t> bytes_;
    std::vector<Sample> samples_;
    std::vector<Pattern> patterns_;
    std::vector<Song> songs_;
    std::vector<std::string> warnings_;
};
} // namespace esx
