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

}  // namespace esx::hw
