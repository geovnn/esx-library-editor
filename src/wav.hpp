#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>

namespace esx {
struct WavAudio {
    std::uint32_t rate=44100;
    int channels=1;
    std::vector<std::int16_t> pcm;
    std::size_t frames() const { return channels>0 ? pcm.size()/channels : 0; }
    void validate() const;
    std::vector<std::uint8_t> encode() const;
    static WavAudio load(const std::filesystem::path& path);
    static WavAudio parse(const std::vector<std::uint8_t>& bytes);
};
}
