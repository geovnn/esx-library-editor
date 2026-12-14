// esx-hw: hardware test tool for the KORG ESX-1 (macOS, CoreMIDI).
// Not part of the application. It reads the instrument's memory over MIDI
// and can replace only the pattern being edited, never stored data: it
// does not send write requests nor bank, song or global dumps.
#include "audio_compare.hpp"
#include "audio_input.hpp"
#include "esx.hpp"
#include "midi.hpp"
#include "sysex.hpp"
#include "test_patterns.hpp"
#include "wav.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <csignal>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <thread>
#include <CoreFoundation/CoreFoundation.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace fs = std::filesystem;
using namespace esx::hw;
using namespace std::chrono_literals;

namespace {

// ---------------------------------------------------------------- options
struct Options {
    std::vector<std::string> words;
    std::map<std::string, std::string> values;
    std::string get(const std::string& key, const std::string& fallback = "") const {
        auto it = values.find(key);
        return it == values.end() ? fallback : it->second;
    }
    bool has(const std::string& key) const { return values.count(key) != 0; }
};

Options parseOptions(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a.rfind("--", 0) == 0) {
            if (a == "--verbose" || a == "--midi") { o.values[a] = "1"; continue; }
            if (i + 1 >= argc) throw std::runtime_error("Manca il valore di " + a + ".");
            o.values[a] = argv[++i];
        } else {
            o.words.push_back(a);
        }
    }
    return o;
}

int channelOption(const Options& o) {
    const int c = std::stoi(o.get("--channel", "0"));
    if (c < 0 || c > 16) throw std::runtime_error("--channel va da 1 a 16.");
    return c - 1;   // -1 = ask the instrument
}

int patternNumber(const std::string& text) {
    if (text.size() == 4 && text[1] == '.' && text[0] >= 'A' && text[0] <= 'D') {
        const int n = std::stoi(text.substr(2));
        if (n >= 1 && n <= 64) return (text[0] - 'A') * 64 + n - 1;
    }
    throw std::runtime_error("Pattern da A.01 a D.64, non \"" + text + "\".");
}

// ------------------------------------------------------------------ files
Bytes readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Impossibile leggere " + path.string() + ".");
    return Bytes(std::istreambuf_iterator<char>(in), {});
}

void writeNewFile(const fs::path& path, const Bytes& bytes) {
    if (fs::exists(path)) throw std::runtime_error("Il file esiste già: " + path.string() + ".");
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    if (!out) throw std::runtime_error("Scrittura non riuscita: " + path.string() + ".");
}

Bytes esxFile(const fs::path& path) {
    auto bytes = readFile(path);
    const char magic[] = {'K', 'O', 'R', 'G', 0, 0, 0, 0x71, 'E', 'S', 'X', 0};
    if (bytes.size() < fileEvents || !std::equal(magic, magic + 12, bytes.begin())) throw std::runtime_error(path.string() + " non è un file ESX.");
    return bytes;
}

// Memory image of the instrument: what a backup holds, or the same parts of a file.
struct Memory {
    Bytes global, songs;
    std::array<Bytes, 4> banks;
    std::string description;
};

Memory fromFile(const fs::path& path) {
    const auto file = esxFile(path);
    Memory m{globalFromFile(file), allSongsFromFile(file), {}, "file " + path.string()};
    for (int b = 0; b < 4; ++b) m.banks[std::size_t(b)] = bankFromFile(file, b);
    return m;
}

const char* bankFile[4] = {"bank-A", "bank-B", "bank-C", "bank-D"};

Memory fromBackup(const fs::path& dir) {
    if (!fs::exists(dir / "manifest.txt")) throw std::runtime_error(dir.string() + " non è una copia completa (manca manifest.txt).");
    Memory m{readFile(dir / "global.bin"), readFile(dir / "songs.bin"), {}, "copia " + dir.string()};
    for (int b = 0; b < 4; ++b) m.banks[std::size_t(b)] = readFile(dir / (std::string(bankFile[b]) + ".bin"));
    bool ok = m.global.size() == globalBytes && m.songs.size() >= songs * songBytes &&
              m.songs.size() == songs * songBytes + eventCount(m.songs.data()) * eventBytes;
    for (const auto& b : m.banks) ok &= b.size() == bankBytes;
    if (!ok) throw std::runtime_error(dir.string() + " contiene file di dimensioni errate.");
    return m;
}

Memory memory(const fs::path& path) { return fs::is_directory(path) ? fromBackup(path) : fromFile(path); }

// ------------------------------------------------------------- reporting
std::string patternArea(std::size_t offset) {
    struct Area { std::size_t start; const char* name; };
    static const Area areas[] = {{0, "parametri comuni"}, {24, "Drum 1"}, {58, "Drum 2"}, {92, "Drum 3"}, {126, "Drum 4"}, {160, "Drum 5"},
                                 {194, "Drum 6A"}, {228, "Drum 6B"}, {262, "Drum 7A"}, {296, "Drum 7B"}, {330, "Keyboard 1"},
                                 {604, "Keyboard 2"}, {878, "Stretch 1"}, {910, "Stretch 2"}, {942, "Slice"}, {974, "Audio In"},
                                 {1130, "Accent"}, {1148, "FX1"}, {1152, "FX2"}, {1156, "FX3"}};
    if (offset >= 1160) return "Motion " + std::to_string((offset - 1160) / 130 + 1);
    const char* n = areas[0].name;
    for (const auto& a : areas) if (offset >= a.start) n = a.name;
    return n;
}

std::string hex(int v) {
    if (v < 0) return "--";
    std::ostringstream s;
    s << std::hex << std::uppercase << std::setw(2) << std::setfill('0') << v;
    return s.str();
}

// Prints differences grouped by area; returns how many bytes differ.
std::size_t report(const std::vector<Difference>& diffs, std::size_t limit = 12) {
    std::map<std::string, std::vector<const Difference*>> byArea;
    std::vector<std::string> order;
    for (const auto& d : diffs) {
        if (!byArea.count(d.area)) order.push_back(d.area);
        byArea[d.area].push_back(&d);
    }
    std::size_t shown = 0;
    for (const auto& area : order) {
        const auto& list = byArea[area];
        std::cout << "  " << area << ": " << list.size() << " byte diversi\n";
        for (const auto* d : list) {
            if (shown++ >= limit) break;
            std::cout << "    offset " << d->offset;
            if (area.rfind("Pattern", 0) == 0) std::cout << " (" << patternArea(d->offset) << ")";
            std::cout << ": atteso " << hex(d->expected) << ", trovato " << hex(d->actual) << '\n';
        }
    }
    if (shown > limit) std::cout << "  (mostrati i primi " << limit << ")\n";
    return diffs.size();
}

std::size_t compareMemories(const Memory& expected, const Memory& actual) {
    std::cout << "Riferimento: " << expected.description << "\nConfronto:   " << actual.description << '\n';
    std::size_t total = 0;
    auto section = [&](const char* title, const std::vector<Difference>& d) {
        std::cout << title << (d.empty() ? ": identici\n" : ":\n");
        total += report(d);
    };
    section("Impostazioni globali", compareGlobal(expected.global, actual.global));
    section("Song ed eventi", compareAllSongs(expected.songs, actual.songs));
    for (int b = 0; b < 4; ++b)
        section((std::string("Banco ") + char('A' + b)).c_str(), compareBank(b, expected.banks[std::size_t(b)], actual.banks[std::size_t(b)]));
    std::cout << (total ? "Differenze: " + std::to_string(total) + " byte.\n" : "Nessuna differenza.\n");
    return total;
}

// ---------------------------------------------------------------- client
struct Client {
    Link& link;
    int channel = 0;
    std::chrono::milliseconds first = 15s, idle = 5s;
    Bytes lastRaw;   // the last answer exactly as received

    std::optional<Identity> inquiry() {
        link.send(inquiryRequest(0x7f));
        const auto until = std::chrono::steady_clock::now() + first;
        while (std::chrono::steady_clock::now() < until) {
            auto m = link.receive(std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now()), idle);
            if (!m) break;
            if (auto id = parseInquiryReply(*m)) return id;
        }
        return std::nullopt;
    }

    struct NoAnswer : std::runtime_error { using std::runtime_error::runtime_error; };
    int attempts = 2, retries = 0;

    // Sends `message` and waits for an ESX-1 message with one of `wanted`
    // (and, for bank dumps, the same bank). A missing or broken answer is
    // asked for once more: every message this tool sends can be repeated
    // without effect, and a lost message is then reported, not hidden.
    Message exchange(const Bytes& message, std::vector<Function> wanted, const std::string& what, std::vector<int> arguments = {}) {
        for (int attempt = 1;; ++attempt) {
            try {
                return once(message, wanted, what, arguments);
            } catch (const NoAnswer& e) {
                if (attempt >= attempts) throw;
                ++retries;
                std::cout << "  " << e.what() << " Ripeto (tentativo " << attempt + 1 << ")." << std::endl;
            }
        }
    }

    Message once(const Bytes& message, const std::vector<Function>& wanted, const std::string& what, const std::vector<int>& arguments) {
        // Drop whatever is left from an earlier, abandoned answer.
        for (int i = 0; i < 1000 && link.receive(0ms, 0ms); ++i) {}
        const auto before = link.received();
        std::atomic<bool> busy{true};
        std::thread progress([&] {
            int ticks = 0;
            while (busy) {
                std::this_thread::sleep_for(100ms);
                if (++ticks % 20 == 0 && busy && isatty(STDERR_FILENO))
                    std::cerr << "\r  " << what << ": ricevuti " << (link.received() - before) / 1024 << " KB   " << std::flush;
            }
        });
        struct Stop { std::atomic<bool>& b; std::thread& t; ~Stop() { b = false; t.join(); } } stop{busy, progress};
        link.send(message);
        for (;;) {
            auto raw = link.receive(first, idle);
            if (!raw) {
                const auto got = link.received() - before;
                if (got) throw NoAnswer(what + ": risposta interrotta dopo " + std::to_string(got) + " byte (" + std::to_string(link.pending()) +
                                        " byte di un messaggio senza fine).");
                throw NoAnswer(what + ": nessuna risposta dalla ESX-1. Controlla i cavi MIDI nei due sensi, il canale (--channel), "
                                      "il filtro MIDI Exclusive attivo o la pagina dei dump MIDI.");
            }
            std::optional<Message> m;
            try {
                m = parse(*raw);
            } catch (const std::exception& e) {
                throw std::runtime_error(what + ": risposta non valida: " + e.what());
            }
            if (!m || m->channel != channel) continue;
            if (std::find(wanted.begin(), wanted.end(), m->function) != wanted.end()) {
                if (!arguments.empty() && m->arguments != arguments) continue;   // a late answer to another request
                if (auto problem = sizeProblem(*m); !problem.empty()) throw std::runtime_error(what + ": " + problem);
                lastRaw = std::move(*raw);
                return *m;
            }
            if (m->function == Function::DataFormatError || m->function == Function::DataLoadError || m->function == Function::WriteError)
                throw std::runtime_error(what + ": la ESX-1 ha risposto «" + functionName(m->function) + "».");
        }
    }

    Message dumpOf(Function requestFunction, Function answer, std::vector<int> args, const std::string& what) {
        const auto message = request(channel, requestFunction, args);
        return exchange(message, {answer}, what, answer == Function::Pattern ? args : std::vector<int>{});
    }
};

std::string now() {
    const auto t = std::time(nullptr);
    char text[64];
    std::strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    return text;
}

std::string identityText(const std::optional<Identity>& id) {
    if (!id) return "nessuna risposta alla richiesta di identità";
    std::ostringstream s;
    s << (id->esx1() ? "ESX-1" : "dispositivo Korg famiglia " + std::to_string(id->family)) << ", versione " << id->major << '.' << id->minor
      << ", canale globale " << id->channel + 1;
    return s.str();
}

// Asks the instrument who it is and settles the channel.
std::optional<Identity> identify(Client& c, int requested) {
    const auto id = c.inquiry();
    std::cout << "Identità: " << identityText(id) << '\n';
    if (id && !id->esx1()) throw std::runtime_error("Il dispositivo che risponde non è una ESX-1.");
    if (requested >= 0) c.channel = requested;
    else if (id) c.channel = id->channel;
    else throw std::runtime_error("La ESX-1 non ha risposto: indica il canale con --channel (canale della Keyboard 1).");
    if (id && id->channel != c.channel) std::cout << "Attenzione: la ESX-1 usa il canale " << id->channel + 1 << ", non " << c.channel + 1 << ".\n";
    return id;
}

void backup(Client& c, const fs::path& dir, const std::optional<Identity>& id) {
    if (fs::exists(dir)) throw std::runtime_error("La cartella esiste già: " + dir.string() + ". La copia va sempre in una cartella nuova.");
    fs::create_directories(dir);
    std::ostringstream manifest;
    manifest << "Copia della memoria della ESX-1 via MIDI (esx-hw)\n"
             << "inizio: " << now() << "\ningresso: " << c.link.inputName() << "\nuscita: " << c.link.outputName() << "\ncanale: " << c.channel + 1
             << "\nidentità: " << identityText(id) << '\n';
    auto save = [&](const std::string& base, Function req, Function answer, std::vector<int> args, const std::string& what) {
        const auto t0 = std::chrono::steady_clock::now();
        const auto m = c.dumpOf(req, answer, args, what);
        writeNewFile(dir / (base + ".syx"), c.lastRaw);
        writeNewFile(dir / (base + ".bin"), m.data);
        const auto seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (isatty(STDERR_FILENO)) std::cerr << "\r" << std::string(60, ' ') << "\r";
        std::cout << "  " << what << ": " << m.data.size() << " byte in " << std::fixed << std::setprecision(1) << seconds << " s\n";
        manifest << base << ".bin " << m.data.size() << " byte\n";
        return m;
    };
    save("global", Function::GlobalRequest, Function::Global, {}, "impostazioni globali");
    const auto s = save("songs", Function::AllSongRequest, Function::AllSong, {}, "song");
    manifest << "eventi di song: " << eventCount(s.data.data()) << '\n';
    for (int b = 0; b < 4; ++b) save(bankFile[b], Function::PatternRequest, Function::Pattern, {b}, std::string("banco ") + char('A' + b));
    manifest << "fine: " << now() << '\n';
    // Written last: its presence marks a complete copy.
    const auto text = manifest.str();
    writeNewFile(dir / "manifest.txt", Bytes(text.begin(), text.end()));
    std::cout << "Copia completa in " << dir.string() << '\n';
}

// Replaces the pattern being edited and reads it back; returns differing bytes.
std::size_t sendPattern(Client& c, const Bytes& pattern, const std::string& label) {
    std::cout << "Invio di " << label << " come pattern in modifica (nessuna richiesta di scrittura).\n";
    const auto answer = c.exchange(dump(c.channel, Function::CurrentPattern, pattern), {Function::DataLoadCompleted}, "invio del pattern");
    std::cout << "  ESX-1: " << functionName(answer.function) << '\n';
    const auto back = c.dumpOf(Function::CurrentPatternRequest, Function::CurrentPattern, {}, "rilettura del pattern");
    std::vector<Difference> diffs;
    for (std::size_t i = 0; i < patternBytes; ++i)
        if (pattern[i] != back.data[i]) diffs.push_back({"Pattern in modifica", i, pattern[i], back.data[i]});
    std::cout << (diffs.empty() ? "  Riletto identico.\n" : "  Riletto con differenze:\n");
    return report(diffs, 40);
}

void requireFreshBackup(const fs::path& dir) {
    fromBackup(dir);   // complete and well formed
    const auto age = std::chrono::duration_cast<std::chrono::hours>(fs::file_time_type::clock::now() - fs::last_write_time(dir / "manifest.txt")).count();
    if (age >= 24) throw std::runtime_error("La copia " + dir.string() + " ha più di 24 ore: fanne una nuova con il comando backup.");
}

// --------------------------------------------------------------- emulator
// Answers like an ESX-1 from a file image. Only the pattern in edit can be
// replaced; stored data is refused, mirroring what this tool allows.
struct Emulator {
    Link& link;
    Bytes file;
    int channel = 0;
    bool verbose = false;
    Bytes edit;
    int writesRefused = 0, dumpsRefused = 0, formatErrors = 0;

    Emulator(Link& l, Bytes f, int ch, bool v) : link(l), file(std::move(f)), channel(ch), verbose(v), edit(patternFromFile(file, 0)) {}

    void status(Function f) { link.send({0xf0, 0x42, std::uint8_t(0x30 | channel), 0x71, std::uint8_t(f), 0xf7}); }
    void log(const std::string& text) const { if (verbose) std::cout << "[emulatore] " << text << std::endl; }

    void handle(const Bytes& raw) {
        if (raw.size() == 6 && raw[1] == 0x7e && (raw[2] == 0x7f || raw[2] == channel) && raw[3] == 0x06 && raw[4] == 0x01) {
            log("richiesta di identità");
            link.send({0xf0, 0x7e, std::uint8_t(channel), 0x06, 0x02, 0x42, 0x71, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xf7});
            return;
        }
        std::optional<Message> m;
        try {
            m = parse(raw);
        } catch (const std::exception& e) {
            log(std::string("messaggio non valido: ") + e.what());
            ++formatErrors;
            status(Function::DataFormatError);
            return;
        }
        if (!m || m->channel != channel) return;
        log(functionName(m->function));
        switch (m->function) {
        case Function::GlobalRequest: link.send(dump(channel, Function::Global, globalFromFile(file))); break;
        case Function::AllSongRequest: link.send(dump(channel, Function::AllSong, allSongsFromFile(file))); break;
        case Function::PatternRequest: link.send(dump(channel, Function::Pattern, bankFromFile(file, m->arguments[0]), {m->arguments[0]})); break;
        case Function::CurrentPatternRequest: link.send(dump(channel, Function::CurrentPattern, edit)); break;
        case Function::CurrentSongRequest: {
            Bytes song(file.begin() + fileSongs, file.begin() + fileSongs + songBytes);
            const std::size_t events = (std::size_t(song[14]) << 8) | song[15];
            song.insert(song.end(), file.begin() + fileEvents, file.begin() + std::ptrdiff_t(fileEvents + events * eventBytes));
            link.send(dump(channel, Function::CurrentSong, song));
            break;
        }
        case Function::CurrentPattern:
            if (!sizeProblem(*m).empty()) { ++formatErrors; status(Function::DataFormatError); break; }
            edit = m->data;
            status(Function::DataLoadCompleted);
            break;
        case Function::PatternWriteRequest: case Function::SongWriteRequest:
            ++writesRefused;
            log("scrittura rifiutata: la ESX-1 vera la eseguirebbe");
            status(Function::WriteError);
            break;
        case Function::Pattern: case Function::Global: case Function::AllSong: case Function::CurrentSong:
            ++dumpsRefused;
            log("dump di dati salvati rifiutato: la ESX-1 vera lo caricherebbe");
            status(Function::DataLoadError);
            break;
        default: break;
        }
    }
};

std::atomic<bool> stopRequested{false};
void onSignal(int) { stopRequested = true; }

// ---------------------------------------------------------------- selftest
Bytes syntheticLibrary() {
    auto file = esx::Document::blank(esx::LibraryFormat::Esx1).serialize();
    std::mt19937 random(5);
    for (std::size_t i = filePatterns; i < filePatterns + 256 * patternBytes; ++i) file[i] = std::uint8_t(random());
    file[fileSongs + 15] = 3;
    file[fileSongs + 40 * songBytes + 15] = 2;
    for (std::size_t i = 0; i < 40; ++i) file[fileEvents + i] = std::uint8_t(random() & 0x7f);
    return file;
}

// In-memory MIDI cable: messages arrive in random pieces with clock and
// active-sensing bytes in between, as from a real interface.
struct Cable {
    std::mutex mutex;
    std::condition_variable arrived;
    Bytes bytes;
};

class MemoryLink : public Link {
public:
    MemoryLink(std::shared_ptr<Cable> in, std::shared_ptr<Cable> out, std::string name, unsigned seed)
        : in_(std::move(in)), out_(std::move(out)), name_(std::move(name)), random_(seed) {}
    const std::string& inputName() const override { return name_; }
    const std::string& outputName() const override { return name_; }
    void send(const Bytes& message) override {
        std::lock_guard<std::mutex> lock(out_->mutex);
        for (std::size_t i = 0; i < message.size(); ++i) {
            if (random_() % 97 == 0) out_->bytes.push_back(random_() % 2 ? 0xf8 : 0xfe);
            out_->bytes.push_back(message[i]);
        }
        out_->arrived.notify_all();
    }
    std::optional<Bytes> receive(std::chrono::milliseconds first, std::chrono::milliseconds idle) override {
        auto until = std::chrono::steady_clock::now() + first;
        for (;;) {
            if (!messages_.empty()) {
                auto m = std::move(messages_.front());
                messages_.pop_front();
                return m;
            }
            std::unique_lock<std::mutex> lock(in_->mutex);
            if (in_->bytes.empty()) {
                if (!in_->arrived.wait_until(lock, until, [&] { return !in_->bytes.empty(); })) return std::nullopt;
            }
            const std::size_t n = std::min<std::size_t>(in_->bytes.size(), 1 + random_() % 700);
            Bytes piece(in_->bytes.begin(), in_->bytes.begin() + std::ptrdiff_t(n));
            in_->bytes.erase(in_->bytes.begin(), in_->bytes.begin() + std::ptrdiff_t(n));
            lock.unlock();
            for (auto b : piece) received_ += b < 0xf8;
            for (auto& m : assembler_.feed(piece.data(), piece.size())) messages_.push_back(std::move(m));
            until = std::chrono::steady_clock::now() + idle;
        }
    }
    std::size_t received() const override { return received_; }
    std::size_t pending() const override { return assembler_.pending(); }

private:
    std::shared_ptr<Cable> in_, out_;
    std::string name_;
    std::mt19937 random_;
    SysexAssembler assembler_;
    std::deque<Bytes> messages_;
    std::atomic<std::size_t> received_{0};
};

// Starts the emulator as a separate process on virtual CoreMIDI ports and
// stops it when done.
struct EmulatorProcess {
    pid_t pid = 0;
    EmulatorProcess(const std::string& program, const fs::path& library, const std::string& name, const fs::path& log) {
        std::vector<std::string> args{program, "emulate", library.string(), "--name", name, "--channel", "7"};
        std::vector<char*> argv;
        for (auto& a : args) argv.push_back(a.data());
        argv.push_back(nullptr);
        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO);
        const int spawned = posix_spawn(&pid, program.c_str(), &actions, nullptr, argv.data(), environ);
        posix_spawn_file_actions_destroy(&actions);
        if (spawned != 0) throw std::runtime_error("Impossibile avviare l'emulatore.");
        for (int i = 0; i < 100; ++i) {
            const auto sources = midiSources();
            if (std::find(sources.begin(), sources.end(), name) != sources.end()) break;
            // CoreMIDI learns about new endpoints through the run loop.
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        }
    }
    void stop() {
        if (!pid) return;
        kill(pid, SIGTERM);
        int status = 0;
        waitpid(pid, &status, 0);
        pid = 0;
    }
    ~EmulatorProcess() { stop(); }
};

// Client against the emulator: copy, comparison, pattern in edit, refusals.
// Without --midi the two talk through memory, which makes the check exact
// and repeatable. With --midi they talk through CoreMIDI virtual ports with
// the emulator in another process: on macOS those ports sometimes lose long
// exclusive messages (more often when either side is slow), which the
// client reports and asks again.
int selftest(const Options& o) {
    int checks = 0;
    auto check = [&](bool ok, const std::string& what) {
        ++checks;
        if (!ok) throw std::runtime_error("Autoverifica fallita: " + what);
    };
    const bool midi = o.has("--midi");
    const auto file = o.words.size() > 1 ? esxFile(o.words[1]) : syntheticLibrary();
    const auto tag = std::to_string(getpid()) + "-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto name = "ESX-1 emulatore " + tag;
    const auto work = fs::temp_directory_path() / ("esx-hw-selftest-" + tag);
    fs::create_directories(work);
    // Kept after a failure, for the emulator log.
    struct Cleanup {
        fs::path p;
        ~Cleanup() {
            std::error_code e;
            if (std::uncaught_exceptions()) std::cerr << "File della prova conservati in " << p.string() << '\n';
            else fs::remove_all(p, e);
        }
    } cleanup{work};
    const fs::path library = work / "library.esx", log = work / "emulatore.log";
    writeNewFile(library, file);

    std::unique_ptr<Link> link, emulatorLink;
    std::unique_ptr<Emulator> emulator;
    std::unique_ptr<EmulatorProcess> process;
    std::atomic<bool> running{true};
    std::thread server;
    if (midi) {
        char self[4096];
        std::uint32_t size = sizeof self;
        if (_NSGetExecutablePath(self, &size) != 0) throw std::runtime_error("Percorso del programma non trovato.");
        // --emulator runs another build as the emulator, e.g. an optimised
        // one while this one is built with sanitizers.
        process = std::make_unique<EmulatorProcess>(o.get("--emulator", self), library, name, log);
        link = MidiLink::device(name);
    } else {
        auto toEmulator = std::make_shared<Cable>(), toClient = std::make_shared<Cable>();
        link = std::make_unique<MemoryLink>(toClient, toEmulator, name, 1);
        emulatorLink = std::make_unique<MemoryLink>(toEmulator, toClient, name, 2);
        emulator = std::make_unique<Emulator>(*emulatorLink, file, 6, o.has("--verbose"));
        server = std::thread([&] {
            while (running)
                if (auto m = emulatorLink->receive(50ms, 2s)) emulator->handle(*m);
        });
    }
    struct Join { std::atomic<bool>& r; std::thread& t; ~Join() { r = false; if (t.joinable()) t.join(); } } join{running, server};

    Client client{*link, 0, 5s, 2s, {}};
    const auto id = identify(client, -1);
    check(id && id->esx1() && client.channel == 6, "identità e canale letti dalla risposta");

    backup(client, work / "copia-1", id);
    check(compareMemories(fromFile(library), fromBackup(work / "copia-1")) == 0, "la copia coincide con il file");
    const auto raw = readFile(work / "copia-1" / "bank-C.syx");
    check(raw.size() == 313059 && raw[4] == 0x4c && raw[5] == 2 && parse(raw)->data == fromBackup(work / "copia-1").banks[2], "il file .syx è il messaggio ricevuto");
    bool refused = false;
    try { backup(client, work / "copia-1", id); } catch (const std::exception&) { refused = true; }
    check(refused, "una copia non sostituisce una cartella esistente");

    const auto pattern = patternFromFile(file, 255);
    check(sendPattern(client, pattern, "D.64") == 0, "pattern in modifica inviato e riletto identico");
    if (emulator) check(emulator->edit == pattern, "l'emulatore ha il pattern inviato in modifica");
    backup(client, work / "copia-2", id);
    check(compareMemories(fromBackup(work / "copia-1"), fromBackup(work / "copia-2")) == 0, "i pattern salvati non cambiano");

    refused = false;
    try { client.exchange({0xf0, 0x42, 0x36, 0x71, 0x40, 0x00, 0x01, 0xf7}, {Function::DataLoadCompleted}, "pattern troncato"); }
    catch (const std::exception& e) { refused = std::string(e.what()).find("formato") != std::string::npos; }
    check(refused && client.dumpOf(Function::CurrentPatternRequest, Function::CurrentPattern, {}, "rilettura").data == pattern,
          "un pattern troncato viene rifiutato con errore di formato e non cambia nulla");

    Client wrong{*link, 3, 1500ms, 1s, {}};
    wrong.attempts = 1;
    bool silent = false;
    try { wrong.dumpOf(Function::GlobalRequest, Function::Global, {}, "canale sbagliato"); }
    catch (const std::exception& e) { silent = std::string(e.what()).find("nessuna risposta") != std::string::npos; }
    check(silent, "sul canale sbagliato non risponde nessuno");

    auto changed = fromFile(library);
    changed.banks[1][7 * patternBytes + 900] ^= 1;
    check(compareMemories(fromFile(library), changed) == 1, "una differenza in B.08 viene trovata");

    if (emulator) {
        check(emulator->writesRefused == 0 && emulator->dumpsRefused == 0 && emulator->formatErrors == 1,
              "lo strumento non ha mai chiesto scritture né inviato dati salvati");
        check(client.retries == 0, "in memoria nessun messaggio va perso");
    } else {
        process->stop();
        const auto text = readFile(log);
        const std::string logged(text.begin(), text.end());
        check(logged.find("rifiutat") == std::string::npos && logged.find("pattern corrente") != std::string::npos,
              "lo strumento non ha mai chiesto scritture né inviato dati salvati");
    }
    std::cout << checks << " controlli di autoverifica superati" << (midi ? " sulle porte MIDI virtuali" : " in memoria");
    if (client.retries) std::cout << " (" << client.retries << " richieste ripetute: messaggi persi dalle porte virtuali)";
    std::cout << '\n';
    return 0;
}

// ------------------------------------------------------------- audio tests
// Phase 3: each test pattern replaces the pattern in edit, the Mac starts
// it with MIDI clock (the ESX-1 on Clock Esterno or Auto) while recording
// the audio input, and the recording is compared with the expected audio.

struct TestFolder {
    Bytes library;
    std::vector<TestPattern> tests;
};

// The folder written by make-tests. The patterns are built again from its
// library and must equal the stored ones, so the expected audio matches.
TestFolder loadTests(const fs::path& dir) {
    TestFolder f{esxFile(dir / "pattern-di-prova.esx"), {}};
    f.tests = makeTestPatterns(esx::Document::parse(f.library));
    const int first = 256 - int(f.tests.size());
    for (std::size_t i = 0; i < f.tests.size(); ++i)
        if (patternFromFile(f.library, first + int(i)) != f.tests[i].pattern)
            throw std::runtime_error("Il pattern " + patternName(first + int(i)) + " della cartella non è quello di prova " + f.tests[i].code +
                                     ": rigenera la cartella con make-tests.");
    return f;
}

double patternBpm(const Bytes& pattern) {
    const int v = (pattern[8] << 8) | pattern[9];
    return double(v >> 7) + double(v & 0x0f) / 10;
}

std::string number(double v, int decimals, int width) {
    std::ostringstream s;
    if (std::isnan(v)) s << std::setw(width) << "-";
    else if (v < -150) s << std::setw(width) << "muto";
    else s << std::fixed << std::setprecision(decimals) << std::setw(width) << v;
    return s.str();
}

std::string comparisonText(const TestPattern& t, const Comparison& c) {
    std::ostringstream s;
    s << t.code << ": " << t.what << "\n  Misura: " << t.measure << "\n  Ritardo " << std::fixed << std::setprecision(2) << c.latencyMs
      << " ms, livello registrato " << std::setprecision(1) << c.gainDb << " dB rispetto all'atteso, picco " << c.recordedPeakDb << " dBFS, rumore "
      << c.noiseDb << " dBFS, somiglianza dell'inviluppo " << std::setprecision(3) << c.envelopeCorrelation << ", eventi " << c.events.size() - c.missing
      << '/' << c.events.size() << "\n";
    s << "  Livelli registrati corretti del livello complessivo; per ogni colonna: atteso / registrato.\n"
      << "     tempo  scarto    sinistra dB      destra dB   decadim. ms     calo dB/s      centroide Hz         altezza Hz\n";
    for (const auto& e : c.events)
        s << number(e.time, 3, 10) << number(e.shiftMs, 2, 8) << number(e.expectedLeft, 1, 8) << number(e.recordedLeft, 1, 7) << number(e.expectedRight, 1, 8)
          << number(e.recordedRight, 1, 7) << number(e.expectedDecayMs, 0, 7) << number(e.recordedDecayMs, 0, 7) << number(e.expectedDecayRate, 1, 7) << number(e.recordedDecayRate, 1, 7) << number(e.expectedCentroid, 0, 9)
          << number(e.recordedCentroid, 0, 9) << number(e.expectedPitch, 1, 9) << number(e.recordedPitch, 1, 9) << '\n';
    return s.str();
}

void writeWav(const fs::path& path, const std::vector<float>& samples, int channels, double rate) {
    esx::WavAudio wav{std::uint32_t(std::lround(rate)), channels, {}};
    wav.pcm.reserve(samples.size());
    for (float v : samples) wav.pcm.push_back(std::int16_t(std::lround(std::clamp(v, -1.f, 1.f) * 32767)));
    writeNewFile(path, wav.encode());
}

// Starts the pattern in edit with MIDI clock and records it. Returns the
// recording and where in it the pattern started (seconds).
Signal playAndRecord(MidiLink& link, const std::string& audio, const TestPattern& t, int cycles, double& start) {
    const double bpm = patternBpm(t.pattern), period = 60 / (bpm * 24);
    const double ticksPerCycle = t.cycleSeconds / period;
    if (std::fabs(ticksPerCycle - std::round(ticksPerCycle)) > 0.01) throw std::runtime_error("Il giro del pattern non è un numero intero di clock.");
    const int ticks = int(std::lround(ticksPerCycle)) * cycles;
    AudioRecorder recorder(audio);
    recorder.start();
    const auto t0 = hostNow() + std::uint64_t(secondsToHost(1.0));
    // One beat of clock while stopped (the tempo), Start just before the
    // first counted clock, the pattern's clocks, then Stop where the next
    // pass would begin.
    std::vector<std::pair<double, Bytes>> events;
    for (int i = 24; i > 0; --i) events.push_back({-i * period, {0xf8}});
    events.push_back({-0.001, {0xfa}});
    for (int i = 0; i < ticks; ++i) events.push_back({i * period, {0xf8}});
    events.push_back({ticks * period, {0xfc}});
    const auto at = [&](double seconds) { return std::uint64_t(std::int64_t(t0) + secondsToHost(seconds)); };
    for (const auto& [time, message] : events) {
        if (stopRequested) {
            link.sendAt({0xfc}, 0);
            throw std::runtime_error("Interrotto: inviato Stop.");
        }
        const auto wake = std::int64_t(at(time - 0.03)) - std::int64_t(hostNow());
        if (wake > 0) std::this_thread::sleep_for(std::chrono::duration<double>(hostToSeconds(wake)));
        link.sendAt(message, at(time));
    }
    const auto rest = std::int64_t(at(ticks * period + 1.5)) - std::int64_t(hostNow());
    if (rest > 0) std::this_thread::sleep_for(std::chrono::duration<double>(hostToSeconds(rest)));
    recorder.stop();
    if (!recorder.firstHostTime()) throw std::runtime_error("La registrazione non ha un riferimento temporale.");
    if (recorder.gaps()) throw std::runtime_error("La registrazione ha " + std::to_string(recorder.gaps()) + " interruzioni.");
    const auto& samples = recorder.samples();
    if (std::all_of(samples.begin(), samples.end(), [](float v) { return v == 0.f; }))
        throw std::runtime_error("Registrazione a zero: macOS probabilmente non concede il microfono a questo programma "
                                 "(Impostazioni di Sistema > Privacy e sicurezza > Microfono).");
    start = hostToSeconds(std::int64_t(t0) - std::int64_t(recorder.firstHostTime()));
    return Signal{samples, recorder.channels(), recorder.device().rate};
}

// Compares again the recordings of a play-tests folder, without the
// instrument (after a change to the comparison).
int reanalyze(const fs::path& folder, const fs::path& recordings) {
    const auto f = loadTests(folder);
    int compared = 0;
    for (std::size_t i = 0; i < f.tests.size(); ++i) {
        const auto& t = f.tests[i];
        char base[64];
        std::snprintf(base, sizeof base, "%02d-%s", int(i + 1), t.code.c_str());
        const auto wavPath = recordings / (std::string(base) + "-registrato.wav");
        if (!fs::exists(wavPath)) continue;
        std::ifstream startFile(recordings / (std::string(base) + "-inizio.txt"));
        double start = 0;
        if (!(startFile >> start)) throw std::runtime_error("Manca " + std::string(base) + "-inizio.txt in " + recordings.string() + ".");
        const auto wav = esx::WavAudio::load(wavPath);
        Signal recorded{{}, wav.channels, double(wav.rate)};
        recorded.samples.reserve(wav.pcm.size());
        for (auto v : wav.pcm) recorded.samples.push_back(float(v) / 32767.f);
        try {
            std::cout << comparisonText(t, compareRecording(Signal{t.expected, 2, double(t.rate)}, recorded, start)) << '\n';
        } catch (const std::exception& e) {
            std::cout << t.code << ": confronto non riuscito: " << e.what() << "\n\n";
        }
        ++compared;
    }
    if (!compared) throw std::runtime_error("Nessuna registrazione in " + recordings.string() + ".");
    return 0;
}

// Loudest sample (dBFS) of `seconds` of the input.
double inputPeak(const std::string& audio, double seconds) {
    AudioRecorder recorder(audio);
    recorder.start();
    std::this_thread::sleep_for(std::chrono::duration<double>(seconds));
    recorder.stop();
    float top = 0;
    for (float v : recorder.samples()) top = std::max(top, std::fabs(v));
    return 20 * std::log10(std::max(top, 1e-9f));
}

// Waits until the input is back to its resting level: with Amp EG on EG a
// long EG Time keeps a note sounding after Stop and through the next test.
void waitForSilence(const std::string& audio, double resting) {
    const auto start = std::chrono::steady_clock::now();
    for (;;) {
        const double peak = inputPeak(audio, 0.25);
        const double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        if (peak <= resting + 6) {
            if (waited > 1) std::cout << "  Atteso " << std::fixed << std::setprecision(1) << waited << " s che il suono precedente si spegnesse.\n";
            return;
        }
        if (stopRequested) throw std::runtime_error("Interrotto.");
        if (waited > 90) {
            std::cout << "  Attenzione: dopo 90 s l'ingresso è ancora a " << std::fixed << std::setprecision(1) << peak << " dBFS; la prova parte lo stesso.\n";
            return;
        }
    }
}

// Filter responses of the FLT, RES and FTYPE recordings: for each of the
// two notes (0 and 2 s) the level of every harmonic of C2, relative to the
// open filter (first note of FLTREF), in the app's audio and on the ESX-1.
int filterResponse(const fs::path& folder, const fs::path& recordings) {
    const auto f = loadTests(folder);
    const double latency = 0.011, from = 0.3, length = 0.8, top = 16000;
    struct Take { Signal app, esx; double appStart, esxStart; };
    auto read = [&](std::size_t i) -> std::optional<Take> {
        char base[64];
        std::snprintf(base, sizeof base, "%02d-%s", int(i + 1), f.tests[i].code.c_str());
        const auto wavPath = recordings / (std::string(base) + "-registrato.wav");
        if (!fs::exists(wavPath)) return std::nullopt;
        std::ifstream startFile(recordings / (std::string(base) + "-inizio.txt"));
        double start = 0;
        if (!(startFile >> start)) throw std::runtime_error("Manca " + std::string(base) + "-inizio.txt.");
        const auto wav = esx::WavAudio::load(wavPath);
        Take t{Signal{f.tests[i].expected, 2, double(f.tests[i].rate)}, Signal{{}, wav.channels, double(wav.rate)}, 0, start + latency};
        for (auto v : wav.pcm) t.esx.samples.push_back(float(v) / 32767.f);
        return t;
    };
    // Pitch of the open Saw, measured in each signal: the harmonics are
    // looked up at multiples of it.
    auto pitch = [&](const Signal& s, double at) {
        std::vector<float> mono;
        for (auto i = std::size_t((at + from) * s.rate), end = std::min(s.frames(), std::size_t((at + from + length) * s.rate)); i < end; ++i) {
            float x = 0;
            for (int c = 0; c < s.channels; ++c) x += s.samples[i * std::size_t(s.channels) + std::size_t(c)];
            mono.push_back(x);
        }
        return fundamental(mono, s.rate);
    };
    std::optional<Take> reference;
    for (std::size_t i = 0; i < f.tests.size() && !reference; ++i)
        if (f.tests[i].code == "FLTREF") reference = read(i);
    if (!reference) throw std::runtime_error("Manca la registrazione di FLTREF in " + recordings.string() + ".");
    const double appF0 = pitch(reference->app, reference->appStart), esxF0 = pitch(reference->esx, reference->esxStart);
    if (std::isnan(appF0) || std::isnan(esxF0)) throw std::runtime_error("Non trovo l'altezza della nota di FLTREF.");
    const auto appRef = harmonicLevels(reference->app, reference->appStart + from, length, appF0, top),
               esxRef = harmonicLevels(reference->esx, reference->esxStart + from, length, esxF0, top);
    auto response = [](const std::vector<double>& x, const std::vector<double>& ref) {
        std::vector<double> r(std::min(x.size(), ref.size()));
        for (std::size_t k = 0; k < r.size(); ++k) r[k] = x[k] - ref[k];
        return r;
    };
    std::cout << "Altezza della Saw aperta: app " << number(appF0, 2, 0) << " Hz, ESX-1 " << number(esxF0, 2, 0) << " Hz.\n"
              << "Risposta in dB rispetto a FLTREF nota 1, app / ESX-1 (n = armonica non distinguibile dal rumore):\n";
    const int probes[] = {1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192};
    std::ofstream csv(recordings / "risposta-filtro.csv");
    csv << "prova;nota;armonica;Hz;app dB;ESX-1 dB\n";
    for (std::size_t i = 0; i < f.tests.size(); ++i) {
        const auto& code = f.tests[i].code;
        if (code.rfind("FLT", 0) != 0 && code.rfind("RES", 0) != 0 && code.rfind("FTYPE", 0) != 0) continue;
        const auto take = read(i);
        if (!take) continue;
        for (double t : {0.0, 2.0}) {
            const auto app = response(harmonicLevels(take->app, take->appStart + t + from, length, appF0, top), appRef);
            const auto esx = response(harmonicLevels(take->esx, take->esxStart + t + from, length, esxF0, top), esxRef);
            const auto a = lowPassShape(app, appF0), e = lowPassShape(esx, esxF0);
            for (std::size_t k = 0; k < std::max(app.size(), esx.size()); ++k)
                csv << code << ';' << (t == 0 ? 1 : 2) << ';' << k + 1 << ';' << number(double(k + 1) * esxF0, 1, 0) << ';'
                    << (k < app.size() ? number(app[k], 2, 0) : "-") << ';' << (k < esx.size() ? number(esx[k], 2, 0) : "-") << '\n';
            std::cout << code << (t == 0 ? " nota 1" : " nota 2") << ": taglio -3 dB " << number(a.cutoffHz, 0, 0) << " / " << number(e.cutoffHz, 0, 0)
                      << " Hz, picco " << number(a.peakDb, 1, 0) << " dB a " << number(a.peakHz, 0, 0) << " / " << number(e.peakDb, 1, 0) << " dB a "
                      << number(e.peakHz, 0, 0) << " Hz, pendenza " << number(a.slope, 1, 0) << " / " << number(e.slope, 1, 0) << " dB/ottava\n   ";
            for (int h : probes) {
                const auto k = std::size_t(h - 1);
                if (k >= app.size() && k >= esx.size()) break;
                auto show = [](const std::vector<double>& r, std::size_t k) { return k < r.size() && !std::isnan(r[k]) ? number(r[k], 1, 0) : std::string("n"); };
                std::cout << ' ' << std::lround(h * esxF0) << ':' << show(app, k) << '/' << show(esx, k);
            }
            std::cout << '\n';
        }
    }
    std::cout << "Tutte le armoniche in " << (recordings / "risposta-filtro.csv").string() << ".\n";
    return 0;
}

int playTests(Client& client, MidiLink& link, const Options& o) {
    const fs::path folder = o.words[1], out = o.get("--out");
    const auto audio = o.get("--audio");
    if (fs::exists(out)) throw std::runtime_error("La cartella esiste già: " + out.string() + ".");
    requireFreshBackup(o.get("--backup"));
    const auto f = loadTests(folder);
    std::vector<std::size_t> chosen;
    std::string codes = o.words[2] + ",";
    for (std::size_t at = 0, comma; (comma = codes.find(',', at)) != std::string::npos; at = comma + 1) {
        const auto code = codes.substr(at, comma - at);
        if (code.empty()) continue;
        bool known = false;
        for (std::size_t i = 0; i < f.tests.size(); ++i)
            if (code == "tutti" || code == f.tests[i].code) { chosen.push_back(i); known = true; }
        if (!known) throw std::runtime_error("Pattern di prova sconosciuto: " + code + ".");
    }
    { AudioRecorder probe(audio); std::cout << "Audio: " << probe.device().name << ", " << probe.device().rate << " Hz, " << probe.channels() << " canali\n"; }
    // Resting level: the quietest of four quarter seconds.
    double resting = 0;
    for (int i = 0; i < 4; ++i) resting = std::min(resting, inputPeak(audio, 0.25));
    std::cout << "Livello a riposo dell'ingresso: picco " << std::fixed << std::setprecision(1) << resting << " dBFS\n";
    identify(client, channelOption(o));
    const auto global = client.dumpOf(Function::GlobalRequest, Function::Global, {}, "impostazioni globali");
    static const char* clocks[] = {"Interno", "Esterno", "Auto"};
    const int clock = global.data[4];
    std::cout << "MIDI Clock della ESX-1: " << (clock < 3 ? clocks[clock] : "?") << '\n';
    if (clock != 1 && clock != 2) throw std::runtime_error("Imposta MIDI Clock su Esterno (o Auto) nelle impostazioni globali della ESX-1.");

    fs::create_directories(out);
    const auto before = client.dumpOf(Function::CurrentPatternRequest, Function::CurrentPattern, {}, "pattern in modifica");
    writeNewFile(out / "pattern-in-modifica-prima.syx", client.lastRaw);
    writeNewFile(out / "pattern-in-modifica-prima.bin", before.data);
    std::ostringstream report;
    report << "Confronto audio ESX-1 / app (esx-hw play-tests), " << now() << "\nPattern di prova: " << folder.string() << "\nAudio: " << audio
           << "\nMIDI Clock: " << (clock < 3 ? clocks[clock] : "?") << "\nLivello a riposo dell'ingresso: picco " << std::fixed << std::setprecision(1) << resting << " dBFS\n\n";
    std::signal(SIGINT, onSignal);
    int failures = 0;
    try {
        for (auto i : chosen) {
            const auto& t = f.tests[i];
            char base[64];
            std::snprintf(base, sizeof base, "%02d-%s", int(i + 1), t.code.c_str());
            std::cout << "\n== " << t.code << " ==\n";
            if (sendPattern(client, t.pattern, t.code)) throw std::runtime_error("Il pattern riletto è diverso da quello inviato.");
            waitForSilence(audio, resting);
            double start = 0;
            const auto recorded = playAndRecord(link, audio, t, 2, start);
            writeWav(out / (std::string(base) + "-registrato.wav"), recorded.samples, recorded.channels, recorded.rate);
            {
                std::ostringstream at;
                at << std::setprecision(9) << start << '\n';
                const auto text = at.str();
                writeNewFile(out / (std::string(base) + "-inizio.txt"), Bytes(text.begin(), text.end()));
            }
            std::string text;
            try {
                text = comparisonText(t, compareRecording(Signal{t.expected, 2, double(t.rate)}, recorded, start));
            } catch (const std::exception& e) {
                ++failures;
                text = t.code + ": confronto non riuscito: " + e.what() + "\n";
            }
            std::cout << text;
            report << text << "  Inizio del pattern nella registrazione: " << std::fixed << std::setprecision(4) << start << " s\n\n";
        }
    } catch (...) {
        std::cout << "\nRipristino del pattern in modifica di prima.\n";
        try { sendPattern(client, before.data, "il pattern in modifica di prima"); } catch (const std::exception& e) { std::cerr << "Errore: " << e.what() << '\n'; }
        throw;
    }
    std::cout << "\nRipristino del pattern in modifica di prima.\n";
    const auto restored = sendPattern(client, before.data, "il pattern in modifica di prima");
    const auto text = report.str();
    writeNewFile(out / "confronto.txt", Bytes(text.begin(), text.end()));
    std::cout << "Registrazioni e confronto in " << out.string() << '\n';
    return failures || restored ? 1 : 0;
}

void usage() {
    std::cout <<
        "esx-hw — prove con la ESX-1 via MIDI (solo per i test, non fa parte dell'app)\n\n"
        "  esx-hw ports\n"
        "  esx-hw inquiry --port NOME\n"
        "  esx-hw backup CARTELLA --port NOME [--channel 1-16]\n"
        "  esx-hw compare RIFERIMENTO ALTRO          (file .esx o cartella di copia)\n"
        "  esx-hw current-pattern USCITA --port NOME [--library FILE.esx]\n"
        "  esx-hw send-pattern FILE.esx A.01 --backup CARTELLA --port NOME [--channel 1-16]\n"
        "  esx-hw make-tests LIBRERIA.esx CARTELLA     (pattern di prova e audio atteso)\n"
        "  esx-hw audio-inputs\n"
        "  esx-hw reanalyze CARTELLA-PROVE CARTELLA-REGISTRAZIONI\n"
        "  esx-hw filter-response CARTELLA-PROVE CARTELLA-REGISTRAZIONI   (risposta dei filtri nelle prove FLT, RES e FTYPE)\n"
        "  esx-hw play-tests CARTELLA-PROVE CODICE[,CODICE...]|tutti --backup CARTELLA --port NOME --audio NOME --out CARTELLA\n"
        "  esx-hw emulate FILE.esx [--name NOME] [--channel 1-16] [--verbose]\n"
        "  esx-hw selftest [FILE.esx] [--midi [--emulator PROGRAMMA]]\n\n"
        "Il canale, se omesso, è quello che la ESX-1 dichiara nella risposta di identità.\n"
        "--timeout SECONDI: attesa del primo byte di risposta (predefinito 15).\n"
        "send-pattern sostituisce solo il pattern in modifica e richiede una copia di meno di 24 ore.\n";
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const auto o = parseOptions(argc, argv);
        if (o.words.empty()) { usage(); return 2; }
        const auto& command = o.words[0];
        if (command == "ports") {
            std::cout << "Ingressi:\n";
            for (const auto& n : midiSources()) std::cout << "  " << n << '\n';
            std::cout << "Uscite:\n";
            for (const auto& n : midiDestinations()) std::cout << "  " << n << '\n';
            return 0;
        }
        if (command == "filter-response") {
            if (o.words.size() != 3) { usage(); return 2; }
            return filterResponse(o.words[1], o.words[2]);
        }
        if (command == "reanalyze") {
            if (o.words.size() != 3) { usage(); return 2; }
            return reanalyze(o.words[1], o.words[2]);
        }
        if (command == "audio-inputs") {
            for (const auto& d : audioInputs()) std::cout << "  " << d.name << " (" << d.inputs << " ingressi, " << d.rate << " Hz)\n";
            return 0;
        }
        if (command == "compare") {
            if (o.words.size() != 3) { usage(); return 2; }
            return compareMemories(memory(o.words[1]), memory(o.words[2])) ? 1 : 0;
        }
        if (command == "selftest") return selftest(o);
        if (command == "make-tests") {
            // Test patterns for the audio comparison, without the instrument:
            // a copy of the library with them in the last slots of bank D (a source for
            // send-pattern, never to load on the ESX-1), the audio the
            // application expects for each, and a description.
            if (o.words.size() != 3) { usage(); return 2; }
            const fs::path dir = o.words[2];
            if (fs::exists(dir)) throw std::runtime_error("La cartella esiste già: " + dir.string() + ".");
            auto bytes = esxFile(o.words[1]);
            const auto tests = makeTestPatterns(esx::Document::parse(bytes));
            if (tests.size() > 128) throw std::runtime_error("Troppi pattern di prova per i banchi C e D.");
            const int first = 256 - int(tests.size());
            fs::create_directories(dir);
            std::ostringstream text;
            text << "Pattern di prova per il confronto audio (esx-hw make-tests)\nLibreria: " << o.words[1]
                 << "\nAudio atteso: playback dell'app, 48 kHz stereo, due giri del pattern, senza Valve Force.\n\n";
            for (std::size_t i = 0; i < tests.size(); ++i) {
                const auto& t = tests[i];
                const int number = first + int(i);
                std::copy(t.pattern.begin(), t.pattern.end(), bytes.begin() + std::ptrdiff_t(filePatterns + std::size_t(number) * patternBytes));
                esx::WavAudio wav{std::uint32_t(t.rate), 2, {}};
                wav.pcm.reserve(t.expected.size());
                for (float v : t.expected) wav.pcm.push_back(std::int16_t(std::lround(std::clamp(v, -1.f, 1.f) * 32767)));
                char base[64];
                std::snprintf(base, sizeof base, "%02d-%s", int(i + 1), t.code.c_str());
                writeNewFile(dir / (std::string(base) + "-atteso.wav"), wav.encode());
                text << patternName(number) << "  " << t.code << "  (" << std::fixed << std::setprecision(3) << t.cycleSeconds << " s per giro)\n  Suona: " << t.what
                     << "\n  Misura: " << t.measure << "\n  Atteso: " << base << "-atteso.wav\n\n";
                std::cout << patternName(number) << ' ' << t.code << '\n';
            }
            writeNewFile(dir / "pattern-di-prova.esx", bytes);
            const auto t = text.str();
            writeNewFile(dir / "prove.txt", Bytes(t.begin(), t.end()));
            std::cout << tests.size() << " pattern di prova in " << dir.string() << '\n';
            return 0;
        }
        if (command == "emulate") {
            if (o.words.size() != 2) { usage(); return 2; }
            const int channel = std::max(0, channelOption(o));
            auto link = MidiLink::virtualPorts(o.get("--name", "ESX-1 emulatore"));
            Emulator emulator(*link, esxFile(o.words[1]), channel, true);
            std::signal(SIGINT, onSignal);
            std::signal(SIGTERM, onSignal);
            std::cout << "Emulatore attivo sulla porta \"" << link->inputName() << "\", canale " << channel + 1 << ". Ctrl-C per uscire." << std::endl;
            while (!stopRequested)
                if (auto m = link->receive(200ms, 5s)) emulator.handle(*m);
            return 0;
        }
        if (!o.has("--port")) throw std::runtime_error("Indica la porta MIDI con --port (vedi il comando ports).");
        auto link = MidiLink::device(o.get("--port"));
        std::cout << "Porta: ingresso \"" << link->inputName() << "\", uscita \"" << link->outputName() << "\"\n";
        Client client{*link, 0, std::chrono::seconds(std::stoi(o.get("--timeout", "15"))), 5s, {}};
        if (command == "inquiry") {
            const auto id = client.inquiry();
            std::cout << "Identità: " << identityText(id) << '\n';
            return id ? 0 : 1;
        }
        if (command == "backup") {
            if (o.words.size() != 2) { usage(); return 2; }
            const auto id = identify(client, channelOption(o));
            backup(client, o.words[1], id);
            return 0;
        }
        if (command == "current-pattern") {
            // Read only: the pattern in edit, saved to new files and looked
            // up among the patterns of a library.
            if (o.words.size() != 2) { usage(); return 2; }
            identify(client, channelOption(o));
            const auto m = client.dumpOf(Function::CurrentPatternRequest, Function::CurrentPattern, {}, "pattern in modifica");
            const fs::path out = o.words[1];
            writeNewFile(out.string() + ".syx", client.lastRaw);
            writeNewFile(out.string() + ".bin", m.data);
            std::cout << "Pattern in modifica salvato in " << out.string() << ".syx/.bin\n";
            if (o.has("--library")) {
                const auto file = esxFile(o.get("--library"));
                std::vector<std::string> same;
                for (int p = 0; p < 256; ++p)
                    if (patternFromFile(file, p) == m.data) same.push_back(patternName(p));
                if (same.empty()) {
                    std::size_t best = patternBytes;
                    int closest = 0;
                    for (int p = 0; p < 256; ++p) {
                        const auto stored = patternFromFile(file, p);
                        std::size_t d = 0;
                        for (std::size_t i = 0; i < patternBytes; ++i) d += stored[i] != m.data[i];
                        if (d < best) { best = d; closest = p; }
                    }
                    std::cout << "Nessun pattern della libreria è identico; il più vicino è " << patternName(closest) << " (" << best << " byte diversi).\n";
                    return 1;
                }
                std::cout << "Identico a:";
                for (const auto& n : same) std::cout << ' ' << n;
                std::cout << '\n';
            }
            return 0;
        }
        if (command == "play-tests") {
            if (o.words.size() != 3 || !o.has("--backup") || !o.has("--audio") || !o.has("--out")) { usage(); return 2; }
            return playTests(client, *link, o);
        }
        if (command == "send-pattern") {
            if (o.words.size() != 3 || !o.has("--backup")) { usage(); return 2; }
            requireFreshBackup(o.get("--backup"));
            const auto file = esxFile(o.words[1]);
            const int number = patternNumber(o.words[2]);
            identify(client, channelOption(o));
            return sendPattern(client, patternFromFile(file, number), o.words[2]) ? 1 : 0;
        }
        usage();
        return 2;
    } catch (const std::exception& e) {
        std::cerr << "Errore: " << e.what() << '\n';
        return 2;
    }
}
