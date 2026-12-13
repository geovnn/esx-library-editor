#include "sysex.hpp"

#include <algorithm>
#include <stdexcept>

namespace esx::hw {
namespace {

constexpr std::uint8_t korg = 0x42, esx1 = 0x71;

int argumentCount(Function function) {
    switch (function) {
    case Function::PatternRequest: case Function::Pattern: case Function::SongWriteRequest: return 1;
    case Function::PatternWriteRequest: return 2;
    default: return 0;
    }
}

bool carriesData(Function function) {
    switch (function) {
    case Function::CurrentPattern: case Function::Pattern: case Function::Global:
    case Function::CurrentSong: case Function::AllSong: return true;
    default: return false;
    }
}

bool known(std::uint8_t value) {
    switch (Function(value)) {
    case Function::CurrentPatternRequest: case Function::PatternRequest: case Function::CurrentSongRequest:
    case Function::AllSongRequest: case Function::GlobalRequest: case Function::PatternWriteRequest:
    case Function::SongWriteRequest: case Function::CurrentPattern: case Function::Pattern:
    case Function::Global: case Function::CurrentSong: case Function::AllSong:
    case Function::DataFormatError: case Function::DataLoadCompleted: case Function::DataLoadError:
    case Function::WriteCompleted: case Function::WriteError: return true;
    }
    return false;
}

void requireChannel(int channel) {
    if (channel < 0 || channel > 15) throw std::invalid_argument("Canale MIDI fuori da 1-16.");
}

std::size_t u16(const std::uint8_t* p) { return (std::size_t(p[0]) << 8) | p[1]; }

void requireFile(const Bytes& file, std::size_t end) {
    if (file.size() < end) throw std::runtime_error("File ESX troppo corto per i dati richiesti.");
}

void compareBytes(std::vector<Difference>& out, const std::string& area, const std::uint8_t* expected,
                  std::size_t expectedSize, const std::uint8_t* actual, std::size_t actualSize) {
    for (std::size_t i = 0; i < std::max(expectedSize, actualSize); ++i) {
        const int e = i < expectedSize ? expected[i] : -1, a = i < actualSize ? actual[i] : -1;
        if (e != a) out.push_back({area, i, e, a});
    }
}

}  // namespace

std::string functionName(Function function) {
    switch (function) {
    case Function::CurrentPatternRequest: return "richiesta pattern corrente";
    case Function::PatternRequest: return "richiesta banco pattern";
    case Function::CurrentSongRequest: return "richiesta song corrente";
    case Function::AllSongRequest: return "richiesta di tutte le song";
    case Function::GlobalRequest: return "richiesta impostazioni globali";
    case Function::PatternWriteRequest: return "richiesta di scrittura pattern";
    case Function::SongWriteRequest: return "richiesta di scrittura song";
    case Function::CurrentPattern: return "pattern corrente";
    case Function::Pattern: return "banco pattern";
    case Function::Global: return "impostazioni globali";
    case Function::CurrentSong: return "song corrente";
    case Function::AllSong: return "tutte le song";
    case Function::DataFormatError: return "errore di formato dei dati";
    case Function::DataLoadCompleted: return "caricamento completato";
    case Function::DataLoadError: return "errore di caricamento";
    case Function::WriteCompleted: return "scrittura completata";
    case Function::WriteError: return "errore di scrittura";
    }
    return "funzione sconosciuta";
}

std::size_t packedSize(std::size_t bytes) { return bytes / 7 * 8 + (bytes % 7 ? bytes % 7 + 1 : 0); }

Bytes pack7(const Bytes& data) {
    Bytes out;
    out.reserve(packedSize(data.size()));
    for (std::size_t group = 0; group < data.size(); group += 7) {
        const std::size_t n = std::min<std::size_t>(7, data.size() - group);
        std::uint8_t top = 0;
        for (std::size_t k = 0; k < n; ++k) top |= std::uint8_t((data[group + k] >> 7) << k);
        out.push_back(top);
        for (std::size_t k = 0; k < n; ++k) out.push_back(data[group + k] & 0x7f);
    }
    return out;
}

Bytes unpack7(const Bytes& midi) {
    if (std::any_of(midi.begin(), midi.end(), [](std::uint8_t b) { return b & 0x80; }))
        throw std::runtime_error("Dati esclusivi con un byte oltre 7 bit.");
    if (midi.size() % 8 == 1) throw std::runtime_error("Gruppo di dati esclusivi incompleto.");
    Bytes out;
    out.reserve(midi.size() / 8 * 7 + 7);
    for (std::size_t group = 0; group < midi.size(); group += 8) {
        const std::size_t n = std::min<std::size_t>(8, midi.size() - group) - 1;
        const std::uint8_t top = midi[group];
        for (std::size_t k = 0; k < n; ++k) out.push_back(std::uint8_t(midi[group + 1 + k] | (((top >> k) & 1) << 7)));
    }
    return out;
}

Bytes inquiryRequest(int channel) {
    if (channel != 0x7f) requireChannel(channel);
    return {0xf0, 0x7e, std::uint8_t(channel), 0x06, 0x01, 0xf7};
}

std::optional<Identity> parseInquiryReply(const Bytes& s) {
    if (s.size() != 15 || s[0] != 0xf0 || s[1] != 0x7e || s[3] != 0x06 || s[4] != 0x02 || s[5] != korg || s[14] != 0xf7)
        return std::nullopt;
    Identity id;
    id.channel = s[2] & 0x0f;
    id.family = s[6] | (s[7] << 7);
    id.member = s[8] | (s[9] << 7);
    id.minor = s[10] | (s[11] << 7);
    id.major = s[12] | (s[13] << 7);
    return id;
}

Bytes request(int channel, Function function, std::vector<int> arguments) {
    requireChannel(channel);
    if (carriesData(function)) throw std::invalid_argument("Una richiesta non porta dati.");
    if (int(arguments.size()) != argumentCount(function)) throw std::invalid_argument("Numero di argomenti errato per " + functionName(function) + ".");
    Bytes out{0xf0, korg, std::uint8_t(0x30 | channel), esx1, std::uint8_t(function)};
    for (int a : arguments) {
        if (a < 0 || a > 0x7f) throw std::invalid_argument("Argomento esclusivo oltre 7 bit.");
        out.push_back(std::uint8_t(a));
    }
    out.push_back(0xf7);
    return out;
}

Bytes dump(int channel, Function function, const Bytes& data, std::vector<int> arguments) {
    requireChannel(channel);
    if (!carriesData(function)) throw std::invalid_argument(functionName(function) + " non porta dati.");
    if (int(arguments.size()) != argumentCount(function)) throw std::invalid_argument("Numero di argomenti errato per " + functionName(function) + ".");
    Message check{channel, function, arguments, data};
    if (auto problem = sizeProblem(check); !problem.empty()) throw std::invalid_argument(problem);
    Bytes out{0xf0, korg, std::uint8_t(0x30 | channel), esx1, std::uint8_t(function)};
    for (int a : arguments) {
        if (a < 0 || a > 0x7f) throw std::invalid_argument("Argomento esclusivo oltre 7 bit.");
        out.push_back(std::uint8_t(a));
    }
    const auto packed = pack7(data);
    out.insert(out.end(), packed.begin(), packed.end());
    out.push_back(0xf7);
    return out;
}

std::optional<Message> parse(const Bytes& s) {
    if (s.size() < 6 || s[0] != 0xf0 || s[1] != korg || (s[2] & 0xf0) != 0x30 || s[3] != esx1) return std::nullopt;
    if (s.back() != 0xf7) throw std::runtime_error("Messaggio esclusivo senza fine (F7).");
    if (!known(s[4])) throw std::runtime_error("Funzione esclusiva ESX-1 sconosciuta: " + std::to_string(s[4]) + ".");
    Message m;
    m.channel = s[2] & 0x0f;
    m.function = Function(s[4]);
    const std::size_t args = std::size_t(argumentCount(m.function));
    if (s.size() < 6 + args) throw std::runtime_error("Messaggio " + functionName(m.function) + " troppo corto.");
    for (std::size_t i = 0; i < args; ++i) {
        if (s[5 + i] & 0x80) throw std::runtime_error("Argomento esclusivo oltre 7 bit.");
        m.arguments.push_back(s[5 + i]);
    }
    const Bytes body(s.begin() + 5 + std::ptrdiff_t(args), s.end() - 1);
    if (carriesData(m.function)) m.data = unpack7(body);
    else if (!body.empty()) throw std::runtime_error("Messaggio " + functionName(m.function) + " con dati inattesi.");
    return m;
}

std::size_t eventCount(const std::uint8_t* table) {
    std::size_t total = 0;
    for (std::size_t s = 0; s < songs; ++s) total += u16(table + s * songBytes + 14);
    return total;
}

std::string sizeProblem(const Message& m) {
    const auto want = [&](std::size_t n) -> std::string {
        return m.data.size() == n ? "" : functionName(m.function) + ": " + std::to_string(m.data.size()) + " byte invece di " + std::to_string(n) + ".";
    };
    switch (m.function) {
    case Function::Global: return want(globalBytes);
    case Function::CurrentPattern: return want(patternBytes);
    case Function::Pattern:
        if (m.arguments.empty() || m.arguments[0] > 3) return "Banco pattern fuori da A-D.";
        return want(bankBytes);
    case Function::CurrentSong: {
        if (m.data.size() < songBytes) return want(songBytes);
        const auto events = u16(m.data.data() + 14);
        if (events > maxEvents) return "Song corrente con più di 20000 eventi.";
        return want(songBytes + events * eventBytes);
    }
    case Function::AllSong: {
        if (m.data.size() < songs * songBytes) return want(songs * songBytes);
        const auto events = eventCount(m.data.data());
        if (events > maxEvents) return "Song con più di 20000 eventi in totale.";
        return want(songs * songBytes + events * eventBytes);
    }
    default: return m.data.empty() ? "" : functionName(m.function) + " non porta dati.";
    }
}

Bytes globalFromFile(const Bytes& file) {
    requireFile(file, fileGlobal + globalBytes);
    return Bytes(file.begin() + fileGlobal, file.begin() + fileGlobal + globalBytes);
}

Bytes bankFromFile(const Bytes& file, int bank) {
    if (bank < 0 || bank > 3) throw std::invalid_argument("Banco pattern fuori da A-D.");
    const std::size_t start = filePatterns + std::size_t(bank) * bankBytes;
    requireFile(file, start + bankBytes);
    return Bytes(file.begin() + std::ptrdiff_t(start), file.begin() + std::ptrdiff_t(start + bankBytes));
}

Bytes patternFromFile(const Bytes& file, int pattern) {
    if (pattern < 0 || pattern > 255) throw std::invalid_argument("Pattern fuori da A.01-D.64.");
    const std::size_t start = filePatterns + std::size_t(pattern) * patternBytes;
    requireFile(file, start + patternBytes);
    return Bytes(file.begin() + std::ptrdiff_t(start), file.begin() + std::ptrdiff_t(start + patternBytes));
}

Bytes allSongsFromFile(const Bytes& file) {
    requireFile(file, fileEvents);
    const auto events = eventCount(file.data() + fileSongs);
    if (events > maxEvents) throw std::runtime_error("Il file ha più di 20000 eventi di song.");
    requireFile(file, fileEvents + events * eventBytes);
    Bytes out(file.begin() + fileSongs, file.begin() + fileSongs + songs * songBytes);
    out.insert(out.end(), file.begin() + fileEvents, file.begin() + std::ptrdiff_t(fileEvents + events * eventBytes));
    return out;
}

std::string patternName(int pattern) {
    const int n = pattern % 64 + 1;
    return std::string(1, char('A' + pattern / 64)) + "." + (n < 10 ? "0" : "") + std::to_string(n);
}

std::vector<Difference> compareGlobal(const Bytes& expected, const Bytes& actual) {
    std::vector<Difference> out;
    compareBytes(out, "Globali", expected.data(), expected.size(), actual.data(), actual.size());
    return out;
}

std::vector<Difference> compareBank(int bank, const Bytes& expected, const Bytes& actual) {
    std::vector<Difference> out;
    for (std::size_t p = 0; p < bankPatterns; ++p) {
        const std::size_t start = p * patternBytes;
        const auto slice = [&](const Bytes& b) { return start < b.size() ? std::min(patternBytes, b.size() - start) : std::size_t(0); };
        compareBytes(out, "Pattern " + patternName(bank * 64 + int(p)), expected.data() + std::min(start, expected.size()), slice(expected),
                     actual.data() + std::min(start, actual.size()), slice(actual));
    }
    return out;
}

std::vector<Difference> compareAllSongs(const Bytes& expected, const Bytes& actual) {
    std::vector<Difference> out;
    const std::size_t table = songs * songBytes;
    for (std::size_t s = 0; s < songs; ++s) {
        const std::size_t start = s * songBytes;
        const auto slice = [&](const Bytes& b) { return start < b.size() ? std::min(songBytes, b.size() - start) : std::size_t(0); };
        compareBytes(out, "Song " + std::to_string(s + 1), expected.data() + std::min(start, expected.size()), slice(expected),
                     actual.data() + std::min(start, actual.size()), slice(actual));
    }
    const auto tail = [&](const Bytes& b) { return b.size() > table ? b.size() - table : std::size_t(0); };
    compareBytes(out, "Eventi", expected.data() + std::min(table, expected.size()), tail(expected),
                 actual.data() + std::min(table, actual.size()), tail(actual));
    return out;
}

std::vector<Bytes> SysexAssembler::feed(const std::uint8_t* bytes, std::size_t size) {
    std::vector<Bytes> done;
    for (std::size_t i = 0; i < size; ++i) {
        const std::uint8_t b = bytes[i];
        if (b >= 0xf8) continue;                 // real-time: may interleave anywhere
        if (b == 0xf0) { current_.assign(1, b); inside_ = true; continue; }
        if (!inside_) continue;                  // channel/common messages outside exclusive
        if (b == 0xf7) { current_.push_back(b); done.push_back(std::move(current_)); current_.clear(); inside_ = false; continue; }
        if (b & 0x80) { current_.clear(); inside_ = false; continue; }   // status byte aborts the exclusive
        current_.push_back(b);
    }
    return done;
}

}  // namespace esx::hw
