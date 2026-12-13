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

namespace esx { struct PatternPlayback; }
// UI-thread facade; each playback owns its prepared snapshot and render state.
class PatternAudioPlayer {
public:
    PatternAudioPlayer();
    ~PatternAudioPlayer();
    bool play(esx::PatternPlayback data,bool loop,std::string& error);
    // Swaps in new data while playing, from the same step. False (with
    // error) when nothing is playing or the data can't be rendered.
    bool update(esx::PatternPlayback data,std::string& error);
    // Last data handed to play()/update(), for PatternPlayback::prepare reuse.
    const esx::PatternPlayback* current() const;
    void stop();
    bool isPlaying() const;
    int currentStep() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

namespace esx { struct SongPlayback; struct SongPlayhead; }
class SongAudioPlayer {
public:
    SongAudioPlayer();
    ~SongAudioPlayer();
    bool play(esx::SongPlayback data,bool loop,std::string& error);
    void stop();
    bool isPlaying() const;
    esx::SongPlayhead current() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
