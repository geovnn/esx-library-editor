#include "audio_compare.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <stdexcept>

namespace esx::hw {
namespace {

constexpr double nan = std::numeric_limits<double>::quiet_NaN();

double dB(double amplitude) { return amplitude > 0 ? 20 * std::log10(amplitude) : -200; }

// Stereo at `rate`, linear interpolation: enough for levels, timing to a
// fraction of a sample and spectra well below Nyquist.
Signal stereoAt(const Signal& in, double rate) {
    if (in.channels < 1) throw std::runtime_error("Registrazione senza canali.");
    const auto frames = in.frames();
    auto at = [&](std::size_t frame, int channel) { return in.samples[frame * std::size_t(in.channels) + std::size_t(std::min(channel, in.channels - 1))]; };
    Signal out{{}, 2, rate};
    if (frames == 0) return out;
    const auto n = std::size_t(std::floor(double(frames - 1) * rate / in.rate)) + 1;
    out.samples.resize(n * 2);
    for (std::size_t i = 0; i < n; ++i) {
        const double pos = double(i) * in.rate / rate;
        const auto a = std::min(std::size_t(pos), frames - 1), b = std::min(a + 1, frames - 1);
        const double f = pos - double(a);
        for (int c = 0; c < 2; ++c) out.samples[i * 2 + std::size_t(c)] = float(at(a, c) * (1 - f) + at(b, c) * f);
    }
    return out;
}

std::vector<float> envelope(const Signal& s) {
    std::vector<float> e(s.frames());
    for (std::size_t i = 0; i < e.size(); ++i) e[i] = std::max(std::fabs(s.samples[i * 2]), std::fabs(s.samples[i * 2 + 1]));
    return e;
}

// Maximum of each `width`-sample block.
std::vector<float> blocks(const std::vector<float>& e, std::size_t width) {
    std::vector<float> out((e.size() + width - 1) / width, 0.f);
    for (std::size_t i = 0; i < e.size(); ++i) out[i / width] = std::max(out[i / width], e[i]);
    return out;
}

// First sample in [from, to) reaching a quarter of the largest value there:
// the onset, insensitive to level and to a slow start.
std::ptrdiff_t onsetIn(const std::vector<float>& e, std::ptrdiff_t from, std::ptrdiff_t to, float* peak = nullptr) {
    from = std::max<std::ptrdiff_t>(from, 0);
    to = std::min<std::ptrdiff_t>(to, std::ptrdiff_t(e.size()));
    if (from >= to) return -1;
    const float m = *std::max_element(e.begin() + from, e.begin() + to);
    if (peak) *peak = m;
    if (m <= 0) return -1;
    for (auto i = from; i < to; ++i)
        if (e[std::size_t(i)] >= 0.25f * m) return i;
    return -1;
}

void fft(std::vector<std::complex<double>>& a) {
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const auto w = std::polar(1.0, -2 * M_PI / double(len));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<double> v(1);
            for (std::size_t k = 0; k < len / 2; ++k, v *= w) {
                const auto x = a[i + k], y = a[i + k + len / 2] * v;
                a[i + k] = x + y;
                a[i + k + len / 2] = x - y;
            }
        }
    }
}

std::vector<float> monoSegment(const Signal& s, std::ptrdiff_t from, std::size_t length, double gain = 1) {
    std::vector<float> out(length, 0.f);
    for (std::size_t i = 0; i < length; ++i) {
        const auto f = from + std::ptrdiff_t(i);
        if (f < 0 || std::size_t(f) >= s.frames()) continue;
        out[i] = float((s.samples[std::size_t(f) * 2] + s.samples[std::size_t(f) * 2 + 1]) * 0.5 / gain);
    }
    return out;
}

// Time from `onset` until the 5 ms envelope, past its peak, falls 20 dB below it.
double decayMs(const std::vector<float>& e, std::ptrdiff_t onset, std::ptrdiff_t end, double rate) {
    const auto width = std::size_t(rate / 200);
    std::vector<float> f;
    for (auto i = onset; i < end; i += std::ptrdiff_t(width)) {
        float m = 0;
        for (auto j = i; j < std::min<std::ptrdiff_t>(i + std::ptrdiff_t(width), end); ++j)
            if (j >= 0 && std::size_t(j) < e.size()) m = std::max(m, e[std::size_t(j)]);
        f.push_back(m);
    }
    if (f.empty()) return nan;
    const auto peak = std::size_t(std::max_element(f.begin(), f.end()) - f.begin());
    for (std::size_t k = peak; k < f.size(); ++k)
        if (f[k] < 0.1f * f[peak]) return double(k * width) * 1000 / rate;
    return nan;
}

}  // namespace

double decayRate(const Signal& s, std::ptrdiff_t from, std::ptrdiff_t to, double noise) {
    const auto width = std::ptrdiff_t(s.rate / 200);   // 5 ms: fast decays need the resolution
    from = std::max<std::ptrdiff_t>(from, 0);
    to = std::min<std::ptrdiff_t>(to, std::ptrdiff_t(s.frames()));
    std::vector<double> level;
    for (auto i = from; i + width <= to; i += width) {
        double sum = 0;
        for (auto k = i; k < i + width; ++k)
            sum += (double(s.samples[std::size_t(k) * 2]) * s.samples[std::size_t(k) * 2] + double(s.samples[std::size_t(k) * 2 + 1]) * s.samples[std::size_t(k) * 2 + 1]) / 2;
        level.push_back(10 * std::log10(sum / double(width) + 1e-30));
    }
    if (level.size() < 10) return nan;
    const auto peak = std::size_t(std::max_element(level.begin(), level.end()) - level.begin());
    const double lower = std::max(level[peak] - 50, noise > 0 ? dB(noise) + 10 : -200.0);
    // From two frames past the peak (the end of the attack) while above
    // the floor.
    std::vector<std::pair<double, double>> points;
    for (std::size_t k = peak + 2; k < level.size() && level[k] >= lower; ++k) points.emplace_back(double(k) * 0.005, level[k]);
    if (points.size() < 5) return nan;
    double mx = 0, my = 0;
    for (const auto& [x, y] : points) { mx += x; my += y; }
    mx /= double(points.size());
    my /= double(points.size());
    double xy = 0, xx = 0;
    for (const auto& [x, y] : points) { xy += (x - mx) * (y - my); xx += (x - mx) * (x - mx); }
    return xx > 0 ? -xy / xx : nan;
}

std::vector<std::size_t> findOnsets(const Signal& s) {
    const auto e = envelope(s);
    const auto ms = std::max<std::size_t>(1, std::size_t(s.rate / 1000));
    const auto f = blocks(e, ms);
    if (f.empty()) return {};
    const float peak = *std::max_element(f.begin(), f.end());
    if (peak <= 0) return {};
    const float floor = peak * 0.01f;   // -40 dB
    std::vector<std::size_t> out;
    std::ptrdiff_t last = -1000;
    for (std::size_t k = 0; k < f.size(); ++k) {
        if (f[k] <= floor || std::ptrdiff_t(k) < last + 30) continue;
        float before = 0;
        for (std::size_t j = k >= 20 ? k - 20 : 0; j < k; ++j) before = std::max(before, f[j]);
        if (f[k] <= 4 * before) continue;   // not a 12 dB rise over the last 20 ms
        const auto at = onsetIn(e, std::ptrdiff_t((k - std::min<std::size_t>(k, 1)) * ms), std::ptrdiff_t((k + 10) * ms));
        if (at < 0) continue;
        out.push_back(std::size_t(at));
        last = std::ptrdiff_t(k);
    }
    return out;
}

double spectralCentroid(const std::vector<float>& mono, double rate) {
    std::size_t n = 1;
    while (n < mono.size()) n <<= 1;
    std::vector<std::complex<double>> a(n);
    for (std::size_t i = 0; i < mono.size(); ++i) a[i] = mono[i] * (0.5 - 0.5 * std::cos(2 * M_PI * double(i) / double(mono.size())));
    fft(a);
    // Power-weighted, ignoring bins 60 dB below the strongest: background
    // noise spread over the whole band would otherwise pull it upwards.
    double strongest = 0;
    for (std::size_t k = 1; k < n / 2; ++k) strongest = std::max(strongest, std::norm(a[k]));
    double weighted = 0, total = 0;
    for (std::size_t k = 1; k < n / 2; ++k) {
        const double hz = double(k) * rate / double(n);
        const double p = std::norm(a[k]);
        if (hz < 30 || hz > 16000 || p < strongest * 1e-6) continue;
        weighted += hz * p;
        total += p;
    }
    return total > 0 ? weighted / total : nan;
}

double fundamental(const std::vector<float>& x, double rate) {
    const auto minLag = std::size_t(rate / 2000), maxLag = std::size_t(rate / 40);
    if (x.size() < maxLag * 2) return nan;
    const std::size_t n = x.size() - maxLag;
    std::vector<double> r(maxLag + 2, 0);
    for (std::size_t lag = minLag; lag <= maxLag + 1; ++lag) {
        double xy = 0, xx = 0, yy = 0;
        for (std::size_t i = 0; i < n; ++i) {
            xy += double(x[i]) * x[i + lag];
            xx += double(x[i]) * x[i];
            yy += double(x[i + lag]) * x[i + lag];
        }
        r[lag] = xx > 0 && yy > 0 ? xy / std::sqrt(xx * yy) : 0;
    }
    const double best = *std::max_element(r.begin() + std::ptrdiff_t(minLag), r.end());
    if (best < 0.8) return nan;
    // The first strong peak is the period (later ones are its multiples).
    for (std::size_t lag = minLag + 1; lag <= maxLag; ++lag) {
        if (r[lag] < 0.9 * best || r[lag] < r[lag - 1] || r[lag] < r[lag + 1]) continue;
        const double a = r[lag - 1], b = r[lag], c = r[lag + 1];
        const double d = a - 2 * b + c;
        const double shift = d != 0 ? 0.5 * (a - c) / d : 0;
        return rate / (double(lag) + shift);
    }
    return nan;
}

std::vector<double> harmonicLevels(const Signal& s, double from, double seconds, double f0, double maxHz) {
    std::size_t n = 1;
    while (double(n) < seconds * s.rate) n <<= 1;
    n >>= 1;   // the largest power of two inside the stretch
    const auto first = std::ptrdiff_t(from * s.rate);
    std::vector<std::complex<double>> a(n);
    for (std::size_t i = 0; i < n; ++i) {
        const auto f = first + std::ptrdiff_t(i);
        double x = 0;
        if (f >= 0 && std::size_t(f) < s.frames())
            for (int c = 0; c < s.channels; ++c) x += s.samples[std::size_t(f) * std::size_t(s.channels) + std::size_t(c)] / double(s.channels);
        a[i] = x * (0.5 - 0.5 * std::cos(2 * M_PI * double(i) / double(n)));
    }
    fft(a);
    const double binHz = s.rate / double(n);
    auto magnitude = [&](double hz, double reach) {
        const auto centre = std::ptrdiff_t(std::llround(hz / binHz)), r = std::ptrdiff_t(std::ceil(reach / binHz));
        double m = 0;
        for (auto k = std::max<std::ptrdiff_t>(1, centre - r); k <= centre + r && std::size_t(k) < n / 2; ++k) m = std::max(m, std::abs(a[std::size_t(k)]));
        return m;
    };
    std::vector<double> out;
    for (int h = 1; h * f0 <= maxHz && h * f0 < s.rate / 2 - f0; ++h) {
        const double level = magnitude(h * f0, std::max({2 * binHz, f0 * 0.02, h * f0 * 0.002}));   // f0 known to ~3 cents
        const double between = std::max(magnitude((h + 0.5) * f0, f0 * 0.1), magnitude((h - 0.5) * f0, f0 * 0.1));
        out.push_back(level > 0 && level > between * std::pow(10.0, 0.5) ? 20 * std::log10(level) : nan);
    }
    return out;
}

FilterShape lowPassShape(const std::vector<double>& r, double f0) {
    FilterShape shape{nan, nan, nan, nan};
    std::size_t peak = r.size();
    for (std::size_t i = 0; i < r.size(); ++i)
        if (!std::isnan(r[i]) && (peak == r.size() || r[i] > r[peak])) peak = i;
    if (peak == r.size()) return shape;
    shape.peakDb = r[peak];
    shape.peakHz = double(peak + 1) * f0;
    // First fall below -3 dB after the peak, between valid harmonics.
    std::size_t last = peak;
    for (std::size_t i = peak + 1; i < r.size(); ++i) {
        if (std::isnan(r[i])) continue;
        if (r[i] < -3 && r[last] >= -3) {
            const double t = (r[last] + 3) / (r[last] - r[i]);
            shape.cutoffHz = f0 * std::exp(std::log(double(last + 1)) + t * (std::log(double(i + 1)) - std::log(double(last + 1))));
            break;
        }
        last = i;
    }
    double mx = 0, my = 0, count = 0;
    std::vector<std::pair<double, double>> points;
    for (std::size_t i = peak + 1; i < r.size(); ++i)
        if (!std::isnan(r[i]) && r[i] <= -6 && r[i] >= -40) points.emplace_back(std::log2(double(i + 1) * f0), r[i]);
    for (const auto& [x, y] : points) { mx += x; my += y; ++count; }
    if (count >= 3) {
        mx /= count;
        my /= count;
        double xy = 0, xx = 0;
        for (const auto& [x, y] : points) { xy += (x - mx) * (y - my); xx += (x - mx) * (x - mx); }
        if (xx > 0) shape.slope = xy / xx;
    }
    return shape;
}

Comparison compareRecording(const Signal& expectedIn, const Signal& recordedIn, double start, double maxLatency) {
    const double rate = expectedIn.rate;
    const auto expected = stereoAt(expectedIn, rate);
    const auto recorded = stereoAt(recordedIn, rate);
    const auto eE = envelope(expected), eR = envelope(recorded);
    Comparison c;
    if (eE.empty() || eR.empty()) throw std::runtime_error("Audio vuoto.");
    c.recordedPeakDb = dB(*std::max_element(eR.begin(), eR.end()));
    const auto origin = std::ptrdiff_t(std::llround(start * rate));
    // A hit must stand well above the noise before the start (or -60 dBFS).
    float threshold = 0.001f;
    double noiseRms = 0;
    {
        // On the recording as it is: resampling would smooth the noise.
        double sum = 0;
        const auto n = std::min(std::size_t(std::max(0.0, start * recordedIn.rate)) * std::size_t(recordedIn.channels), recordedIn.samples.size());
        for (std::size_t i = 0; i < n; ++i) sum += double(recordedIn.samples[i]) * recordedIn.samples[i];
        c.noiseDb = n > 0 ? dB(std::sqrt(sum / double(n))) : nan;
        if (n > 0) threshold = std::max(1e-5f, float(6 * std::sqrt(sum / double(n))));
        if (n > 0) noiseRms = std::sqrt(sum / double(n));
    }

    // Coarse latency: best match of the rises of the 1 ms envelopes, so
    // that notes held for different lengths don't pull the alignment.
    const auto ms = std::size_t(rate / 1000);
    const auto fE = blocks(eE, ms), fR = blocks(eR, ms);
    const auto originMs = origin / std::ptrdiff_t(ms);
    auto aligned = [&](std::ptrdiff_t lag, std::size_t k) {
        const auto j = originMs + lag + std::ptrdiff_t(k);
        return j >= 0 && std::size_t(j) < fR.size() ? double(fR[std::size_t(j)]) : 0.0;
    };
    auto rises = [](const std::vector<float>& f) {
        std::vector<float> out(f.size(), 0.f);
        for (std::size_t k = 0; k < f.size(); ++k) {
            float before = 0;
            for (std::size_t j = k >= 6 ? k - 6 : 0; j < k; ++j) before = std::max(before, f[j]);
            out[k] = std::max(0.f, f[k] - before);
        }
        return out;
    };
    const auto rE = rises(fE), rR = rises(fR);
    double bestScore = -1;
    std::ptrdiff_t lagMs = 0;
    for (std::ptrdiff_t lag = -20; lag <= std::ptrdiff_t(maxLatency * 1000); ++lag) {
        double xy = 0, yy = 0;
        for (std::size_t k = 0; k < rE.size(); ++k) {
            const auto j = originMs + lag + std::ptrdiff_t(k);
            const double y = j >= 0 && std::size_t(j) < rR.size() ? double(rR[std::size_t(j)]) : 0.0;
            xy += rE[k] * y;
            yy += y * y;
        }
        const double score = yy > 0 ? xy / std::sqrt(yy) : 0;
        if (score > bestScore) { bestScore = score; lagMs = lag; }
    }

    // Onsets: each expected one looked up near the coarse position.
    const auto onsets = findOnsets(expected);
    if (onsets.empty()) throw std::runtime_error("Nessun attacco nell'audio atteso.");
    std::vector<std::ptrdiff_t> found(onsets.size(), -1);
    std::vector<double> shifts;
    const auto msi = std::ptrdiff_t(ms);
    for (std::size_t i = 0; i < onsets.size(); ++i) {
        const auto o = std::ptrdiff_t(onsets[i]);
        float pe = 0, pr = 0;
        onsetIn(eE, o - msi, o + 10 * msi, &pe);
        const auto guess = o + origin + lagMs * msi;
        const auto at = onsetIn(eR, guess - 3 * msi, guess + 10 * msi, &pr);
        if (at < 0 || pr < threshold) continue;
        found[i] = at;
        shifts.push_back(double(at - origin - o));
    }
    if (shifts.empty()) throw std::runtime_error("Nessun attacco ritrovato nella registrazione: controlla collegamento audio e volume.");
    auto sorted = shifts;
    std::nth_element(sorted.begin(), sorted.begin() + std::ptrdiff_t(sorted.size() / 2), sorted.end());
    const double latency = sorted[sorted.size() / 2];
    c.latencyMs = latency * 1000 / rate;
    const auto lat = std::ptrdiff_t(std::llround(latency));

    // Overall gain over the aligned length, and the envelope correlation.
    {
        double se = 0, sr = 0;
        for (std::size_t i = 0; i < expected.frames(); ++i) {
            const auto j = std::ptrdiff_t(i) + origin + lat;
            if (j < 0 || std::size_t(j) >= recorded.frames()) continue;
            for (int ch = 0; ch < 2; ++ch) {
                se += double(expected.samples[i * 2 + std::size_t(ch)]) * expected.samples[i * 2 + std::size_t(ch)];
                sr += double(recorded.samples[std::size_t(j) * 2 + std::size_t(ch)]) * recorded.samples[std::size_t(j) * 2 + std::size_t(ch)];
            }
        }
        if (se <= 0 || sr <= 0) throw std::runtime_error("Registrazione muta nel tratto del pattern.");
        c.gainDb = 10 * std::log10(sr / se);
        const auto lagFrames = std::ptrdiff_t(std::llround(double(lat) / double(ms)));
        double mx = 0, my = 0;
        for (std::size_t k = 0; k < fE.size(); ++k) { mx += fE[k]; my += aligned(lagFrames, k); }
        mx /= double(fE.size());
        my /= double(fE.size());
        double xy = 0, xx = 0, yy = 0;
        for (std::size_t k = 0; k < fE.size(); ++k) {
            const double x = fE[k] - mx, y = aligned(lagFrames, k) - my;
            xy += x * y;
            xx += x * x;
            yy += y * y;
        }
        c.envelopeCorrelation = xx > 0 && yy > 0 ? xy / std::sqrt(xx * yy) : 0;
    }
    const double gain = std::pow(10.0, c.gainDb / 20);

    const auto twoSeconds = std::ptrdiff_t(2 * rate);
    for (std::size_t i = 0; i < onsets.size(); ++i) {
        EventComparison ev;
        const auto o = std::ptrdiff_t(onsets[i]);
        const auto next = i + 1 < onsets.size() ? std::ptrdiff_t(onsets[i + 1]) : std::ptrdiff_t(expected.frames());
        // The next event begins a little before its onset (a quarter of its
        // peak): stop 10 ms earlier.
        const auto end = std::max(o + msi, std::min(next - 10 * msi, o + twoSeconds));
        ev.time = double(o) / rate;
        auto peaks = [&](const Signal& s, std::ptrdiff_t from, std::ptrdiff_t length, double g, double& left, double& right) {
            float l = 0, r = 0;
            for (auto k = from; k < from + length; ++k) {
                if (k < 0 || std::size_t(k) >= s.frames()) continue;
                l = std::max(l, std::fabs(s.samples[std::size_t(k) * 2]));
                r = std::max(r, std::fabs(s.samples[std::size_t(k) * 2 + 1]));
            }
            left = dB(l / g);
            right = dB(r / g);
        };
        const auto length = end - o;
        const auto pitchLength = std::size_t(std::clamp<std::ptrdiff_t>(length - 20 * msi, 0, 8192));
        peaks(expected, o, length, 1, ev.expectedLeft, ev.expectedRight);
        ev.expectedDecayMs = decayMs(eE, o, end, rate);
        ev.expectedDecayRate = decayRate(expected, o, end, 0);
        // Spectrum of the sound, not of the background noise after it: a
        // short hit gets about 21 ms from its onset, a held sound 85 ms
        // past its attack.
        const bool shortHit = !std::isnan(ev.expectedDecayMs) && ev.expectedDecayMs < 40;
        const auto spectrumStart = shortHit ? 0 : 5 * msi;
        const auto spectrum = std::size_t(std::min<std::ptrdiff_t>(shortHit ? 1024 : 4096, std::max<std::ptrdiff_t>(256, length - spectrumStart)));
        ev.expectedCentroid = spectralCentroid(monoSegment(expected, o + spectrumStart, spectrum), rate);
        ev.expectedPitch = length > 20 * msi + std::ptrdiff_t(rate / 20) ? fundamental(monoSegment(expected, o + 20 * msi, pitchLength), rate) : nan;
        if (found[i] < 0) {
            ++c.missing;
            ev.shiftMs = ev.recordedLeft = ev.recordedRight = ev.recordedDecayMs = ev.recordedDecayRate = ev.recordedCentroid = ev.recordedPitch = nan;
        } else {
            const auto r = found[i];
            ev.shiftMs = double(r - origin - o - lat) * 1000 / rate;
            // Same window as the expected event, from the recorded onset.
            peaks(recorded, r, length, gain, ev.recordedLeft, ev.recordedRight);
            ev.recordedDecayMs = decayMs(eR, r, r + length, rate);
            ev.recordedDecayRate = decayRate(recorded, r, r + length, noiseRms);
            ev.recordedCentroid = spectralCentroid(monoSegment(recorded, r + spectrumStart, spectrum, gain), rate);
            ev.recordedPitch = length > 20 * msi + std::ptrdiff_t(rate / 20) ? fundamental(monoSegment(recorded, r + 20 * msi, pitchLength, gain), rate) : nan;
        }
        c.events.push_back(ev);
    }
    return c;
}

}  // namespace esx::hw
