#include "esx.hpp"
#include <algorithm>
#include <cstring>

namespace esx {
namespace {
// Signatures that set the two file formats apart: bytes 12-19 of the file
// header and bytes 12-23 of the sample header at 0x1b0000. Every ESX-1 and
// ESX-1SD library examined carries the same values for its model, whatever
// its content, so they identify the format and are not checksums.
struct Signature {std::uint8_t file[8];std::uint8_t samples[4];char version[9];};
constexpr Signature esx1{{0x05,0x26,0x79,0xa4,0x00,0x01,0x00,0x00},{0x87,0x14,0x6f,0x2a},"01000000"};
constexpr Signature esx1Sd{{0x5f,0x0f,0x40,0xb5,0x00,0x02,0x00,0x02},{0x09,0xd6,0x14,0x0a},"02000000"};
const Signature& signature(LibraryFormat format) {return format==LibraryFormat::Esx1Sd?esx1Sd:esx1;}
constexpr std::size_t songBase=0x130000,songBytes=528,sampleHeader=0x1b0000;
void put(std::vector<std::uint8_t>& b,std::size_t at,std::initializer_list<std::uint8_t> values) {std::copy(values.begin(),values.end(),b.begin()+std::ptrdiff_t(at));}
}

std::optional<LibraryFormat> Document::format() const {
    for(const auto format:{LibraryFormat::Esx1,LibraryFormat::Esx1Sd}) {
        const auto& s=signature(format);
        if(std::equal(std::begin(s.file),std::end(s.file),bytes_.begin()+12)) return format;
    }
    return std::nullopt;
}

Document Document::blank(LibraryFormat format) {
    const auto& s=signature(format);
    std::vector<std::uint8_t> b(audioBase+16,0);
    put(b,0,{'K','O','R','G',0,0,0,0x71,'E','S','X',0});
    std::copy(std::begin(s.file),std::end(s.file),b.begin()+12);
    // Global parameters (TABLE13 at 0x20): Memory Protect off so the new
    // library can be written at once, Arp Control Normal, Audio In Stereo,
    // internal clock, all MIDI messages enabled, pitch bend +2, Keyboard 1/2
    // on channels 1/2 and the drums on 10, as in the libraries examined;
    // drum notes (TABLE27) and the control change map (TABLE28) at their
    // documented defaults; the Pattern Set plays A.01..B.64 in order.
    put(b,0x20,{0,0,0,1,0,0x0f,0x0e,0,1,9});
    put(b,0x2a,{0x24,0x26,0x28,0x29,0x2b,0x2a,0x2e,0x31,0x33,0x09,0x0a,0x0b,0x0c});
    put(b,0x37,{89,90,87,88,82,74,71,79,83,5,10,75,7,18,86,85,19,91,81,80,12,92,93,20,13,94,95,21,24,25,26,22,23});
    for(int slot=0;slot<128;++slot) b[0x60+std::size_t(slot)]=std::uint8_t(slot);
    // 64 empty songs: eight spaces, 120.0 BPM, one position playing A.01.
    for(std::size_t song=0;song<std::size_t(songCount);++song) {
        const auto at=songBase+song*songBytes;
        std::fill_n(b.begin()+std::ptrdiff_t(at),8,' ');
        b[at+8]=0x3c;
    }
    // Sample area: signature, no samples, empty slot headers (all 0xff)
    // and the closing block of an empty audio memory.
    put(b,sampleHeader,{'K','O','R','G',0,0,0,0x71,'B','P','S',' '});
    std::copy(std::begin(s.samples),std::end(s.samples),b.begin()+std::ptrdiff_t(sampleHeader+12));
    std::memcpy(b.data()+sampleHeader+16,s.version,8);
    std::fill(b.begin()+0x1b0100,b.begin()+0x1b3f00,0xff);
    put(b,audioBase,{0x80,0x00,0x7f,0xff,0,0,0,0,0x01,0x7f,0xff,0xfe,0x00,0xff,0xff,0xff});
    // 256 Init patterns, exactly as Init Pattern writes them.
    auto d=parse(std::move(b));
    for(std::size_t i=0;i<d.patterns().size();++i) d.resetPattern(i);
    auto bytes=d.serialize();
    return parse(std::move(bytes));
}
} // namespace esx
