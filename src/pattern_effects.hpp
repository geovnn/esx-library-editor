#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace esx {
// Effect types of TABLE24.
enum : int {
    EffectReverb, EffectBpmDelay, EffectShortDelay, EffectModDelay, EffectGrainShifter, EffectChorusFlanger, EffectPhaser, EffectRingMod,
    EffectTalkingMod, EffectPitchShifter, EffectCompressor, EffectDistortion, EffectDecimator, EffectEq, EffectLpf, EffectHpf
};
// Delay time of BPM Sync Delay and Mod Delay Edit 1 (0..127) in whole
// notes: the 14 divisions 1/64..1/1, in equal ranges as the editor shows.
double effectDelayNotes(int edit1);
// Grain Shifter sampling interval in steps for Speed 0..127 (manual p.54).
double grainShifterSteps(int speed);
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
    // for motion curves); wholeFrames: frames of a whole note at the tempo;
    // stepFrames: frames of a step of the pattern.
    void process(int type,double edit1,double edit2,double wholeFrames,double stepFrames,double& l,double& r) noexcept;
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
    // Filter and EQ states, the EQ coefficients and the edits they were
    // computed for.
    std::array<double, 16> state_{};
    std::array<double, 10> eq_{};
    double eqEdits_[2]{-1, -1};
    double phase_ = 0, feedbackL_ = 0, feedbackR_ = 0, envelope_ = 0, gain_ = 1;
    // Decimator held frame; Grain Shifter: frames to the next sampling,
    // length of the grain (kept in delayR_) and the frame of it playing.
    double held_[2]{};
    double holdCount_ = 0, grainCount_ = 0, grainLength_ = 0, grainAt_ = 0;
    double delayTime(double edit1, double wholeFrames) const noexcept;
    void reverb(double edit1, double edit2, double& l, double& r) noexcept;
    void bpmDelay(double edit1, double edit2, double wholeFrames, double& l, double& r) noexcept;
    void modDelay(double edit1, double edit2, double wholeFrames, double& l, double& r) noexcept;
    void phaser(double edit1, double edit2, double& l, double& r) noexcept;
    void compressor(double edit1, double edit2, double& l, double& r) noexcept;
    void shortDelay(double edit1, double edit2, double& l, double& r) noexcept;
    void grainShifter(double edit1, double edit2, double stepFrames, double& l, double& r) noexcept;
    void chorusFlanger(double edit1, double edit2, double& l, double& r) noexcept;
    void ringMod(double edit1, double edit2, double& l, double& r) noexcept;
    void talkingMod(double edit1, double edit2, double& l, double& r) noexcept;
    void pitchShifter(double edit1, double edit2, double& l, double& r) noexcept;
    void distortion(double edit1, double edit2, double& l, double& r) noexcept;
    void decimator(double edit1, double edit2, double& l, double& r) noexcept;
    void eq(double edit1, double edit2, double& l, double& r) noexcept;
    void filter(bool high, double edit1, double edit2, double& l, double& r) noexcept;
    // Cross delay shared by BPM Sync Delay and Short Delay.
    void crossDelay(double delay, double depth, double& l, double& r) noexcept;
};
}
