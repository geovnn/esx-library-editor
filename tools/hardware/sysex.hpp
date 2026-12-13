#pragma once
// ESX-1 System Exclusive messages (KORG ESX-1 MIDI Implementation 1.1),
// used only by the hardware test tool: the application never talks MIDI.
//
// Pattern, song and global dumps carry the same bytes as the .esx file
// (TABLE3/4, TABLE13, TABLE14/15), packed 7 bytes into 8 (NOTE2).
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace esx::hw {

using Bytes = std::vector<std::uint8_t>;

constexpr std::size_t globalBytes = 192;           // TABLE13
constexpr std::size_t patternBytes = 4280;         // TABLE4
constexpr std::size_t bankPatterns = 64;
constexpr std::size_t bankBytes = bankPatterns * patternBytes;   // TABLE3
constexpr std::size_t songBytes = 528;             // TABLE16
constexpr std::size_t songs = 64;
constexpr std::size_t eventBytes = 8;
constexpr std::size_t maxEvents = 20000;

// File offsets of the same data.
constexpr std::size_t fileGlobal = 0x20, filePatterns = 0x200, fileSongs = 0x130000, fileEvents = 0x138400;

enum class Function : std::uint8_t {
    CurrentPatternRequest = 0x10, PatternRequest = 0x1C, CurrentSongRequest = 0x0A,
    AllSongRequest = 0x0B, GlobalRequest = 0x0E, PatternWriteRequest = 0x11, SongWriteRequest = 0x1A,
    CurrentPattern = 0x40, Pattern = 0x4C, Global = 0x51, CurrentSong = 0x58, AllSong = 0x57,
    DataFormatError = 0x26, DataLoadCompleted = 0x23, DataLoadError = 0x24,
    WriteCompleted = 0x21, WriteError = 0x22,
};
std::string functionName(Function function);

// NOTE2: each group of up to 7 bytes becomes a byte holding their top bits
// (bit k = top bit of byte k) followed by their low 7 bits.
Bytes pack7(const Bytes& data);
// Throws on a byte with the top bit set.
Bytes unpack7(const Bytes& midi);
std::size_t packedSize(std::size_t bytes);

// Universal device inquiry. channel 0..15, or 0x7f for any channel.
Bytes inquiryRequest(int channel);
struct Identity {
    int channel = 0, family = 0, member = 0, minor = 0, major = 0;
    bool esx1() const { return family == 0x71; }
};
std::optional<Identity> parseInquiryReply(const Bytes& sysex);

// F0 42 3g 71 <function> [bank|pattern|song] [packed data] F7.
struct Message {
    int channel = 0;
    Function function{};
    std::vector<int> arguments;   // bank (0..3), or write destination
    Bytes data;                   // unpacked
};
Bytes request(int channel, Function function, std::vector<int> arguments = {});
Bytes dump(int channel, Function function, const Bytes& data, std::vector<int> arguments = {});
// Throws with a reason when the message is an ESX-1 exclusive message that
// does not follow the specification; nullopt for anything else.
std::optional<Message> parse(const Bytes& sysex);
// The data size a dump must have (all-song dumps depend on their own event
// count); a reason when it is wrong, empty when right.
std::string sizeProblem(const Message& message);

// Total number of song events recorded in an all-song image (TABLE15) or a
// song table read from a file: sum of "Num of Events" of the 64 songs.
std::size_t eventCount(const std::uint8_t* songTable);

// The bytes a dump of the given kind carries for a whole .esx file image.
Bytes globalFromFile(const Bytes& file);
Bytes bankFromFile(const Bytes& file, int bank);
Bytes patternFromFile(const Bytes& file, int pattern);
Bytes allSongsFromFile(const Bytes& file);

// Byte-for-byte comparison, grouped by what the bytes are.
struct Difference {
    std::string area;           // "Globali", "Pattern A.01", "Song 1", "Eventi"
    std::size_t offset = 0;     // inside the area
    int expected = -1, actual = -1;   // -1 = missing
};
std::vector<Difference> compareGlobal(const Bytes& expected, const Bytes& actual);
std::vector<Difference> compareBank(int bank, const Bytes& expected, const Bytes& actual);
std::vector<Difference> compareAllSongs(const Bytes& expected, const Bytes& actual);
std::string patternName(int pattern);   // 0 -> "A.01"

// Splits a MIDI byte stream into complete exclusive messages, skipping
// real-time bytes (clock, active sensing) that may sit inside them.
class SysexAssembler {
public:
    // Returns the messages completed by these bytes.
    std::vector<Bytes> feed(const std::uint8_t* bytes, std::size_t size);
    std::size_t pending() const { return current_.size(); }
private:
    Bytes current_;
    bool inside_ = false;
};

}  // namespace esx::hw
