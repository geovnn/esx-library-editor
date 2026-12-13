#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace esx {
// Effect types of TABLE24 implemented by the preview; the others pass the
// sound through unchanged for now.
enum : int { EffectReverb = 0, EffectBpmDelay = 1, EffectModDelay = 3, EffectPhaser = 6, EffectCompressor = 10 };
bool patternEffectPlayed(int type);
// Delay time of BPM Sync Delay and Mod Delay Edit 1 (0..127) in whole
// notes: the 14 divisions 1/64..1/1, in equal ranges as the editor shows.
double effectDelayNotes(int edit1);
// One effect processor (FX1..FX3) of the preview: Korg doesn't document
// the algorithms, so these are approximations built on the manual's
// description of each type and of its Edit 1/2 knobs (p.52-55).
// Memory is allocated by prepare(); process() and reset() never allocate.
class PatternEffect {
public:
    void prepare(int rate);
    // Silences delay lines and tails and restarts the LFOs (manual p.54:
    // the LFO restarts when the effect type changes).
    void reset() noexcept;
    // One stereo frame in place. edit1/edit2: 0..127 (fractions allowed
    // for motion curves); wholeFrames: frames of a whole note at the tempo.
    void process(int type,double edit1,double edit2,double wholeFrames,double& l,double& r) noexcept;
    // Longest delay line in seconds; longer synchronised times are halved
    // (manual p.53).
    static constexpr double maxDelaySeconds = 2.0;
private:
    struct Line {
        std::vector<float> data;
        std::size_t at = 0;
        void write(double v) noexcept {data[at]=float(v);at=at+1==data.size()?0:at+1;}
        double read(double delay) const noexcept; // frames back, linear
        double tap(std::size_t delay) const noexcept {return data[(at+data.size()-delay)%data.size()];}
    };
    struct Comb {Line line;std::size_t length=1;double store=0;};
    struct Allpass {Line line;std::size_t length=1;};
    int rate_ = 48000;
    Line delayL_, delayR_;
    std::array<Comb, 8> combL_{}, combR_{};
    std::array<Allpass, 4> passL_{}, passR_{};
    std::array<double, 12> phaserState_{};
    double phase_ = 0, feedbackL_ = 0, feedbackR_ = 0, envelope_ = 0, gain_ = 1;
    double delayTime(double edit1, double wholeFrames) const noexcept;
    void reverb(double edit1, double edit2, double& l, double& r) noexcept;
    void bpmDelay(double edit1, double edit2, double wholeFrames, double& l, double& r) noexcept;
    void modDelay(double edit1, double edit2, double wholeFrames, double& l, double& r) noexcept;
    void phaser(double edit1, double edit2, double& l, double& r) noexcept;
    void compressor(double edit1, double edit2, double& l, double& r) noexcept;
};
}
