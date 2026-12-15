#include "test_patterns.hpp"

#include "pattern_playback.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <stdexcept>

namespace esx::hw {
namespace {

constexpr std::size_t slot = 255;   // working pattern on the copy
constexpr int drum1 = 0, keyboard1 = 9, keyboard2 = 10, accent = 15;
// Gate bytes (*T7-1): (gate + 1) / 4 steps up to 32 steps.
constexpr int gate4Steps = 15, gate7Steps = 27;

void require(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error("Pattern di prova: impostazione rifiutata (" + what + ").");
}

std::vector<float> render(const Document& d, int rate, int cycles, double& cycleSeconds) {
    auto p = PatternPlayback::prepare(d, slot, rate);
    cycleSeconds = p.cycleFrames / rate;
    const auto frames = std::size_t(std::ceil(p.cycleFrames * cycles));
    PatternRenderer r(std::move(p), true);
    std::vector<float> out(frames * 2), left(512), right(512);
    for (std::size_t at = 0; at < frames; at += 512) {
        const auto n = std::min<std::size_t>(512, frames - at);
        r.render(left.data(), right.data(), n);
        for (std::size_t i = 0; i < n; ++i) {
            out[(at + i) * 2] = left[i];
            out[(at + i) * 2 + 1] = right[i];
        }
    }
    return out;
}

}  // namespace

TestSamples findTestSamples(const Document& library) {
    TestSamples found;
    for (const auto& s : library.samples()) {
        if (s.channels != 1) continue;
        if (s.name == "Rim-3") found.click = s.number;
        else if (s.name == "SynSin") found.sine = s.number;
        else if (s.name == "Saw") found.saw = s.number;
        else if (s.name == "Strings") found.strings = s.number;
    }
    std::string missing;
    if (found.click < 0) missing += " Rim-3";
    if (found.sine < 0) missing += " SynSin";
    if (found.saw < 0) missing += " Saw";
    if (found.strings < 0) missing += " Strings";
    if (!missing.empty()) throw std::runtime_error("Mancano nella libreria i campioni mono:" + missing + ".");
    return found;
}

std::vector<TestPattern> makeTestPatterns(const Document& library, int rate, int cycles) {
    const auto samples = findTestSamples(library);
    auto d = Document::parse(library.serialize());
    std::vector<TestPattern> out;

    auto build = [&](const std::string& code, int tenthsBpm, const std::string& what, const std::string& measure,
                     const std::function<void()>& setup) {
        // Always reset: a pattern recognised as Init may still hold steps
        // past its length (factory D.64 has 32 in Drum 1). false = no change.
        d.resetPattern(slot);
        if (d.patterns()[slot].name != code) require(d.renamePattern(slot, code), "nome");
        if (std::lround(d.patterns()[slot].tempo * 10) != tenthsBpm) require(d.setPatternTempo(slot, tenthsBpm), "tempo");
        setup();
        TestPattern t{code, what, measure, {}, {}, rate, 0};
        const auto bytes = d.serialize();
        const auto start = bytes.begin() + 0x200 + std::ptrdiff_t(slot * 4280);
        t.pattern.assign(start, start + 4280);
        t.expected = render(d, rate, cycles, t.cycleSeconds);
        out.push_back(std::move(t));
    };
    // Setters report whether something changed: a value already there is fine.
    auto param = [&](int part, PartParameter parameter, int value, const char* what) {
        if (d.patternPartParameter(slot, part, parameter) != value) require(d.setPatternPartParameter(slot, part, parameter, value), what);
    };
    auto drum = [&](int part, int sample, std::vector<int> steps, int level, int pan = 64) {
        require(d.setPatternSample(slot, part, sample), "campione");
        param(part, PartParameter::Level, level, "livello");
        param(part, PartParameter::Pan, pan, "pan");
        PatternSteps on;
        for (int s : steps) on[std::size_t(s)] = true;
        if (d.patternSteps(slot, part) != on) require(d.setPatternSteps(slot, part, on), "step");
    };
    // A held Keyboard note: Amp EG as in Init (Gate, EG Time 64) unless
    // `eg` gives an EG Time, with Amp EG on EG (`decay`) or on Gate.
    auto note = [&](int part, int sample, int step, int key, int gate, int eg = -1, bool decay = true) {
        require(d.setPatternSample(slot, part, sample), "campione");
        param(part, PartParameter::Level, 127, "livello");
        if (eg >= 0) {
            param(part, PartParameter::AmpEg, decay ? 1 : 0, "Amp EG");
            param(part, PartParameter::EgTime, eg, "EG Time");
        }
        require(d.editPatternSteps(slot, part, {PatternStepEdit{step, true, key, gate}}), "nota");
    };
    const std::vector<int> quarters{0, 4, 8, 12}, all{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}, five{0, 3, 6, 9, 12};

    build("CLICK", 1200, "Drum 1 Rim-3 livello 127 sugli step 1, 5, 9, 13; 120 BPM.",
          "Ritardo fra start MIDI e primo click; distanza fra i click (atteso 0,5 s).",
          [&] { drum(drum1, samples.click, quarters, 127); });
    build("TEMPO", 1234, "Drum 1 Rim-3 livello 127 su tutti i 16 step; 123,4 BPM.",
          "Distanza fra gli step (attesa 60 / 123,4 / 4 = 0,1216 s) e deriva su più giri.",
          [&] { drum(drum1, samples.click, all, 127); });
    build("SWING62", 1200, "Come TEMPO a 120 BPM con Swing 62%.",
          "Ritardo degli step pari rispetto alla griglia diritta.",
          [&] {
              drum(drum1, samples.click, all, 127);
              require(d.setPatternParameter(slot, PatternParameter::Swing, 62), "swing");
          });
    build("SWING75", 1200, "Come TEMPO a 120 BPM con Swing 75%.",
          "Ritardo degli step pari rispetto alla griglia diritta.",
          [&] {
              drum(drum1, samples.click, all, 127);
              require(d.setPatternParameter(slot, PatternParameter::Swing, 75), "swing");
          });
    build("LIVELLI", 1200, "Drum 1-5 Rim-3 con livello 127, 100, 75, 50, 25 sugli step 1, 4, 7, 10, 13.",
          "Picco di ogni click rispetto al primo: curva del livello.",
          [&] {
              const int levels[5] = {127, 100, 75, 50, 25};
              for (int p = 0; p < 5; ++p) drum(drum1 + p, samples.click, {five[std::size_t(p)]}, levels[p]);
          });
    build("ACCENTO", 1200, "Drum 1 Rim-3 livello 100 sugli step 1, 5, 9, 13; Accent livello 127 attivo solo sugli step 5 e 13 (nel pattern Init è attivo su tutti).",
          "Picco dei click accentati rispetto agli altri.",
          [&] {
              drum(drum1, samples.click, quarters, 100);
              param(accent, PartParameter::Level, 127, "livello accento");
              // Init has every Accent step on (all hits strong): keep only 5 and 13.
              PatternSteps strong;
              strong[4] = strong[12] = true;
              if (d.patternSteps(slot, accent) != strong) require(d.setPatternSteps(slot, accent, strong), "accento");
          });
    build("PAN", 1200, "Drum 1-5 Rim-3 livello 127 con Pan 0, 32, 64, 96, 127 sugli step 1, 4, 7, 10, 13.",
          "Livello di ogni click a sinistra e a destra: legge del panorama.",
          [&] {
              const int pans[5] = {0, 32, 64, 96, 127};
              for (int p = 0; p < 5; ++p) drum(drum1 + p, samples.click, {five[std::size_t(p)]}, 127, pans[p]);
          });
    build("PITCH", 1200, "Keyboard 1 SynSin, note C3, C4, C5 sugli step 1, 6, 11, gate 4 step.",
          "Frequenza di ogni nota: intonazione del campione e passo delle note.",
          [&] {
              note(keyboard1, samples.sine, 0, 48, gate4Steps);
              require(d.editPatternSteps(slot, keyboard1, {PatternStepEdit{5, true, 60, gate4Steps}, PatternStepEdit{10, true, 72, gate4Steps}}), "note");
          });
    build("AMPEG1", 600, "Keyboard 1 SynSin Amp EG EG Time 32 sullo step 1, Keyboard 2 EG Time 96 sullo step 9; C4, gate 7 step; 60 BPM.",
          "Inviluppo di ampiezza: tempo per scendere di 20 e 40 dB.",
          [&] {
              note(keyboard1, samples.sine, 0, 60, gate7Steps, 32);
              note(keyboard2, samples.sine, 8, 60, gate7Steps, 96);
          });
    // Not 127: on the ESX-1 a note with Amp EG on EG and EG Time 127 never
    // decays, not even after Stop, and would sound into the next test.
    build("AMPEG2", 600, "Come AMPEG1 con EG Time 64 e 126.",
          "Inviluppo di ampiezza: tempo per scendere di 20 e 40 dB.",
          [&] {
              note(keyboard1, samples.sine, 0, 60, gate7Steps, 64);
              note(keyboard2, samples.sine, 8, 60, gate7Steps, 126);
          });
    build("FILTRO", 1200, "Keyboard 1 Saw LPF Cutoff 40 sullo step 1, Keyboard 2 Saw LPF Cutoff 90 sullo step 9; C3, gate 7 step.",
          "Spettro della parte sostenuta: frequenza di taglio per i due valori.",
          [&] {
              note(keyboard1, samples.saw, 0, 48, gate7Steps);
              note(keyboard2, samples.saw, 8, 48, gate7Steps);
              param(keyboard1, PartParameter::Cutoff, 40, "cutoff");
              param(keyboard2, PartParameter::Cutoff, 90, "cutoff");
          });
    build("RISONAN", 1200, "Keyboard 1 Saw LPF Cutoff 64 Resonance 0 sullo step 1, Keyboard 2 Cutoff 64 Resonance 110 sullo step 9; C3, gate 7 step.",
          "Spettro: altezza del picco di risonanza.",
          [&] {
              note(keyboard1, samples.saw, 0, 48, gate7Steps);
              note(keyboard2, samples.saw, 8, 48, gate7Steps);
              for (int p : {keyboard1, keyboard2}) param(p, PartParameter::Cutoff, 64, "cutoff");
              param(keyboard2, PartParameter::Resonance, 110, "risonanza");
          });
    build("DRUMTUNE", 600, "Drum 1 Strings livello 127 sullo step 1; 60 BPM.",
          "Durata e altezza di un campione intonato suonato da una parte Drum: dice se l'intonazione del campione vale anche per le Drum "
          "(Strings di fabbrica: 0,79 s alla sua frequenza di campionamento, circa 2 s e 16,6 semitoni sotto con l'intonazione).",
          [&] { drum(drum1, samples.strings, {0}, 127); });
    // Amp EG on Gate: the manual (p.48) says the sound stops after EG Time;
    // on the ESX-1 an Init note (EG Time 64) lasted its whole gate.
    build("GATEKB1", 600, "Keyboard 1 SynSin Amp EG Gate EG Time 0 sullo step 1, Keyboard 2 Gate EG Time 32 sullo step 9; C4, gate 7 step (1,75 s); 60 BPM.",
          "Durata delle note: tutto il gate o l'EG Time.",
          [&] {
              note(keyboard1, samples.sine, 0, 60, gate7Steps, 0, false);
              note(keyboard2, samples.sine, 8, 60, gate7Steps, 32, false);
          });
    build("GATEKB2", 600, "Come GATEKB1 con EG Time 64 e 96.",
          "Durata delle note: tutto il gate o l'EG Time.",
          [&] {
              note(keyboard1, samples.sine, 0, 60, gate7Steps, 64, false);
              note(keyboard2, samples.sine, 8, 60, gate7Steps, 96, false);
          });
    build("GATEDR", 600, "Drum 1 Strings Amp EG Gate EG Time 32 sullo step 1, Drum 2 Strings Gate EG Time 64 sullo step 9; 60 BPM.",
          "Durata del suono di una Drum (senza gate) con Amp EG Gate: dove l'EG Time lo interrompe.",
          [&] {
              drum(drum1, samples.strings, {0}, 127);
              drum(drum1 + 1, samples.strings, {8}, 127);
              param(drum1, PartParameter::EgTime, 32, "EG Time");
              param(drum1 + 1, PartParameter::EgTime, 64, "EG Time");
              for (int p : {drum1, drum1 + 1}) param(p, PartParameter::AmpEg, 0, "Amp EG");
          });
    auto drumGate = [&](int first, int second) {
        return [&, first, second] {
            drum(drum1, samples.strings, {0}, 127);
            drum(drum1 + 1, samples.strings, {8}, 127);
            param(drum1, PartParameter::EgTime, first, "EG Time");
            param(drum1 + 1, PartParameter::EgTime, second, "EG Time");
            for (int p : {drum1, drum1 + 1}) param(p, PartParameter::AmpEg, 0, "Amp EG");
        };
    };
    build("GATEDR2", 500, "Come GATEDR con EG Time 0 e 96, a 50 BPM.", "Durata del suono di una Drum con Amp EG Gate.", drumGate(0, 96));
    build("GATEDR3", 500, "Come GATEDR con EG Time 127 e 80, a 50 BPM.", "Durata del suono di una Drum con Amp EG Gate.", drumGate(127, 80));
    // Amp EG on EG: decay rates for the EG Time curve. C5 (a short period
    // for 5 ms levels); two notes at 60 BPM, or one at 30 BPM for the slow
    // ones so their tails don't overlap the next note.
    const int c5 = 72;
    for (const auto& pair : {std::pair{0, 8}, std::pair{16, 24}, std::pair{40, 48}, std::pair{56, 72}, std::pair{80, 88}, std::pair{104, 112}}) {
        const int first = pair.first, second = pair.second;
        char code[16];
        std::snprintf(code, sizeof code, "EG%03d-%02d", first, second % 100);
        build(code, 600, "Keyboard 1 SynSin Amp EG EG Time " + std::to_string(first) + " sullo step 1, Keyboard 2 EG Time " + std::to_string(second) +
                             " sullo step 9; C5, gate 7 step; 60 BPM.",
              "Velocità del decadimento (dB/s) per la curva dell'EG Time.",
              [&, first, second] {
                  note(keyboard1, samples.sine, 0, c5, gate7Steps, first);
                  note(keyboard2, samples.sine, 8, c5, gate7Steps, second);
              });
    }
    for (int eg : {116, 120, 124}) {
        build("EG" + std::to_string(eg), 300, "Keyboard 1 SynSin Amp EG EG Time " + std::to_string(eg) + " sullo step 1; C5, gate 7 step; 30 BPM.",
              "Velocità del decadimento (dB/s) per la curva dell'EG Time.",
              [&, eg] { note(keyboard1, samples.sine, 0, c5, gate7Steps, eg); });
    }
    // Checks of the EG Time curve at values it was not built from, and on
    // Drum parts (the curve was measured on Keyboards).
    build("EGCHK1", 600, "Keyboard 1 SynSin Amp EG EG Time 36 sullo step 1, Keyboard 2 EG Time 100 sullo step 9; C5, gate 7 step; 60 BPM.",
          "Verifica della curva dell'EG Time fra i punti misurati.",
          [&] {
              note(keyboard1, samples.sine, 0, c5, gate7Steps, 36);
              note(keyboard2, samples.sine, 8, c5, gate7Steps, 100);
          });
    build("EGCHK2", 300, "Keyboard 1 SynSin Amp EG EG Time 122 sullo step 1; C5, gate 7 step; 30 BPM.",
          "Verifica della curva dell'EG Time fra i punti misurati.",
          [&] { note(keyboard1, samples.sine, 0, c5, gate7Steps, 122); });
    build("EGCHK3", 600, "Drum 1 Strings Amp EG EG Time 48 sullo step 1, Drum 2 Strings EG Time 80 sullo step 9; 60 BPM.",
          "Curva dell'EG Time sulle Drum.",
          [&] {
              drum(drum1, samples.strings, {0}, 127);
              drum(drum1 + 1, samples.strings, {8}, 127);
              param(drum1, PartParameter::EgTime, 48, "EG Time");
              param(drum1 + 1, PartParameter::EgTime, 80, "EG Time");
              for (int p : {drum1, drum1 + 1}) param(p, PartParameter::AmpEg, 1, "Amp EG");
          });
    // Filter responses: Saw at C2 (harmonics every 65.4 Hz), two notes at
    // 60 BPM (steps 1 and 9) held 1.75 s, compared harmonic by harmonic
    // with the open filter (FLTREF, first note). Type 0..3 = LPF/HPF/BPF/BPF+.
    auto filtered = [&](int part, int step, int type, int cutoff, int resonance) {
        note(part, samples.saw, step, 36, gate7Steps);
        param(part, PartParameter::FilterType, type, "tipo di filtro");
        param(part, PartParameter::Cutoff, cutoff, "cutoff");
        param(part, PartParameter::Resonance, resonance, "risonanza");
    };
    struct Filter { const char* code; int type1, cutoff1, res1, type2, cutoff2, res2; };
    static const char* types[] = {"LPF", "HPF", "BPF", "BPF+"};
    for (const auto& f : {Filter{"FLTREF", 0, 127, 0, 0, 0, 0}, Filter{"FLT16-32", 0, 16, 0, 0, 32, 0}, Filter{"FLT48-64", 0, 48, 0, 0, 64, 0},
                          Filter{"FLT80-96", 0, 80, 0, 0, 96, 0}, Filter{"FLT104", 0, 104, 0, 0, 116, 0}, Filter{"RES0-40", 0, 64, 0, 0, 64, 40},
                          Filter{"RES80-27", 0, 64, 80, 0, 64, 127}, Filter{"RESC3296", 0, 32, 110, 0, 96, 110}, Filter{"FTYPE1", 1, 64, 0, 2, 64, 0},
                          Filter{"FTYPE2", 3, 64, 0, 1, 96, 0},
                          Filter{"FLT4-8", 0, 4, 0, 0, 8, 0}, Filter{"FLT24-40", 0, 24, 0, 0, 40, 0}, Filter{"FLT56-72", 0, 56, 0, 0, 72, 0},
                          Filter{"FLT88-12", 0, 88, 0, 0, 112, 0}, Filter{"RES20-60", 0, 64, 20, 0, 64, 60}, Filter{"RES100", 0, 64, 100, 0, 64, 120},
                          Filter{"RESC1648", 0, 16, 110, 0, 48, 110}, Filter{"RESC8012", 0, 80, 110, 0, 112, 110}, Filter{"RES127C", 0, 32, 127, 0, 96, 127},
                          Filter{"FTYPE3", 1, 32, 0, 2, 32, 0}, Filter{"FTYPE4", 3, 32, 0, 3, 96, 0}, Filter{"FTYPE5", 1, 64, 80, 2, 64, 80},
                          Filter{"FTYPE6", 2, 96, 0, 1, 48, 0}, Filter{"FLT120-6", 0, 120, 0, 0, 126, 0}, Filter{"FLT124", 0, 124, 0, 0, 127, 100}}) {
        std::string what = "Keyboard 1 Saw C2 " + std::string(types[f.type1]) + " Cutoff " + std::to_string(f.cutoff1) + " Resonance " + std::to_string(f.res1) +
                           " sullo step 1, Keyboard 2 Saw C2 " + types[f.type2] + " Cutoff " + std::to_string(f.cutoff2) + " Resonance " + std::to_string(f.res2) +
                           " sullo step 9; gate 7 step; 60 BPM.";
        build(f.code, 600, what, "Risposta del filtro armonica per armonica, rispetto al filtro aperto (FLTREF).", [&, f] {
            filtered(keyboard1, 0, f.type1, f.cutoff1, f.res1);
            filtered(keyboard2, 8, f.type2, f.cutoff2, f.res2);
        });
    }
    // Mixer, second round: level, Accent at several levels against a part
    // without accent, pan between the measured points.
    build("LIVELLI2", 1200, "Drum 1-5 Rim-3 con livello 127, 112, 88, 64, 36 sugli step 1, 4, 7, 10, 13.",
          "Picco di ogni click rispetto al primo: curva del livello.",
          [&] {
              const int levels[5] = {127, 112, 88, 64, 36};
              for (int p = 0; p < 5; ++p) drum(drum1 + p, samples.click, {five[std::size_t(p)]}, levels[p]);
          });
    for (int level : {0, 32, 64, 96, 127}) {
        char code[16];
        std::snprintf(code, sizeof code, "ACC%03d", level);
        build(code, 1200,
              "Rim-3 livello 100: Drum 1 senza accento sugli step 1 e 9, Drum 2 con accento sugli step 5 e 13; Accent livello " + std::to_string(level) +
                  " attivo solo sullo step 13.",
              "Livello dei colpi non accentati (step 5) e accentati (step 13) rispetto alla parte senza accento.",
              [&, level] {
                  drum(drum1, samples.click, {0, 8}, 100);
                  drum(drum1 + 1, samples.click, {4, 12}, 100);
                  if (d.patternPartFlag(slot, PatternPartFlag::Accent, drum1)) require(d.setPatternPartFlag(slot, PatternPartFlag::Accent, drum1, false), "accento");
                  if (!d.patternPartFlag(slot, PatternPartFlag::Accent, drum1 + 1)) require(d.setPatternPartFlag(slot, PatternPartFlag::Accent, drum1 + 1, true), "accento");
                  param(accent, PartParameter::Level, level, "livello accento");
                  PatternSteps strong;
                  strong[12] = true;
                  if (d.patternSteps(slot, accent) != strong) require(d.setPatternSteps(slot, accent, strong), "accento");
              });
    }
    build("ACCREF", 1200, "Rim-3 livello 100: Drum 1 senza accento sugli step 1 e 9, Drum 2 senza accento sugli step 5 e 13; Accent livello 127 attivo solo sullo step 13.",
          "Differenza fra le due parti senza accento: riferimento per le prove ACC.",
          [&] {
              drum(drum1, samples.click, {0, 8}, 100);
              drum(drum1 + 1, samples.click, {4, 12}, 100);
              for (int p : {drum1, drum1 + 1})
                  if (d.patternPartFlag(slot, PatternPartFlag::Accent, p)) require(d.setPatternPartFlag(slot, PatternPartFlag::Accent, p, false), "accento");
              param(accent, PartParameter::Level, 127, "livello accento");
              PatternSteps strong;
              strong[12] = true;
              if (d.patternSteps(slot, accent) != strong) require(d.setPatternSteps(slot, accent, strong), "accento");
          });
    int panTest = 2;
    for (const auto& pans : {std::array<int, 3>{16, 48, 112}, std::array<int, 3>{8, 24, 40}, std::array<int, 3>{56, 72, 88}, std::array<int, 3>{104, 120, 64}}) {
        char code[16];
        std::snprintf(code, sizeof code, "PAN%d", panTest++);
        build(code, 1200,
              "Drum 1-5 Rim-3 livello 127 con Pan 0, " + std::to_string(pans[0]) + ", " + std::to_string(pans[1]) + ", " + std::to_string(pans[2]) +
                  ", 127 sugli step 1, 4, 7, 10, 13.",
              "Livello di ogni click a sinistra e a destra rispetto ai click tutto a sinistra e tutto a destra: legge del panorama.",
              [&, pans] {
                  const int all[5] = {0, pans[0], pans[1], pans[2], 127};
                  for (int p = 0; p < 5; ++p) drum(drum1 + p, samples.click, {five[std::size_t(p)]}, 127, all[p]);
              });
    }
    // Filter EG: Saw C2 through the LPF without resonance, Amp EG on Gate
    // (a Keyboard note keeps its level for its whole gate whatever the EG
    // Time), so only the cutoff moves. EG Int -63..63 (stored 1..127).
    // Depth with EG Time 127, the slowest (the offset at its largest for
    // the whole note if it holds), then the decay at several EG Times.
    struct FilterEg { int cutoff, egInt, egTime; bool decay = false; int key = 36; };
    auto filterEg = [&](int part, int step, const FilterEg& f) {
        note(part, samples.saw, step, f.key, gate7Steps, f.egTime, f.decay);
        param(part, PartParameter::FilterType, 0, "tipo di filtro");
        param(part, PartParameter::Cutoff, f.cutoff, "cutoff");
        param(part, PartParameter::Resonance, 0, "risonanza");
        param(part, PartParameter::EgIntensity, f.egInt + 64, "EG Int");
    };
    auto describe = [](const char* part, const FilterEg& f) {
        return std::string(part) + " Saw " + (f.key == 36 ? "C2" : "C4") + " LPF Cutoff " + std::to_string(f.cutoff) + " EG Int " + (f.egInt > 0 ? "+" : "") + std::to_string(f.egInt) +
               " EG Time " + std::to_string(f.egTime) + " Amp EG " + (f.decay ? "EG" : "Gate");
    };
    struct FilterEgTest { const char* code; FilterEg first, second; const char* measure; };
    auto filterEgTest = [&](const FilterEgTest& t) {
        build(t.code, 600, describe("Keyboard 1", t.first) + " sullo step 1, " + describe("Keyboard 2", t.second) + " sullo step 9; gate 7 step; 60 BPM.", t.measure,
              [&, t] {
                  filterEg(keyboard1, 0, t.first);
                  filterEg(keyboard2, 8, t.second);
              });
    };
    const char* depth = "Taglio del filtro nel tempo (dallo spettro della Saw): di quanto l'EG Int lo sposta.";
    const char* decay = "Taglio del filtro nel tempo (dallo spettro della Saw): forma e durata del ritorno al Cutoff.";
    for (const auto& t : {FilterEgTest{"FEGD1", {16, 16, 127}, {16, 32, 127}, depth}, FilterEgTest{"FEGD2", {16, 48, 127}, {16, 63, 127}, depth},
                          FilterEgTest{"FEGD3", {112, -16, 127}, {112, -32, 127}, depth}, FilterEgTest{"FEGD4", {112, -48, 127}, {112, -63, 127}, depth},
                          FilterEgTest{"FEGD5", {64, 8, 127}, {64, -8, 127}, depth}, FilterEgTest{"FEGD6", {40, 32, 127}, {0, 32, 127}, depth},
                          FilterEgTest{"FEGT1", {16, 48, 0}, {16, 48, 16}, decay}, FilterEgTest{"FEGT2", {16, 48, 32}, {16, 48, 48}, decay},
                          FilterEgTest{"FEGT3", {16, 48, 64}, {16, 48, 80}, decay}, FilterEgTest{"FEGT4", {16, 48, 96}, {16, 48, 112}, decay},
                          FilterEgTest{"FEGT5", {16, 48, 24}, {16, 48, 56}, decay}, FilterEgTest{"FEGNEG", {112, -48, 32}, {112, -48, 64}, decay},
                          FilterEgTest{"FEGAMP", {16, 48, 64, true}, {16, 48, 64}, "Taglio del filtro nel tempo con Amp EG su EG e su Gate: se l'Amp EG cambia il filter EG."}}) {
        filterEgTest(t);
    }
    // Second round: the EG Int curve where the cutoff is easy to read
    // (Cutoff 40, or 0 and 127 for the large values), and the fast EG
    // Times at C4, whose harmonics allow shorter analysis windows (FLTREF4
    // is the open filter at C4).
    const int c4 = 60;
    for (const auto& t : {FilterEgTest{"FEGD7", {40, 8, 127}, {40, 12, 127}, depth}, FilterEgTest{"FEGD8", {40, 20, 127}, {40, 24, 127}, depth},
                          FilterEgTest{"FEGD9", {40, 28, 127}, {40, 36, 127}, depth}, FilterEgTest{"FEGD10", {40, 40, 127}, {40, 44, 127}, depth},
                          FilterEgTest{"FEGD11", {0, 48, 127}, {0, 52, 127}, depth}, FilterEgTest{"FEGD12", {0, 56, 127}, {0, 60, 127}, depth},
                          FilterEgTest{"FEGD13", {0, 63, 127}, {127, -63, 127}, depth}, FilterEgTest{"FEGD14", {127, -56, 127}, {127, -48, 127}, depth},
                          FilterEgTest{"FLTREF4", {127, 0, 64, false, c4}, {127, 0, 64, false, c4}, "Spettro della Saw C4 a filtro aperto: riferimento per le prove FEGQ."},
                          FilterEgTest{"FEGQ1", {40, 48, 0, false, c4}, {40, 48, 8, false, c4}, decay}, FilterEgTest{"FEGQ2", {40, 48, 16, false, c4}, {40, 48, 24, false, c4}, decay},
                          FilterEgTest{"FEGQ3", {40, 48, 32, false, c4}, {40, 48, 40, false, c4}, decay}, FilterEgTest{"FEGQ4", {40, 48, 72, false, c4}, {40, 48, 88, false, c4}, decay},
                          FilterEgTest{"FEGQ5", {40, 48, 104, false, c4}, {40, 48, 120, false, c4}, decay}, FilterEgTest{"FEGQ6", {40, 48, 124, false, c4}, {40, 48, 126, false, c4}, decay},
                          FilterEgTest{"FEGAB", {40, 24, 64, false, c4}, {40, 63, 64, false, c4}, "Taglio del filtro nel tempo con EG Int +24 e +63 allo stesso EG Time: se la velocità del ritorno dipende dall'EG Int."}}) {
        filterEgTest(t);
    }
    return out;
}

}  // namespace esx::hw
