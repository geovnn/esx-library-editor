#pragma once
#include <filesystem>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

class AudioPlayer {
public:
    AudioPlayer();
    ~AudioPlayer();
    bool play(const std::filesystem::path& path,std::string& error,std::optional<std::uint32_t> loopStartFrame = {});
    void stop();
    bool isPlaying() const;
    double elapsedSeconds() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
