#pragma once
// Compares a recording of the ESX-1 with the audio the application expects
// for the same test pattern (hardware test phase 3). Portable: no audio
// device code here, so it can be tested on synthetic signals.
#include <cstddef>
#include <vector>

namespace esx::hw {

struct Signal {
    std::vector<float> samples;   // interleaved
    int channels = 2;
    double rate = 48000;
    std::size_t frames() const { return channels > 0 ? samples.size() / std::size_t(channels) : 0; }
};

// One note or hit, found in the expected audio and looked up in the
// recording. Levels in dB full scale; recorded levels have the overall gain
// difference removed, so 0 dB difference means "same as expected".
// NaN marks values that could not be measured.
struct EventComparison {
    double time = 0;              // s from pattern start (expected)
    double shiftMs = 0;           // recorded onset minus expected, after latency
    double expectedLeft = 0, recordedLeft = 0;
    double expectedRight = 0, recordedRight = 0;
    double expectedDecayMs = 0, recordedDecayMs = 0;     // to -20 dB of the event peak
    // Decay rate in dB/s: a straight line fitted to the 5 ms level in dB
    // from the peak down to 50 dB below it or 10 dB above the noise, so an
    // exponential decay gives its slope and a held sound about 0.
    double expectedDecayRate = 0, recordedDecayRate = 0;
    double expectedCentroid = 0, recordedCentroid = 0;   // Hz, spectral centroid
    double expectedPitch = 0, recordedPitch = 0;         // Hz, NaN if not periodic
};

struct Comparison {
    double latencyMs = 0;         // pattern start (MIDI) to sound
    double gainDb = 0;            // recorded level relative to expected
    double recordedPeakDb = 0;    // dBFS of the recording
    double noiseDb = 0;           // dBFS RMS before the pattern starts
    double envelopeCorrelation = 0;   // 1 = same loudness shape
    std::size_t missing = 0;      // expected events not found in the recording
    std::vector<EventComparison> events;
};

// `start` is the position, in seconds from the beginning of the recording,
// of the moment the pattern was started (the expected audio's time 0).
// The recording may have another rate and one or two channels.
Comparison compareRecording(const Signal& expected, const Signal& recorded, double start, double maxLatency = 0.25);

// Building blocks, exposed for the tests.
std::vector<std::size_t> findOnsets(const Signal& s);
double spectralCentroid(const std::vector<float>& mono, double rate);
double fundamental(const std::vector<float>& mono, double rate);   // NaN if not periodic
// Decay rate (dB/s) of the stereo signal between two frames; `noise` is
// the RMS of the background (0 for none). NaN when too short to fit.
double decayRate(const Signal& s, std::ptrdiff_t from, std::ptrdiff_t to, double noise);

// Filter response from harmonic levels. harmonicLevels: the level (dB) of
// each harmonic of f0 up to maxHz in the mono sum of `seconds` from `from`
// (seconds), NaN where it does not stand 10 dB above the spectrum halfway
// between harmonics.
std::vector<double> harmonicLevels(const Signal& s, double from, double seconds, double f0, double maxHz);
// Low-pass shape of a response in dB per harmonic (filtered minus open):
// the highest point, the -3 dB frequency after it (interpolated on a log
// frequency scale; NaN if the response never reaches -3 dB) and the slope
// in dB/octave fitted where the response is between -6 and -40 dB.
struct FilterShape {
    double cutoffHz = 0, peakDb = 0, peakHz = 0, slope = 0;
};
FilterShape lowPassShape(const std::vector<double>& responseDb, double f0);

}  // namespace esx::hw
