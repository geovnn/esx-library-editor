#pragma once
// Records an audio input (macOS, AudioQueue) with the host time of its
// first sample, so a recording can be lined up with MIDI sent at known
// host times.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace esx::hw {

struct AudioDevice { std::string name, uid; int inputs = 0; double rate = 0; };
std::vector<AudioDevice> audioInputs();

// Host clock (mach_absolute_time) helpers.
std::uint64_t hostNow();
double hostToSeconds(std::int64_t ticks);
std::int64_t secondsToHost(double seconds);

class AudioRecorder {
public:
    // The input device whose name contains `name` (an exact name wins);
    // records its first two inputs at its current rate.
    explicit AudioRecorder(const std::string& name);
    ~AudioRecorder();
    AudioRecorder(const AudioRecorder&) = delete;
    AudioRecorder& operator=(const AudioRecorder&) = delete;

    const AudioDevice& device() const;
    int channels() const;
    void start();
    void stop();
    // After stop: interleaved samples, the host time of the first one, and
    // the number of gaps (buffers that did not follow the previous one).
    const std::vector<float>& samples() const;
    std::uint64_t firstHostTime() const;
    int gaps() const;

    struct State;
private:
    std::unique_ptr<State> state_;
};

}  // namespace esx::hw
