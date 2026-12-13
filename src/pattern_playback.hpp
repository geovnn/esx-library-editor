#pragma once
#include "esx.hpp"
#include <array>
#include <memory>

namespace esx {
// Immutable prepared audio: the render thread never accesses Document or wx.
struct PatternPlayback {
    struct Part {
        std::shared_ptr<const WavAudio> audio;
        Sample sample;
        double gain=0,pan=0,pitch=1;
        bool reverse=false,stereo=false;
    };
    struct Event {double frame=0;int part=0;double pitch=1,gate=0,gain=1;};
    std::array<Part,11> parts{};
    std::vector<Event> events;
    double stepFrames=0,cycleFrames=0;
    int rate=48000,bars=1,lastStep=16;
    static PatternPlayback prepare(const Document& doc,std::size_t pattern,int rate=48000);
    int stepAt(std::uint64_t frame,bool loop) const noexcept;
};
// One owner (audio thread). Render output is planar float stereo in [-1,1].
// Calling with different block sizes produces the same stream.
class PatternRenderer {
    // fade: frames left of a declick fade-out (-1 = none).
    struct Voice {double position=0,increment=1,gate=0,gain=0;std::uint64_t age=0;int fade=-1;bool active=false;};
    PatternPlayback data_;
    // One sounding voice per part, plus the fading tail of the voice it cut.
    std::array<Voice,11> voices_{},tails_{};
    int declickFrames_=96;
    std::uint64_t frame_=0,cycle_=0;
    std::size_t event_=0;
    bool loop_=true;
    void trigger(const PatternPlayback::Event& e) noexcept;
    void release(std::size_t part) noexcept;
    void play(Voice& v,const PatternPlayback::Part& p,double& l,double& r) noexcept;
public:
    explicit PatternRenderer(PatternPlayback data,bool loop=true);
    void render(float* left,float* right,std::size_t frames) noexcept;
    bool finished() const noexcept;
    std::uint64_t frame() const noexcept {return frame_;}
    const PatternPlayback& data() const noexcept {return data_;}
};
}
