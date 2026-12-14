#pragma once
// Minimal CoreMIDI access for the hardware test tool: one input and one
// output, either on real endpoints or on virtual ones the tool creates.
#include "sysex.hpp"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace esx::hw {

std::vector<std::string> midiSources();
std::vector<std::string> midiDestinations();

// A two-way MIDI connection carrying whole messages.
class Link {
public:
    virtual ~Link() = default;
    virtual const std::string& inputName() const = 0;
    virtual const std::string& outputName() const = 0;
    virtual void send(const Bytes& message) = 0;
    // Next complete exclusive message. Waits up to `first` for the first
    // byte, then gives up after `idle` without new bytes.
    virtual std::optional<Bytes> receive(std::chrono::milliseconds first, std::chrono::milliseconds idle) = 0;
    // Bytes received so far, for progress reports.
    virtual std::size_t received() const = 0;
    // Bytes of an exclusive message still waiting for its end.
    virtual std::size_t pending() const = 0;
};

class MidiLink : public Link {
public:
    // Connects to the source and destination whose names contain `name`
    // (an exact name wins); throws listing the candidates when ambiguous.
    static std::unique_ptr<MidiLink> device(const std::string& name);
    // Creates a virtual source and destination called `name`: other programs
    // send to the destination and read what this link sends.
    static std::unique_ptr<MidiLink> virtualPorts(const std::string& name);
    ~MidiLink();
    MidiLink(const MidiLink&) = delete;
    MidiLink& operator=(const MidiLink&) = delete;

    const std::string& inputName() const override { return inputName_; }
    const std::string& outputName() const override { return outputName_; }
    // Returns when the message has left (to a real interface at 2800
    // bytes/s: a pattern takes about 2 s).
    void send(const Bytes& message) override;
    // A short message (clock, start, stop) leaving at `hostTime`
    // (mach_absolute_time): CoreMIDI holds it until then.
    void sendAt(const Bytes& message, std::uint64_t hostTime);
    std::optional<Bytes> receive(std::chrono::milliseconds first, std::chrono::milliseconds idle) override;
    std::size_t received() const override;
    std::size_t pending() const override;

    struct State;
private:
    MidiLink();
    std::unique_ptr<State> state_;
    std::string inputName_, outputName_;
};

}  // namespace esx::hw
