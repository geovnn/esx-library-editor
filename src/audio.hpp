#pragma once
#include <filesystem>
#include <memory>
#include <string>

class AudioPlayer {
public:
    AudioPlayer();
    ~AudioPlayer();
    bool play(const std::filesystem::path& path,std::string& error);
    void stop();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
