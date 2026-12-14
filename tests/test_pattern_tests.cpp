// Test patterns for the hardware comparison. Expected values are worked out
// here from tempo and step arithmetic and the TABLE5 encoding, not taken from
// the renderer.
#include "test_patterns.hpp"

#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>

namespace {
int checks = 0;
void check(bool value, const std::string& why) { ++checks; if (!value) throw std::runtime_error(why); }

int indexOf(const esx::Document& d, int number) {
    for (std::size_t i = 0; i < d.samples().size(); ++i) if (d.samples()[i].number == number) return int(i);
    throw std::runtime_error("sample not found");
}

// A blank library with three samples named like the factory ones.
esx::Document library() {
    auto d = esx::Document::blank(esx::LibraryFormat::Esx1);
    std::vector<std::int16_t> click(960, 0), sine(4800), saw(4800), strings(24000);
    for (int i = 0; i < 96; ++i) click[std::size_t(i)] = std::int16_t(30000 * (96 - i) / 96);
    for (std::size_t i = 0; i < sine.size(); ++i) sine[i] = std::int16_t(std::lround(20000 * std::sin(2 * M_PI * double(i) / 48)));
    for (std::size_t i = 0; i < saw.size(); ++i) saw[i] = std::int16_t(-20000 + 40000 * int(i % 96) / 96);
    const int c = d.importWav({48000, 1, click}, "Rim-3", 5), s = d.importWav({48000, 1, sine}, "SynSin", 6), w = d.importWav({48000, 1, saw}, "Saw", 7);
    for (std::size_t i = 0; i < strings.size(); ++i) strings[i] = std::int16_t(std::lround(12000 * std::sin(2 * M_PI * double(i) / 109)));
    const int t = d.importWav({48000, 1, strings}, "Strings", 8);
    if (c != 5 || s != 6 || w != 7 || t != 8) throw std::runtime_error("import failed");
    if (!d.setSampleLoop(std::size_t(indexOf(d, 6)), 0) || !d.setSampleLoop(std::size_t(indexOf(d, 7)), 0)) throw std::runtime_error("loop failed");
    return d;
}

double level(const std::vector<float>& a, std::size_t frame, int channel = -1) {
    return channel < 0 ? std::abs(a[frame * 2]) + std::abs(a[frame * 2 + 1]) : std::abs(a[frame * 2 + std::size_t(channel)]);
}

// Frames where sound starts after at least `gap` frames of silence.
std::vector<std::size_t> onsets(const std::vector<float>& a, std::size_t gap = 200) {
    std::vector<std::size_t> out;
    std::size_t quiet = gap;
    for (std::size_t f = 0; f < a.size() / 2; ++f) {
        if (level(a, f) > 1e-3) {
            if (quiet >= gap) out.push_back(f);
            quiet = 0;
        } else {
            ++quiet;
        }
    }
    return out;
}

double peak(const std::vector<float>& a, std::size_t from, std::size_t to, int channel) {
    double p = 0;
    for (std::size_t f = from; f < to && f < a.size() / 2; ++f) p = std::max(p, level(a, f, channel));
    return p;
}

// Zero crossings per second of the left channel between two frames.
double crossings(const std::vector<float>& a, std::size_t from, std::size_t to) {
    int n = 0;
    for (std::size_t f = from + 1; f < to; ++f) n += (a[(f - 1) * 2] < 0) != (a[f * 2] < 0);
    return n * 48000.0 / double(to - from);
}

double rms(const std::vector<float>& a, std::size_t from, std::size_t to) {
    double s = 0;
    for (std::size_t f = from; f < to; ++f) s += a[f * 2] * a[f * 2] + a[f * 2 + 1] * a[f * 2 + 1];
    return std::sqrt(s / double(2 * (to - from)));
}

// Mean absolute first difference over mean absolute value: higher = brighter.
double brightness(const std::vector<float>& a, std::size_t from, std::size_t to) {
    double d = 0, v = 0;
    for (std::size_t f = from + 1; f < to; ++f) { d += std::abs(a[f * 2] - a[(f - 1) * 2]); v += std::abs(a[f * 2]); }
    return d / v;
}

}  // namespace

int main() {
    try {
        const auto lib = library();
        const auto before = lib.serialize();
        const auto tests = esx::hw::makeTestPatterns(lib);
        check(lib.serialize() == before, "The library is not changed");
        std::map<std::string, const esx::hw::TestPattern*> by;
        std::set<std::string> codes;
        for (const auto& t : tests) {
            by[t.code] = &t;
            codes.insert(t.code);
            check(t.code.size() <= 8 && t.pattern.size() == 4280 && std::equal(t.code.begin(), t.code.end(), t.pattern.begin()), t.code + ": name in the pattern bytes");
            check(!t.what.empty() && !t.measure.empty() && t.rate == 48000, t.code + ": description");
            float top = 0;
            for (float v : t.expected) top = std::max(top, std::abs(v));
            check(top > 0.01f && top < 1.0f, t.code + ": expected audio is audible and not clipped");
        }
        check(tests.size() == 13 && codes.size() == 13, "Thirteen test patterns with distinct names");

        // TABLE5 tempo: bytes 8-9, integer in bits 15-7, tenths in bits 3-0.
        check(by["CLICK"]->pattern[8] == 0x3c && by["CLICK"]->pattern[9] == 0x00, "120.0 BPM stored as 3C 00");
        check(by["TEMPO"]->pattern[8] == 0x3d && by["TEMPO"]->pattern[9] == 0x84, "123.4 BPM stored as 3D 84");
        check(by["CLICK"]->pattern[10] == 0 && by["SWING62"]->pattern[10] == 12 && by["SWING75"]->pattern[10] == 25, "Swing byte 10: 0..25 = 50..75%");

        // CLICK: quarters at 120 BPM = 24000 frames apart, two passes.
        auto on = onsets(by["CLICK"]->expected);
        check(on.size() == 8, "CLICK: eight clicks in two passes");
        for (std::size_t k = 0; k < on.size(); ++k) check(on[k] == k * 24000, "CLICK: click on its quarter");
        check(std::abs(by["CLICK"]->cycleSeconds - 2.0) < 1e-9, "CLICK: one bar lasts 2 s");

        // TEMPO: sixteenths at 123.4 BPM.
        on = onsets(by["TEMPO"]->expected);
        const double step = 48000.0 * 60 / 123.4 / 4;
        check(on.size() == 32, "TEMPO: 32 clicks in two passes");
        bool grid = true;
        for (std::size_t k = 0; k < on.size(); ++k) grid &= std::abs(double(on[k]) - double(k) * step) <= 1;
        check(grid, "TEMPO: every click within one frame of the 123.4 BPM grid");

        // SWING: each pair of sixteenths split S:(100-S), so the second one
        // comes 2S/100 steps after the first.
        for (auto [code, swing] : {std::pair{"SWING62", 62}, std::pair{"SWING75", 75}}) {
            on = onsets(by[code]->expected);
            bool ok = on.size() == 32;
            for (std::size_t k = 0; ok && k < on.size(); ++k) {
                const double expected = k % 2 ? (double(k) - 1 + 2.0 * swing / 100) * 6000 : double(k) * 6000;
                ok &= std::abs(double(on[k]) - expected) <= 1;
            }
            check(ok, std::string(code) + ": off-beat sixteenths delayed by the swing");
        }

        // LIVELLI and ACCENTO: louder settings, louder clicks.
        const auto& lv = by["LIVELLI"]->expected;
        double last = 1e9;
        bool falling = true;
        for (int p = 0; p < 5; ++p) {
            const double v = peak(lv, std::size_t(p * 3) * 6000, std::size_t(p * 3) * 6000 + 1000, 0);
            falling &= v < last && v > 0;
            last = v;
        }
        check(falling, "LIVELLI: lower level, lower click");
        const auto& ac = by["ACCENTO"]->expected;
        check(peak(ac, 24000, 25000, 0) > peak(ac, 0, 1000, 0) * 1.05 && std::abs(peak(ac, 0, 1000, 0) - peak(ac, 48000, 49000, 0)) < 1e-6,
              "ACCENTO: accented clicks louder, plain ones equal");

        // PAN: from left to right.
        const auto& pn = by["PAN"]->expected;
        double prevLeft = 1e9, prevRight = -1;
        bool sweep = true;
        for (int p = 0; p < 5; ++p) {
            const auto at = std::size_t(p * 3) * 6000;
            const double l = peak(pn, at, at + 1000, 0), r = peak(pn, at, at + 1000, 1);
            sweep &= l <= prevLeft && r >= prevRight;
            prevLeft = l;
            prevRight = r;
        }
        const double cl = peak(pn, 36000, 37000, 0), cr = peak(pn, 36000, 37000, 1);
        check(sweep && std::abs(cl - cr) < 1e-6 && peak(pn, 0, 1000, 1) < peak(pn, 0, 1000, 0) * 0.1, "PAN: hard left, centre equal, moving right");

        // PITCH: C3, C4, C5 an octave apart.
        const auto& pt = by["PITCH"]->expected;
        const double f1 = crossings(pt, 2000, 20000), f2 = crossings(pt, 32000, 50000), f3 = crossings(pt, 62000, 80000);
        check(std::abs(f2 / f1 - 2) < 0.02 && std::abs(f3 / f2 - 2) < 0.02, "PITCH: notes an octave apart");

        // AMPEG: a longer EG Time decays more slowly.
        for (const char* code : {"AMPEG1", "AMPEG2"}) {
            const auto& eg = by[code]->expected;
            const double first = rms(eg, 24000, 30000) / rms(eg, 0, 2400), second = rms(eg, 96000 + 24000, 96000 + 30000) / rms(eg, 96000, 96000 + 2400);
            check(first < second, std::string(code) + ": the longer EG Time is louder after 0.5 s");
        }

        // FILTRO: a higher cutoff, a brighter sound; RISONAN: resonance changes the sound.
        const auto& ft = by["FILTRO"]->expected;
        check(brightness(ft, 4800, 30000) < brightness(ft, 48000 + 4800, 48000 + 30000), "FILTRO: cutoff 90 brighter than 40");
        const auto& rs = by["RISONAN"]->expected;
        check(std::abs(rms(rs, 4800, 30000) - rms(rs, 48000 + 4800, 48000 + 30000)) > 1e-3, "RISONAN: resonance changes the level");

        // DRUMTUNE: the 0.5 s sample plays once, at its rate (imported: no tuning).
        const auto& dt = by["DRUMTUNE"]->expected;
        check(peak(dt, 0, 23000, 0) > 0.01 && peak(dt, 24100, 48000, 0) == 0, "DRUMTUNE: one shot of 0.5 s");

        bool missing = false;
        try { esx::hw::makeTestPatterns(esx::Document::blank(esx::LibraryFormat::Esx1)); } catch (const std::exception& e) {
            missing = std::string(e.what()).find("Rim-3 SynSin Saw Strings") != std::string::npos;
        }
        check(missing, "A library without the samples is refused, naming them");
        std::cout << checks << " test pattern checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "After " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
