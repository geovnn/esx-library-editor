// ESX-1 exclusive messages for the hardware test tool. Expected bytes are
// written out from the KORG ESX-1 MIDI Implementation 1.1, not computed by
// the code under test.
#include "esx.hpp"
#include "sysex.hpp"

#include <filesystem>
#include <iostream>
#include <random>
#include <stdexcept>

namespace {
using esx::hw::Bytes;
using esx::hw::Function;
int checks = 0;
void check(bool value, const char* why) { ++checks; if (!value) throw std::runtime_error(why); }
template <class F> bool throws(F f) { try { f(); } catch (const std::exception&) { return true; } return false; }

void packing() {
    // NOTE2: bit k of the first byte is the top bit of data byte k.
    check(esx::hw::pack7({0x80, 0x01, 0xff, 0x7f, 0x00, 0x81, 0x40}) == Bytes{0x25, 0x00, 0x01, 0x7f, 0x7f, 0x00, 0x01, 0x40}, "Seven bytes pack into eight");
    check(esx::hw::pack7({0x80, 0x01, 0xff, 0x7f, 0x00, 0x81, 0x40, 0xff, 0x02}) == Bytes{0x25, 0x00, 0x01, 0x7f, 0x7f, 0x00, 0x01, 0x40, 0x01, 0x7f, 0x02}, "A last short group keeps its own top-bit byte");
    check(esx::hw::pack7({}).empty() && esx::hw::unpack7({}).empty(), "No data, no bytes");
    check(esx::hw::packedSize(192) == 220 && esx::hw::packedSize(4280) == 4892 && esx::hw::packedSize(273920) == 313052, "Packed sizes of global, pattern and bank dumps");
    std::mt19937 random(7);
    bool same = true, sized = true, seven = true;
    for (std::size_t n = 0; n < 40; ++n) {
        Bytes data(n);
        for (auto& b : data) b = std::uint8_t(random());
        const auto packed = esx::hw::pack7(data);
        sized &= packed.size() == esx::hw::packedSize(n);
        for (auto b : packed) seven &= b < 0x80;
        same &= esx::hw::unpack7(packed) == data;
    }
    check(same && sized && seven, "Every length packs into 7-bit bytes and back");
    check(throws([] { esx::hw::unpack7({0x00, 0x80}); }), "A byte with the top bit set is refused");
    check(throws([] { esx::hw::unpack7({0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x00}); }), "A group made only of its top-bit byte is refused");
}

void requests() {
    check(esx::hw::inquiryRequest(0) == Bytes{0xf0, 0x7e, 0x00, 0x06, 0x01, 0xf7}, "Device inquiry on channel 1");
    check(esx::hw::inquiryRequest(0x7f) == Bytes{0xf0, 0x7e, 0x7f, 0x06, 0x01, 0xf7}, "Device inquiry on any channel");
    check(esx::hw::request(0, Function::GlobalRequest) == Bytes{0xf0, 0x42, 0x30, 0x71, 0x0e, 0xf7}, "Global data dump request");
    check(esx::hw::request(9, Function::PatternRequest, {2}) == Bytes{0xf0, 0x42, 0x39, 0x71, 0x1c, 0x02, 0xf7}, "Pattern bank C request on channel 10");
    check(esx::hw::request(0, Function::AllSongRequest) == Bytes{0xf0, 0x42, 0x30, 0x71, 0x0b, 0xf7}, "All song data dump request");
    check(esx::hw::request(15, Function::CurrentPatternRequest) == Bytes{0xf0, 0x42, 0x3f, 0x71, 0x10, 0xf7}, "Current pattern request on channel 16");
    check(esx::hw::request(0, Function::CurrentSongRequest) == Bytes{0xf0, 0x42, 0x30, 0x71, 0x0a, 0xf7}, "Current song request");
    check(throws([] { esx::hw::request(16, Function::GlobalRequest); }) && throws([] { esx::hw::request(0, Function::Global); }) &&
          throws([] { esx::hw::request(0, Function::PatternRequest); }) && throws([] { esx::hw::request(0, Function::PatternRequest, {128}); }),
          "Wrong channel, dump functions, missing or oversized arguments are refused");
    const auto id = esx::hw::parseInquiryReply({0xf0, 0x7e, 0x00, 0x06, 0x02, 0x42, 0x71, 0x00, 0x00, 0x00, 0x05, 0x00, 0x01, 0x00, 0xf7});
    check(id && id->esx1() && id->channel == 0 && id->member == 0 && id->minor == 5 && id->major == 1, "Device inquiry reply of an ESX-1");
    check(!esx::hw::parseInquiryReply({0xf0, 0x7e, 0x00, 0x06, 0x02, 0x41, 0x71, 0x00, 0x00, 0x00, 0x05, 0x00, 0x01, 0x00, 0xf7}), "A reply from another maker is not an identity");
    const auto ok = esx::hw::parse({0xf0, 0x42, 0x32, 0x71, 0x23, 0xf7});
    check(ok && ok->channel == 2 && ok->function == Function::DataLoadCompleted && ok->data.empty(), "Data load completed on channel 3");
    check(!esx::hw::parse({0xf0, 0x42, 0x30, 0x58, 0x23, 0xf7}) && !esx::hw::parse({0xf0, 0x7e, 0x00, 0x06, 0x01, 0xf7}), "Messages for other devices are not ESX-1 messages");
    check(throws([] { esx::hw::parse({0xf0, 0x42, 0x30, 0x71, 0x23, 0x00}); }) && throws([] { esx::hw::parse({0xf0, 0x42, 0x30, 0x71, 0x7a, 0xf7}); }) &&
          throws([] { esx::hw::parse({0xf0, 0x42, 0x30, 0x71, 0x23, 0x01, 0xf7}); }),
          "Missing end, unknown function and stray data are reported");
}

// A blank ESX-1 file with every pattern byte random and three song events.
Bytes library() {
    auto file = esx::Document::blank(esx::LibraryFormat::Esx1).serialize();
    std::mt19937 random(11);
    for (std::size_t i = esx::hw::filePatterns; i < esx::hw::filePatterns + 256 * esx::hw::patternBytes; ++i) file[i] = std::uint8_t(random());
    for (std::size_t i = 0x60; i < 0xe0; ++i) file[i] = std::uint8_t(random());
    file[esx::hw::fileSongs + 2 * 528 + 15] = 2;
    file[esx::hw::fileSongs + 9 * 528 + 15] = 1;
    for (std::size_t i = 0; i < 24; ++i) file[esx::hw::fileEvents + i] = std::uint8_t(i * 9 + 1);
    for (std::size_t i = 24; i < 64; ++i) file[esx::hw::fileEvents + i] = 0xee;   // beyond the events in use
    return file;
}

void dumps() {
    const auto file = library();
    const auto global = esx::hw::globalFromFile(file), bank = esx::hw::bankFromFile(file, 3), songs = esx::hw::allSongsFromFile(file);
    check(global.size() == 192 && std::equal(global.begin(), global.end(), file.begin() + 0x20), "Global dump is the 192 bytes at 0x20");
    check(bank.size() == 64 * 4280 && std::equal(bank.begin(), bank.end(), file.begin() + 0x200 + 3 * 64 * 4280), "Bank D is the last 64 patterns from 0x200");
    check(esx::hw::patternFromFile(file, 255) == Bytes(bank.end() - 4280, bank.end()), "Pattern D.64 closes bank D");
    check(esx::hw::eventCount(file.data() + 0x130000) == 3 && songs.size() == 64 * 528 + 24 && std::equal(songs.end() - 24, songs.end(), file.begin() + 0x138400),
          "All-song dump carries the song table and only the events in use");
    const auto blank = esx::Document::blank(esx::LibraryFormat::Esx1Sd).serialize();
    check(esx::hw::allSongsFromFile(blank).size() == 64 * 528, "A new library has no song events");

    const auto bankDump = esx::hw::dump(4, Function::Pattern, bank, {3});
    check(bankDump.size() == 4 + 1 + 1 + 313052 + 1 && Bytes(bankDump.begin(), bankDump.begin() + 6) == Bytes{0xf0, 0x42, 0x34, 0x71, 0x4c, 0x03} && bankDump.back() == 0xf7,
          "Bank D dump header, packed size and end");
    const auto back = esx::hw::parse(bankDump);
    check(back && back->function == Function::Pattern && back->arguments == std::vector<int>{3} && back->data == bank && esx::hw::sizeProblem(*back).empty(), "Bank dump reads back unchanged");
    for (auto [function, data] : {std::pair{Function::Global, global}, std::pair{Function::AllSong, songs}, std::pair{Function::CurrentPattern, esx::hw::patternFromFile(file, 5)}}) {
        const auto m = esx::hw::parse(esx::hw::dump(0, function, data));
        check(m && m->function == function && m->data == data && esx::hw::sizeProblem(*m).empty(), "Global, all-song and current pattern dumps read back unchanged");
    }
    Bytes current(file.begin() + 0x130000 + 2 * 528, file.begin() + 0x130000 + 3 * 528);
    current.insert(current.end(), file.begin() + 0x138400, file.begin() + 0x138400 + 16);
    check(esx::hw::parse(esx::hw::dump(0, Function::CurrentSong, current))->data == current, "Current song dump carries its own two events");
    check(throws([&] { esx::hw::dump(0, Function::Global, Bytes(191)); }) && throws([&] { esx::hw::dump(0, Function::AllSong, Bytes(songs.begin(), songs.end() - 8)); }) &&
          throws([&] { esx::hw::dump(0, Function::CurrentSong, Bytes(current.begin(), current.end() - 8)); }) && throws([&] { esx::hw::dump(0, Function::Pattern, bank, {4}); }) &&
          throws([&] { esx::hw::dump(0, Function::GlobalRequest, global); }),
          "Dumps of the wrong size, bank or kind are refused");
    auto shortGlobal = *esx::hw::parse(esx::hw::dump(0, Function::Global, global));
    shortGlobal.data.pop_back();
    check(!esx::hw::sizeProblem(shortGlobal).empty(), "A received dump of the wrong size is reported");

    check(esx::hw::compareBank(3, bank, bank).empty() && esx::hw::compareGlobal(global, global).empty() && esx::hw::compareAllSongs(songs, songs).empty(), "Identical data has no differences");
    auto changed = bank;
    changed[2 * 4280 + 17] ^= 0x40;
    auto d = esx::hw::compareBank(3, bank, changed);
    check(d.size() == 1 && d[0].area == "Pattern D.03" && d[0].offset == 17 && d[0].expected == bank[2 * 4280 + 17] && d[0].actual == changed[2 * 4280 + 17], "A changed byte names its pattern and offset");
    auto song = songs;
    song[9 * 528 + 4] ^= 1;
    song.back() ^= 1;
    d = esx::hw::compareAllSongs(songs, song);
    check(d.size() == 2 && d[0].area == "Song 10" && d[0].offset == 4 && d[1].area == "Eventi" && d[1].offset == 23, "Song and event differences are told apart");
    d = esx::hw::compareAllSongs(songs, Bytes(songs.begin(), songs.end() - 8));
    check(d.size() == 8 && d[0].area == "Eventi" && d[0].offset == 16 && d[0].actual == -1, "Missing events are reported as missing");
    check(esx::hw::patternName(0) == "A.01" && esx::hw::patternName(63) == "A.64" && esx::hw::patternName(64) == "B.01" && esx::hw::patternName(255) == "D.64", "Pattern names");
}

void assembler() {
    esx::hw::SysexAssembler a;
    const Bytes stream{0x90, 0x24, 0x64, 0xf0, 0x42, 0xf8, 0x30, 0x71, 0xfe, 0x23, 0xf7, 0xf8, 0xf0, 0x42, 0x30};
    auto done = a.feed(stream.data(), 7);
    check(done.empty() && a.pending() == 3, "A message split across packets waits for its end");
    auto rest = a.feed(stream.data() + 7, stream.size() - 7);
    check(rest.size() == 1 && rest[0] == Bytes{0xf0, 0x42, 0x30, 0x71, 0x23, 0xf7} && a.pending() == 3, "Clock and active sensing inside an exclusive are dropped");
    const Bytes abort{0x71, 0x90, 0xf0, 0x7e, 0x00, 0x06, 0x01, 0xf7};
    rest = a.feed(abort.data(), abort.size());
    check(rest.size() == 1 && rest[0] == esx::hw::inquiryRequest(0), "A status byte drops an unfinished exclusive");
}

void factory(const std::filesystem::path& path) {
    const auto doc = esx::Document::load(path);
    const auto file = doc.serialize();
    std::size_t events = 0;
    for (const auto& s : doc.songs()) events += std::size_t(s.events);
    const auto songs = esx::hw::allSongsFromFile(file);
    check(esx::hw::eventCount(file.data() + 0x130000) == events && songs.size() == 64 * 528 + events * 8, "Event count agrees with the document's songs");
    for (int bank = 0; bank < 4; ++bank) {
        const auto data = esx::hw::bankFromFile(file, bank);
        check(esx::hw::parse(esx::hw::dump(0, Function::Pattern, data, {bank}))->data == data, "Factory bank survives a dump");
    }
    check(esx::hw::parse(esx::hw::dump(0, Function::AllSong, songs))->data == songs, "Factory songs survive a dump");
    std::cout << "Factory library: " << events << " song events, all dumps round-trip\n";
}

}  // namespace

int main(int argc, char** argv) {
    try {
        packing();
        requests();
        dumps();
        assembler();
        if (argc == 2) factory(std::filesystem::u8path(argv[1]));
        std::cout << checks << " exclusive message checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "After " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
