#pragma once
#include "esx.hpp"
#include "pattern_effects.hpp"
#include <array>
#include <limits>
#include <memory>

namespace esx {
// Rows the renderer knows: Drum 1..9A/B (0..8), Keyboard 1/2 (9, 10),
// Stretch 1/2 (11, 12) and the Slice part (13).
constexpr int patternPlaybackParts=14;
// Amp EG on EG (decay): time to -60 dB for TABLE6/7 EG Time 0..127 in
// seconds, from decay rates measured on the ESX-1 (about 0.04 s at 0,
// 0.79 s at 64, 35 s at 126); 127 = none.
double ampEgSeconds(int raw);
// Amp EG on Gate, parts without a gate (Drum, Stretch, Slice): the sound
// stops after 16 ms x (EG Time + 1), measured on the ESX-1 at EG Time 0, 32,
// 64, 80 and 96; 127 = no cut. Keyboard notes on Gate last their gate
// whatever the EG Time (measured at 0, 32, 64 and 96). On EG the parts
// without a gate hold full level for a quarter of this time, then fall
// linearly to zero at it (measured on Drums at EG Time 48 and 80).
double gateEgSeconds(int raw);
// Filter EG, measured on the ESX-1 (Saw through the LPF, cutoff read from
// its spectrum over time): at the trigger the cutoff jumps by
// filterEgOffset(EG Int -63..63, fractions allowed for motion), about
// 107.8 x (EG Int/63)^3 in Cutoff units (+16 = 1.7, +32 = 14, +48 = 48,
// +63 = 108; within 0.8 rms from 24 to 63, negative alike), added to the
// Cutoff knob. The offset holds for about 6 ms (best match of the fast
// EG Times, 5 to 7 ms), then falls exponentially at the Amp EG's rate:
// to 1/1000 in filterEgSeconds(EG Time), the same as ampEgSeconds from 24
// to 126 (within 10%), slower at 8 and 16 (673 and 494 dB/s against 965
// and 624); EG Time 127 still falls, at 0.14 per second.
double filterEgOffset(double egInt);
double filterEgSeconds(int raw);
// Mixer, measured on the ESX-1 (clicks on Drum parts):
// - partLevelGain: Level 0..127 (fractions allowed, for motion) as an
//   amplitude, (Level/127)^2 (measured from 50 to 127 within 0.2 dB);
// - accentGain: a step of a part with Accent on, accented (an Accent step)
//   or not, against the same part with Accent off, at Accent level 0..127:
//   accented +1.3 dB at 32 to +2.2 dB at 127, unaccented -2 dB to -8.6 dB;
// - panGains: Pan -1 (left) .. 1 (right) as left and right amplitudes at
//   constant power, 1 on the near side when fully panned, -3 dB each in the
//   centre; the far side falls faster than a sine law (-9.7 dB at 32/96).
double partLevelGain(double level);
double accentGain(double accentLevel,bool accented);
void panGains(double pan,double& left,double& right);
// Valve Force at tube gain 0..1 on one stereo frame, without the DC blocker:
// an asymmetric tube-like saturation (estimate; the ESX-1 uses two real
// vacuum tubes). Above 0 small sounds get up to twice as loud and peaks are
// rounded off; 0 returns the input.
void valveForceCurve(double gain,double& l,double& r) noexcept;
// Filter as measured on the ESX-1: a Chamberlin state variable filter
// running at 44.1 kHz. Cutoff 0..127 (fractions allowed, for EG and
// modulation) and Resonance 0..127 give its frequency coefficient f (on
// the ESX-1's 44.1 kHz), damping q and the gain at the filter's input.
struct FilterCoefficients {double f,q,gain;};
FilterCoefficients filterCoefficients(double cutoff,double resonance);
// Mod Speed 0..127 without BPM Sync in Hz: 0.1 to 30 Hz, exponential
// (estimate). With BPM Sync: the cycle in whole notes, from 8/1 (0) to
// 1/64 (127) in 20 equal ranges (estimate; the manual gives 8/1~1/64).
double modulationHz(int speed);
double modulationSyncNotes(int speed);
// Glide 1..127 in steps of the pattern (estimate: 127 = 4 steps; 0 = Off).
double glideSteps(int glide);
// Immutable prepared audio: the render thread never accesses Document or wx.
struct PatternPlayback {
    struct Part {
        std::shared_ptr<const WavAudio> audio;
        Sample sample;
        double gain=0,pan=0,pitch=1;
        // Reading speed from the sample's tuning (Sample::playbackRate over
        // its rate): 1 when the tuning restates the rate.
        double tuning=1;
        // Amp EG: frames of EG Time (infinite = none); decay = EG type,
        // otherwise Gate.
        double egFrames=std::numeric_limits<double>::infinity();
        // Amp EG on Gate: frames before the cut (infinite for Keyboard,
        // which follow their gate, and for EG Time 127).
        double holdFrames=std::numeric_limits<double>::infinity();
        // Filter (TABLE6/7): 0..3 = LPF/HPF/BPF/BPF+, -1 = none (an open
        // LPF or HPF without resonance or EG). cutoff and resonance
        // 0..127 (filterCoefficients()); filterEg = EG Int -63..63;
        // filterEgFrames: frames of filterEgSeconds(EG Time).
        int filter=-1;
        double cutoff=127,resonance=0,filterEg=0,filterEgFrames=std::numeric_limits<double>::infinity();
        // Modulation (TABLE6/7): type 0..4 = Saw/Square/Triangle/S&H/EG,
        // dest 0..3 = Pitch/Cutoff/Amp/Pan, depth -63..63 (0 = none),
        // modFrames = one cycle (the EG's length). glideFrames: Keyboard
        // glide time (0 = none).
        int modType=0,modDest=0;
        double modDepth=0,modFrames=48000,glideFrames=0;
        // For motion curves: Play level factor, frames of a whole note at
        // the pattern tempo, BPM Sync, and whether Mod Type/Dest are valid.
        double levelScale=1,wholeFrames=96000;
        bool bpmSync=false,modEnabled=true;
        // Effect 0..2 the part is sent to (FX Send and FX Select), -1 for
        // none or the 3/4 output, which skips the effects (manual p.48).
        int fxSend=-1;
        // On the 3/4 output: no effects and no Valve Force (p.42), mixed
        // into the stereo preview.
        bool individual=false;
        // Stretch parts (manual p.31): source frames the note moves through
        // per output frame, so the sample lasts its Stretch Step sixteenths
        // at the pattern tempo whatever its pitch; 0 for the other parts.
        double stretch=0;
        bool reverse=false,stereo=false,decay=false;
    };
    // retrigger: a roll repeat, which restarts even when gates overlap.
    // region: play frames start..end (inclusive) one shot instead of the
    // part's markers (the Slice part's slice under the step).
    // sound: index in sounds of the part as the note's step sets it
    // (TrigHold motion), -1 for the part itself.
    struct Event {double frame=0;int part=0;double pitch=1,gate=0,gain=1;bool retrigger=false,region=false;std::uint32_t start=0,end=0;int sound=-1;};
    // Smooth motion sequence: stored values of a parameter per step
    // (bar*16+step), followed between steps while notes sound.
    struct Curve {int part=0;PartParameter parameter=PartParameter::Level;std::array<float,patternStepCount> values{};};
    std::array<Part,patternPlaybackParts> parts{};
    std::vector<Part> sounds;
    std::vector<Curve> curves;
    // FX1..FX3 (TABLE11): type 0..15, Edit 1/2 0..127; with the effect's
    // Motion on, a recorded Edit follows its curve (always Smooth, p.69).
    // active: a part (or the previous effect in the chain) feeds it.
    struct Effect {int type=0;double edit1=0,edit2=0;std::array<bool,2> motion{};std::array<std::array<float,patternStepCount>,2> curves{};bool active=false;};
    std::array<Effect,3> effects{};
    // FX Chain 0..3: none, 1>2, 2>3, 1>2>3.
    int chain=0;
    double wholeFrames=96000;
    // Valve Force TUBE GAIN 0..1 (manual p.42): a knob of the ESX-1, not
    // stored in the file; 0, its usual position, leaves the sound untouched.
    double tubeGain=0;
    std::vector<Event> events;
    double stepFrames=0,cycleFrames=0;
    int rate=48000,bars=1,lastStep=16;
    // reuse: data already playing; parts whose audio is unchanged share its
    // PCM, so the renderer can tell that their voices may keep sounding.
    static PatternPlayback prepare(const Document& doc,std::size_t pattern,int rate=48000,const PatternPlayback* reuse=nullptr);
    int stepAt(std::uint64_t frame,bool loop) const noexcept;
};
// One owner (audio thread). Render output is planar float stereo in [-1,1].
// Calling with different block sizes produces the same stream.
class PatternRenderer {
    // fade: frames left of a declick fade-out (-1 = none); slot: the data
    // generation whose part the voice plays.
    // start..end: the frames the voice plays (inclusive), looping back to
    // loop when looping.
    // s1/s2: filter state per channel. phase: modulation cycles since the
    // trigger; held: the current S&H value; glide: semitones still to
    // slide, by glideStep per frame.
    // sound: the Event's sound.
    // Stretch voices: anchor is where the note is in the sample, moving at
    // the part's stretch speed; two grains read around it at the pitch
    // speed, half a grain apart (grain is the first one's window phase).
    struct Voice {double position=0,increment=1,gate=0,gain=0,s1[2]{},s2[2]{},phase=0,held=0,glide=0,glideStep=0,anchor=0,grains[2]{},grain=0;std::uint64_t age=0;std::uint32_t start=0,end=0,loop=0,random=1;int fade=-1,slot=0,sound=-1;bool active=false,looping=false;};
    // Parameters of a sounding voice after the Smooth motion curves.
    struct Live {double gain,pan,pitch,cutoff,resonance,filterEg,filterEgFrames,egFrames,modDepth,modFrames,holdFrames;};
    // The current data and the previous one, which tails cut by replace()
    // may still be fading on.
    std::array<PatternPlayback,2> slots_{};
    int current_=0;
    // One sounding voice per part, plus the fading tail of the voice it cut.
    std::array<Voice,patternPlaybackParts> voices_{},tails_{};
    std::array<PatternEffect,3> effects_{};
    std::array<int,3> effectTypes_{-1,-1,-1};
    // Valve Force: tube gain moving toward the data's value, DC blocker state.
    double tube_=0,tubeIn_[2]{},tubeOut_[2]{};
    void valveForce(double& l,double& r) noexcept;
    int declickFrames_=96;
    std::uint64_t frame_=0,cycle_=0;
    double origin_=0; // frame where cycle 0 of the current data starts
    std::size_t event_=0;
    bool loop_=true;
    const PatternPlayback& current() const noexcept {return slots_[std::size_t(current_)];}
    double cycleStart() const noexcept {return origin_+double(cycle_)*current().cycleFrames;}
    void trigger(const PatternPlayback::Event& e) noexcept;
    void release(std::size_t part) noexcept;
    // bus: L/R output (0), the inputs of FX1..FX3 (1..3) and the 3/4 output (4).
    void play(Voice& v,double (&bus)[5][2],std::size_t part,double local) noexcept;
    // One frame of a Stretch voice at grain speed step; moves it on.
    void stretch(Voice& v,const PatternPlayback::Part& p,double step,double& l,double& r) noexcept;
    // Start of a restarted grain near nominal that best continues the other
    // grain (at other); reference_ holds what that one is about to play.
    double align(const Voice& v,const PatternPlayback::Part& p,double nominal,double other,double step) noexcept;
    double grainFrames_=1920;
    std::array<double,1024> reference_{};
    void filter(Voice& v,const PatternPlayback::Part& p,const Live& live,double& l,double& r,double offset) const noexcept;
    double modulation(Voice& v,const PatternPlayback::Part& p,double cycle) noexcept;
    Live live(const PatternPlayback& data,const PatternPlayback::Part& p,std::size_t part,double local) const noexcept;
    std::uint32_t triggers_=0;
public:
    // Throws when the data can't be rendered safely.
    static void validate(const PatternPlayback& data);
    explicit PatternRenderer(PatternPlayback data,bool loop=true);
    // Real-time safe (no allocation or release): next must have passed
    // validate() and use the same rate. Playback goes on from the same
    // step; voices whose part still plays the same sound keep going, the
    // others fade out. next receives the retired data, to be freed by the
    // caller outside the audio thread.
    void replace(PatternPlayback& next) noexcept;
    void render(float* left,float* right,std::size_t frames) noexcept;
    bool finished() const noexcept;
    // Step under the playhead (bar*16+step), -1 once finite playback ends.
    int step() const noexcept;
    std::uint64_t frame() const noexcept {return frame_;}
    const PatternPlayback& data() const noexcept {return current();}
};
}
