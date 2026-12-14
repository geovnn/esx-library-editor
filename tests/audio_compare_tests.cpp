// Recording comparison for the hardware tests, on synthetic signals whose
// delay, gain, timing errors, levels and pitches are known by construction.
#include "audio_compare.hpp"

#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>

namespace {
int checks = 0;
void check(bool value, const std::string& why) { ++checks; if (!value) throw std::runtime_error(why); }
bool near(double a, double b, double tolerance) { return std::fabs(a - b) <= tolerance; }

using esx::hw::Signal;

// A decaying sine burst of `hz` at `time`, with the given left and right gains.
void burst(Signal& s, double time, double hz, double left, double right, double decay = 0.03, double length = 0.2) {
    const auto first = std::size_t(std::llround(time * s.rate));
    for (std::size_t i = 0; i < std::size_t(length * s.rate) && first + i < s.frames(); ++i) {
        const double t = double(i) / s.rate;
        const double v = std::sin(2 * M_PI * hz * t) * std::exp(-t / decay);
        s.samples[(first + i) * 2] += float(v * left);
        s.samples[(first + i) * 2 + 1] += float(v * right);
    }
}

Signal silence(double seconds, double rate) {
    Signal s{{}, 2, rate};
    s.samples.assign(std::size_t(seconds * rate) * 2, 0.f);
    return s;
}

struct Event { double time, hz, left, right, decay; };

// The recording: `pre` seconds of noise, then the events `latency` later,
// `gainDb` louder, with the extra timing error of each event.
Signal recording(const std::vector<Event>& events, double length, double rate, double pre, double latency, double gainDb,
                 const std::vector<double>& errors = {}, double noise = 1e-4) {
    auto s = silence(pre + length + 0.5, rate);
    const double g = std::pow(10.0, gainDb / 20);
    for (std::size_t i = 0; i < events.size(); ++i) {
        const auto& e = events[i];
        burst(s, pre + latency + e.time + (i < errors.size() ? errors[i] : 0), e.hz, e.left * g, e.right * g, e.decay);
    }
    std::mt19937 random(7);
    std::normal_distribution<float> n(0.f, float(noise));
    for (auto& v : s.samples) v += n(random);
    return s;
}

Signal expectedOf(const std::vector<Event>& events, double length) {
    auto s = silence(length, 48000);
    for (const auto& e : events) burst(s, e.time, e.hz, e.left, e.right, e.decay);
    return s;
}

void timingAndGain() {
    const std::vector<Event> events{{0, 1000, 0.5, 0.5, 0.01}, {0.5, 1000, 0.5, 0.5, 0.01}, {1.0, 1000, 0.5, 0.5, 0.01}, {1.5, 1000, 0.5, 0.5, 0.01}};
    const auto expected = expectedOf(events, 2);
    const auto onsets = esx::hw::findOnsets(expected);
    check(onsets.size() == 4, "four onsets in the expected audio");
    for (std::size_t i = 0; i < 4; ++i) check(near(double(onsets[i]), double(i) * 24000, 2), "onset at the burst start");

    // 7.3 ms late, 14 dB quieter, the third hit 1 ms late, recorded at 44.1 kHz.
    const auto rec = recording(events, 2, 44100, 0.4, 0.0073, -14, {0, 0, 0.001, 0});
    const auto c = esx::hw::compareRecording(expected, rec, 0.4);
    check(near(c.latencyMs, 7.3, 0.1), "latency " + std::to_string(c.latencyMs));
    check(near(c.gainDb, -14, 0.3), "gain " + std::to_string(c.gainDb));
    check(c.events.size() == 4 && c.missing == 0, "all events found");
    check(near(c.events[2].shiftMs, 1.0, 0.1), "late hit " + std::to_string(c.events[2].shiftMs));
    for (std::size_t i : {0u, 1u, 3u}) check(near(c.events[i].shiftMs, 0, 0.1), "hit on time");
    for (const auto& e : c.events) {
        check(near(e.recordedLeft, e.expectedLeft, 0.5) && near(e.recordedRight, e.expectedRight, 0.5), "levels after gain");
        check(near(e.recordedDecayMs, e.expectedDecayMs, 6), "decay");
    }
    check(c.envelopeCorrelation > 0.9, "same loudness shape");
    check(near(c.noiseDb, -80, 1.5), "noise floor " + std::to_string(c.noiseDb));
    check(near(c.recordedPeakDb, 20 * std::log10(0.5) - 14, 1), "recorded peak");
}

void levelsAndPan() {
    // Hard left, centre, hard right, and a quieter hit.
    const std::vector<Event> events{{0, 800, 0.6, 0, 0.02}, {0.25, 800, 0.42, 0.42, 0.02}, {0.5, 800, 0, 0.6, 0.02}, {0.75, 800, 0.15, 0.15, 0.02}};
    const auto expected = expectedOf(events, 1);
    // The device pans differently: its centre is 3 dB louder.
    auto other = events;
    other[1].left = other[1].right = 0.6;
    const auto c = esx::hw::compareRecording(expected, recording(other, 1, 48000, 0.3, 0.004, 0), 0.3);
    check(c.events.size() == 4, "four events");
    check(c.events[0].expectedRight < -150 && c.events[2].expectedLeft < -150, "silent side of a hard pan");
    check(c.events[0].recordedRight < -60, "silent side recorded as noise");
    const double centre = (c.events[1].recordedLeft - c.events[1].expectedLeft) - (c.events[0].recordedLeft - c.events[0].expectedLeft);
    check(near(centre, 3.1, 0.3), "centre difference " + std::to_string(centre));
    check(c.events[3].expectedLeft < c.events[1].expectedLeft - 8, "quieter hit");
}

void pitchAndSpectrum() {
    // Sustained notes one octave apart; the recording plays the last one sharp.
    const std::vector<Event> events{{0, 130.81, 0.5, 0.5, 0.5}, {0.6, 261.63, 0.5, 0.5, 0.5}, {1.2, 523.25, 0.5, 0.5, 0.5}};
    const auto expected = expectedOf(events, 1.8);
    auto sharp = events;
    sharp[2].hz *= std::pow(2.0, 0.5 / 12);   // half a semitone
    const auto c = esx::hw::compareRecording(expected, recording(sharp, 1.8, 48000, 0.2, 0.01, -6), 0.2);
    check(c.events.size() == 3, "three notes " + std::to_string(c.events.size()));
    check(near(c.events[0].expectedPitch, 130.81, 0.3) && near(c.events[1].expectedPitch, 261.63, 0.5), "expected pitches");
    check(near(c.events[1].recordedPitch, 261.63, 0.5), "recorded pitch");
    const double cents = 1200 * std::log2(c.events[2].recordedPitch / c.events[2].expectedPitch);
    check(near(cents, 50, 3), "sharp note " + std::to_string(cents));
    check(c.events[0].expectedCentroid < c.events[1].expectedCentroid && c.events[1].expectedCentroid < c.events[2].expectedCentroid, "centroid rises");
    check(near(c.events[0].recordedCentroid / c.events[0].expectedCentroid, 1, 0.1), "same centroid");
    check(std::isnan(esx::hw::fundamental(std::vector<float>(8192, 0.f), 48000)), "silence has no pitch");
}

void heldLonger() {
    // The device holds each note four times longer than expected: the
    // alignment follows the attacks, not the loudness.
    auto expected = silence(2, 48000);
    auto rec = silence(2.6, 48000);
    for (double t : {0.0, 1.0}) {
        burst(expected, t, 220, 0.4, 0.4, 10, 0.2);
        burst(rec, 0.3 + 0.009 + t, 220, 0.4, 0.4, 10, 0.8);
    }
    const auto c = esx::hw::compareRecording(expected, rec, 0.3);
    check(near(c.latencyMs, 9, 0.2), "latency with longer notes " + std::to_string(c.latencyMs));
    check(c.events.size() == 2 && c.missing == 0, "both notes found");
    check(c.events[0].recordedDecayMs > 700 && c.events[0].expectedDecayMs < 250, "the longer note is measured as longer");
}

void decaySlopes() {
    // Exponential decays of 20 and 60 dB/s (decay constants 0.434 and 0.145 s)
    // and a held tone; the recording is 12 dB quieter, with noise.
    const double tau20 = 20 / (20 * std::log10(std::exp(1.0))) , tau60 = 60 / (20 * std::log10(std::exp(1.0)));
    auto expected = silence(6, 48000);
    burst(expected, 0, 300, 0.5, 0.5, 1 / tau20, 1.9);
    burst(expected, 2, 300, 0.5, 0.5, 1 / tau60, 1.9);
    burst(expected, 4, 300, 0.5, 0.5, 1000, 1.5);
    auto rec = silence(6.5, 48000);
    burst(rec, 0.2 + 0.01, 300, 0.125, 0.125, 1 / tau20, 1.9);
    burst(rec, 2.21, 300, 0.125, 0.125, 1 / tau60, 1.9);
    burst(rec, 4.21, 300, 0.125, 0.125, 1000, 1.5);
    std::mt19937 random(3);
    std::normal_distribution<float> n(0.f, 1e-4f);
    for (auto& v : rec.samples) v += n(random);
    const auto c = esx::hw::compareRecording(expected, rec, 0.2);
    check(c.events.size() == 3, "three notes");
    check(near(c.events[0].expectedDecayRate, 20, 0.3) && near(c.events[0].recordedDecayRate, 20, 0.5), "20 dB/s " + std::to_string(c.events[0].recordedDecayRate));
    check(near(c.events[1].expectedDecayRate, 60, 1) && near(c.events[1].recordedDecayRate, 60, 1.5), "60 dB/s " + std::to_string(c.events[1].recordedDecayRate));
    check(near(c.events[2].expectedDecayRate, 0, 0.1) && near(c.events[2].recordedDecayRate, 0, 0.3), "held tone");
}

void filterResponse() {
    // A 100 Hz saw, open and through a known response: one-pole-like
    // shape with -3 dB at 1 kHz and -12 dB/octave above, plus a +6 dB peak.
    const double f0 = 100;
    auto tone = [&](auto gain) {
        auto s = silence(1.5, 48000);
        for (int h = 1; h * f0 < 20000; ++h)
            for (std::size_t i = 0; i < s.frames(); ++i) {
                const double v = gain(h * f0) / h * 0.3 * std::sin(2 * M_PI * h * f0 * double(i) / 48000);
                s.samples[i * 2] += float(v);
                s.samples[i * 2 + 1] += float(v);
            }
        return s;
    };
    auto response = [](double hz) {
        const double x = hz / 1000;
        return 1 / std::sqrt(1 + x * x * x * x) * (1 + std::exp(-std::pow(std::log2(hz / 700), 2) * 8));   // second order, bump near 700 Hz
    };
    const auto open = esx::hw::harmonicLevels(tone([](double) { return 1.0; }), 0.2, 1.0, f0, 16000);
    const auto filtered = esx::hw::harmonicLevels(tone(response), 0.2, 1.0, f0, 16000);
    check(open.size() == filtered.size() && open.size() >= 150, "harmonics up to 16 kHz");
    std::vector<double> r(open.size());
    for (std::size_t i = 0; i < r.size(); ++i) r[i] = filtered[i] - open[i];
    check(near(r[0], 20 * std::log10(response(100)), 0.1) && near(r[49], 20 * std::log10(response(5000)), 0.3), "response read at the harmonics");
    const auto shape = esx::hw::lowPassShape(r, f0);
    double expectedCut = 0;
    for (double hz = 700; hz < 5000; hz += 1) if (20 * std::log10(response(hz)) < -3) { expectedCut = hz; break; }
    check(near(shape.cutoffHz, expectedCut, expectedCut * 0.03), "cutoff " + std::to_string(shape.cutoffHz) + " / " + std::to_string(expectedCut));
    check(near(shape.peakHz, 700, 1) && near(shape.peakDb, 20 * std::log10(response(700)), 0.2), "resonance peak");
    check(near(shape.slope, -12, 1.5), "slope " + std::to_string(shape.slope));
}

void missingAndMute() {
    const std::vector<Event> events{{0, 1000, 0.5, 0.5, 0.01}, {0.5, 1000, 0.5, 0.5, 0.01}};
    const auto expected = expectedOf(events, 1);
    const auto c = esx::hw::compareRecording(expected, recording({events[0]}, 1, 48000, 0.2, 0.005, 0), 0.2);
    check(c.events.size() == 2 && c.missing == 1 && std::isnan(c.events[1].shiftMs), "second hit missing");
    bool refused = false;
    try {
        esx::hw::compareRecording(expected, silence(2, 48000), 0.2);
    } catch (const std::exception&) {
        refused = true;
    }
    check(refused, "silent recording refused");
}
}  // namespace

int main() {
    try {
        timingAndGain();
        levelsAndPan();
        pitchAndSpectrum();
        heldLonger();
        decaySlopes();
        filterResponse();
        missingAndMute();
    } catch (const std::exception& e) {
        std::cerr << "FAIL after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
    std::cout << checks << " audio comparison checks passed\n";
    return 0;
}
