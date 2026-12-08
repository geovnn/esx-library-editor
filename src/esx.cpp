#include "esx.hpp"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace esx {
namespace {
constexpr std::uint32_t empty = 0xffffffffu;
struct Reader {
    const std::vector<std::uint8_t>& b;
    void require(std::size_t p, std::size_t n) const {
        if (p > b.size() || n > b.size() - p)
            throw std::runtime_error("File ESX troncato o indirizzo audio fuori dal file.");
    }
    std::uint16_t u16(std::size_t p) const {
        require(p, 2); return (std::uint16_t(b[p]) << 8) | b[p+1];
    }
    std::uint32_t u32(std::size_t p) const {
        require(p, 4); return (std::uint32_t(b[p]) << 24) | (std::uint32_t(b[p+1]) << 16)
            | (std::uint32_t(b[p+2]) << 8) | b[p+3];
    }
    std::string name(std::size_t p) const {
        require(p, 8);
        std::string result;
        for (int i=0; i<8 && b[p+i]; ++i)
            result += b[p+i] >= 32 && b[p+i] != 255 ? char(b[p+i]) : '?';
        while (!result.empty() && result.back() == ' ') result.pop_back();
        return result;
    }
};
double tempo(std::uint16_t v) {
    auto whole = (v >> 7) & 511;
    auto decimal = v & 15;
    return std::clamp(int(whole), 20, 300) + (decimal <= 9 ? decimal * .1 : 0);
}
void le16(std::vector<std::uint8_t>& b, std::uint16_t v) {
    b.push_back(v & 255); b.push_back(v >> 8);
}
void le32(std::vector<std::uint8_t>& b, std::uint32_t v) {
    le16(b, v & 65535); le16(b, v >> 16);
}
void tag(std::vector<std::uint8_t>& b, const char* text) {
    b.insert(b.end(), text, text+4);
}
std::string digits(int v, int width) {
    std::ostringstream s; s << std::setfill('0') << std::setw(width) << v; return s.str();
}
std::size_t nameOffset(int sampleNumber) {
    return sampleNumber < 256 ? 0x1b0100 + std::size_t(sampleNumber)*40
                             : 0x1b2900 + std::size_t(sampleNumber-256)*44;
}
}
std::string Sample::slot() const { return digits(number < 256 ? number : number-256, 3) + (channels == 2 ? "S" : ""); }
std::string Pattern::slot() const { return std::string(1, char('A' + number/64)) + "." + digits(number%64+1, 2); }

Document Document::load(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("Impossibile aprire il file ESX in lettura.");
    auto size = in.tellg();
    if (size < std::streamoff(audioBase+16) || size > std::streamoff(audioBase+16+maxAudioBytes))
        throw std::runtime_error("Dimensione non valida per un file ESX-1.");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char*>(bytes.data()), size))
        throw std::runtime_error("Lettura del file ESX incompleta.");
    auto document = parse(std::move(bytes));
    document.origin_ = std::filesystem::canonical(path);
    return document;
}

Document Document::parse(std::vector<std::uint8_t> bytes) {
    if (bytes.size() < audioBase+16 || bytes.size() > audioBase+16+maxAudioBytes)
        throw std::runtime_error("Dimensione non valida per un file ESX-1.");
    Document d;
    d.bytes_ = std::move(bytes);
    Reader r{d.bytes_};
    const std::array<std::uint8_t,12> magic{'K','O','R','G',0,0,0,0x71,'E','S','X',0};
    if (!std::equal(magic.begin(), magic.end(), d.bytes_.begin()) ||
        !std::equal(magic.begin(), magic.begin()+8, d.bytes_.begin()+0x1b0000))
        throw std::runtime_error("Il file non contiene le firme KORG ESX-1 previste.");
    auto mono = r.u32(0x1b0020), stereo = r.u32(0x1b0024);
    if (mono > 256 || stereo > 128) throw std::runtime_error("Numero di campioni non valido.");
    int actualMono = 0, actualStereo = 0;
    for (int i=0; i<384; ++i) {
        bool st = i>=256;
        auto p = st ? std::size_t(0x1b2900+(i-256)*44) : std::size_t(0x1b0100+i*40);
        auto a = r.u32(p+8), z = r.u32(p+12);
        if (a == empty) continue;
        if (a == z) continue;
        if (z <= a || z-a <= 16 || (z-a-16)%2)
            throw std::runtime_error("Lunghezza audio non valida nello slot " + std::to_string(i) + ".");
        r.require(audioBase+a, z-a);
        Sample s;
        s.number = i; s.channels = st ? 2 : 1; s.name = r.name(p);
        s.frames = (z-a-16)/2; s.pcmOffset[0] = audioBase+a+16;
        if (st) {
            auto a2 = r.u32(p+16), z2 = r.u32(p+20);
            if (a2 == empty || z2 <= a2 || z2-a2 != z-a)
                throw std::runtime_error("Canali stereo di lunghezza diversa nello slot " + s.slot() + ".");
            r.require(audioBase+a2, z2-a2); s.pcmOffset[1] = audioBase+a2+16;
            s.start = r.u32(p+24); s.end = r.u32(p+28); s.rate = r.u32(p+32);
            s.level = d.bytes_[p+38]; s.stretch = d.bytes_[p+40];
        } else {
            s.pcmOffset[1] = s.pcmOffset[0];
            s.start = r.u32(p+16); s.end = r.u32(p+20); s.loop = r.u32(p+24); s.rate = r.u32(p+28);
            s.level = d.bytes_[p+34]; s.stretch = d.bytes_[p+36];
            s.slice = d.bytes_[p+37] || d.bytes_[p+38] || d.bytes_[p+39];
        }
        if (s.rate < 1000 || s.rate > 384000) throw std::runtime_error("Frequenza audio non valida nello slot " + s.slot() + ".");
        if (s.start>s.end || s.end>=s.frames)
            d.warnings_.push_back("Punti inizio/fine fuori dall'audio nello slot " + s.slot());
        if (st) ++actualStereo; else ++actualMono;
        d.samples_.push_back(std::move(s));
        NameBytes name;
        std::copy_n(d.bytes_.begin()+p, 8, name.begin());
        d.names_.push_back(name);
    }
    if (actualMono != int(mono) || actualStereo != int(stereo))
        d.warnings_.push_back("Conteggio dei campioni diverso dai contatori nell'intestazione.");
    if (d.audioBytes() > maxAudioBytes) throw std::runtime_error("Memoria campioni superiore alla capacità ESX-1.");
    for (int i=0; i<256; ++i) {
        auto p = std::size_t(0x200+i*4280);
        Pattern pattern;
        pattern.number=i; pattern.name=r.name(p); pattern.tempo=tempo(r.u16(p+8));
        pattern.bars=(d.bytes_[p+11]&7)+1;
        for (int part=0; part<14; ++part) {
            auto offset = part<9 ? 24+part*34 : part<11 ? 330+(part-9)*274 : 878+(part-11)*32;
            auto pointer=r.u16(p+offset);
            pattern.assignments[part]=pointer;
            if (pointer<384 && std::find(pattern.samples.begin(), pattern.samples.end(), pointer)==pattern.samples.end())
                pattern.samples.push_back(pointer);
        }
        for (auto& sample : d.samples_)
            if (std::find(pattern.samples.begin(),pattern.samples.end(),sample.number)!=pattern.samples.end())
                sample.patterns.push_back(i);
        d.patterns_.push_back(std::move(pattern));
    }
    for (int i=0; i<64; ++i) {
        auto p=std::size_t(0x130000+i*528);
        Song s; s.number=i; s.name=r.name(p); s.tempo=tempo(r.u16(p+8));
        s.length=int(d.bytes_[p+11])+1; s.events=r.u16(p+14);
        d.songs_.push_back(std::move(s));
    }
    d.savedNames_ = d.names_;
    return d;
}

void Document::applyName(std::size_t index, const NameBytes& value) {
    names_.at(index) = value;
    std::vector<std::uint8_t> bytes(value.begin(), value.end());
    samples_.at(index).name = Reader{bytes}.name(0);
}
bool Document::renameSample(std::size_t index, const std::string& input) {
    if(index >= samples_.size()) throw std::runtime_error("Campione non trovato.");
    if(input.empty() || input.size()>8 || std::any_of(input.begin(),input.end(),[](unsigned char c){ return c<32 || c>126; }))
        throw std::runtime_error("Il nome deve contenere da 1 a 8 caratteri stampabili, senza accenti.");
    auto name = input;
    while(!name.empty() && name.back()==' ') name.pop_back();
    if(name.empty()) throw std::runtime_error("Il nome non può contenere soltanto spazi.");
    // Preserve original NUL/space padding when the displayed name hasn't changed.
    if(name == samples_[index].name) return false;
    NameBytes next; next.fill(' '); std::copy(name.begin(),name.end(),next.begin());
    history_.resize(historyPosition_);
    history_.push_back({index,names_[index],next});
    ++historyPosition_; applyName(index,next);
    return true;
}
bool Document::undo() {
    if(!canUndo()) return false;
    const auto& change = history_[--historyPosition_]; applyName(change.index,change.before); return true;
}
bool Document::redo() {
    if(!canRedo()) return false;
    const auto& change = history_[historyPosition_++]; applyName(change.index,change.after); return true;
}
std::vector<std::uint8_t> Document::serialize() const {
    auto result = bytes_;
    for(std::size_t i=0;i<samples_.size();++i)
        std::copy(names_[i].begin(),names_[i].end(),result.begin()+nameOffset(samples_[i].number));
    return result;
}

std::size_t Document::audioBytes() const {
    std::size_t sum=0;
    for (const auto& s : samples_) sum+=std::size_t(s.frames)*s.channels*2;
    return sum;
}
std::int16_t Document::amplitude(const Sample& s, std::size_t frame, int channel) const {
    if (frame>=s.frames || channel<0 || channel>=s.channels) throw std::out_of_range("Frame audio fuori intervallo.");
    Reader r{bytes_}; auto value=r.u16(s.pcmOffset[channel]+frame*2);
    return static_cast<std::int16_t>(value<=32767 ? int(value) : int(value)-65536);
}
std::vector<std::uint8_t> Document::wav(const Sample& s) const {
    auto length=std::size_t(s.frames)*s.channels*2;
    if (length>maxAudioBytes) throw std::runtime_error("Campione audio troppo grande.");
    std::vector<std::uint8_t> result; result.reserve(44+length);
    tag(result,"RIFF"); le32(result,36+static_cast<std::uint32_t>(length)); tag(result,"WAVE");
    tag(result,"fmt "); le32(result,16); le16(result,1); le16(result,s.channels);
    le32(result,s.rate); le32(result,s.rate*s.channels*2); le16(result,s.channels*2); le16(result,16);
    tag(result,"data"); le32(result,static_cast<std::uint32_t>(length));
    for (std::size_t frame=0; frame<s.frames; ++frame)
        for (int ch=0; ch<s.channels; ++ch) le16(result,static_cast<std::uint16_t>(amplitude(s,frame,ch)));
    return result;
}
} // namespace esx
