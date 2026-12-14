#pragma once
// Test patterns for comparing the ESX-1 with the application's playback
// (hardware test phase 3). Each pattern isolates one thing to measure and
// comes with the audio the application's renderer expects for it.
#include "esx.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace esx::hw {

struct TestPattern {
    std::string code;        // also the pattern name (at most 8 characters)
    std::string what;        // what the pattern plays
    std::string measure;     // what to measure on the recording
    std::vector<std::uint8_t> pattern;   // 4280 bytes (TABLE4)
    std::vector<float> expected;         // interleaved stereo, `rate` Hz
    int rate = 48000;
    double cycleSeconds = 0;             // one pass of the pattern
};

// Samples the patterns use, looked up by name among the mono samples of the
// library: a click (Rim-3), a looped sine (SynSin), a looped saw (Saw) and
// a long tuned sample (Strings), all in the factory library. Throws naming
// what is missing.
struct TestSamples { int click = -1, sine = -1, saw = -1, strings = -1; };
TestSamples findTestSamples(const Document& library);

// Builds the patterns on a copy of the library (the library is not changed)
// and renders `cycles` passes of each.
std::vector<TestPattern> makeTestPatterns(const Document& library, int rate = 48000, int cycles = 2);

}  // namespace esx::hw
