#include "esx.hpp"
#include <algorithm>
#include <cmath>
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
std::size_t assignmentOffset(int pattern,int part) {
    return 0x200+std::size_t(pattern)*4280+patternPartOffset(part);
}
std::array<std::uint8_t,8> encodeName(const std::string& input) {
    if(input.empty() || input.size()>8 || std::any_of(input.begin(),input.end(),[](unsigned char c){ return c<32 || c>126; }))
        throw std::runtime_error("Il nome deve contenere da 1 a 8 caratteri stampabili, senza accenti.");
    if(input.find_first_not_of(' ')==std::string::npos) throw std::runtime_error("Il nome non può contenere soltanto spazi.");
    std::array<std::uint8_t,8> value; value.fill(' '); std::copy(input.begin(),input.end(),value.begin()); return value;
}
std::string decodeName(const std::array<std::uint8_t,8>& value) {
    std::vector<std::uint8_t> bytes(value.begin(),value.end()); return Reader{bytes}.name(0);
}
void be32(std::vector<std::uint8_t>& b,std::size_t p,std::uint32_t value) {
    for(int i=3;i>=0;--i) { b.at(p+i)=value&255; value>>=8; }
}
void be16(std::vector<std::uint8_t>& b,std::size_t p,std::uint16_t value) {
    b.at(p)=value>>8; b.at(p+1)=value&255;
}
int decodeTune(std::uint16_t raw) {
    const int cents=((raw>>8)&0x7f)*100+(raw&0xff);
    return raw&0x8000?-cents:cents;
}
}
static void decodePatternHeader(Pattern& pattern,const std::uint8_t* f) {
    pattern.bars=(f[11]&7)+1; pattern.swing=f[10]; pattern.beat=(f[11]>>4)&3; pattern.rollType=f[11]>>6;
    pattern.fxChain=f[12]; pattern.lastStep=f[13]+1; pattern.arpScale=f[14]&31; pattern.arpCenter=f[15];
    for(int i=0;i<4;++i) pattern.partStatus[i]=static_cast<std::uint16_t>((f[16+i*2]<<8)|f[17+i*2]);
}
int tuneForRate(std::uint32_t rate) { return static_cast<int>(std::lround(1200*std::log2(rate/44100.))); }
// A tuning that only restates the rate (rounded to the cent) plays at the
// exact rate: the difference is under half a cent.
double Sample::playbackRate() const { return tune==tuneForRate(rate)?double(rate):44100*std::exp2(tune/1200.); }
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
            s.tune = decodeTune(r.u16(p+36));
        } else {
            s.pcmOffset[1] = s.pcmOffset[0];
            s.start = r.u32(p+16); s.end = r.u32(p+20); s.loop = r.u32(p+24); s.rate = r.u32(p+28);
            s.level = d.bytes_[p+34]; s.stretch = d.bytes_[p+36];
            s.tune = decodeTune(r.u16(p+32));
            s.slice = d.bytes_[p+37] || d.bytes_[p+38] || d.bytes_[p+39];
            s.slices = d.bytes_[p+37];
        }
        if (s.rate < 1000 || s.rate > 384000) throw std::runtime_error("Frequenza audio non valida nello slot " + s.slot() + ".");
        if (s.start>s.end || s.end>=s.frames)
            d.warnings_.push_back("Punti inizio/fine fuori dall'audio nello slot " + s.slot());
        if (st) ++actualStereo; else ++actualMono;
        d.samples_.push_back(std::move(s));
        NameBytes name;
        std::copy_n(d.bytes_.begin()+p, 8, name.begin());
        d.names_[i]=name;
    }
    if (actualMono != int(mono) || actualStereo != int(stereo))
        d.warnings_.push_back("Conteggio dei campioni diverso dai contatori nell'intestazione.");
    if (d.audioBytes() > maxAudioBytes) throw std::runtime_error("Memoria campioni superiore alla capacità ESX-1.");
    for (int i=0; i<256; ++i) {
        auto p = std::size_t(0x200+i*4280);
        Pattern pattern;
        pattern.number=i; pattern.name=r.name(p); pattern.tempo=tempo(r.u16(p+8));
        decodePatternHeader(pattern,d.bytes_.data()+p);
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
    d.songs_.resize(songCount);
    for (int i=0; i<songCount; ++i) d.songs_[std::size_t(i)].number=i;
    d.rebuildSongs();
    d.savedNames_ = d.names_;
    d.baseSamples_ = d.samples_;
    return d;
}

void Document::applyName(int number, const NameBytes& value) {
    names_.at(number)=value;
    for(auto& sample:samples_) if(sample.number==number) { sample.name=decodeName(value); return; }
    throw std::runtime_error("Campione non trovato nella cronologia.");
}
bool Document::isModified() const {
    bool changed=slices_!=savedSlices_ || patternOverrides_!=savedPatternOverrides_ || parameters_!=savedParameters_ || ranges_!=savedRanges_ || copies_!=savedCopies_ || assignmentOverrides_!=savedAssignments_ ||
        names_!=savedNames_ || removed_!=savedRemoved_ || imports_.size()!=savedImports_.size();
    for(const auto& item:imports_) {
        auto saved=savedImports_.find(item.first);
        if(saved==savedImports_.end()) { changed=true; break; }
        if(item.second!=saved->second && (item.second->rate!=saved->second->rate || item.second->channels!=saved->second->channels || item.second->pcm!=saved->second->pcm)) {changed=true;break;}
    }
    // History may represent identical contents differently (move out and back,
    // or delete and recreate a saved copy). Only byte changes mark it dirty.
    return changed && serialize()!=(savedBytes_?*savedBytes_:bytes_);
}
void Document::markSaved() {
    auto snapshot=std::make_shared<const std::vector<std::uint8_t>>(serialize());
    savedNames_=names_;savedImports_=imports_;savedRemoved_=removed_;
    savedSlices_=slices_;savedCopies_=copies_;savedRanges_=ranges_;savedParameters_=parameters_;savedAssignments_=assignmentOverrides_;savedBytes_=std::move(snapshot);
    savedPatternOverrides_=patternOverrides_;
}
bool Document::renameSample(std::size_t index, const std::string& input) {
    if(index >= samples_.size()) throw std::runtime_error("Campione non trovato.");
    NameBytes next=encodeName(input);
    auto name=decodeName(next);
    // Preserve original NUL/space padding when the displayed name hasn't changed.
    if(name == samples_[index].name) return false;
    int number=samples_[index].number;
    history_.resize(historyPosition_);
    history_.push_back({{{number,names_.at(number),next,{},{},false,false,{},{}}},{}});
    ++historyPosition_; applyName(number,next);
    return true;
}
std::string patternPartName(int part) {
    static const char* names[]={"Drum 1","Drum 2","Drum 3","Drum 4","Drum 5","Drum 6A","Drum 6B","Drum 7A","Drum 7B","Keyboard 1","Keyboard 2","Stretch 1","Stretch 2","Slice"};
    if(part<0 || part>=14) throw std::runtime_error("Parte del pattern non valida.");
    return names[part];
}
PartFamily patternPartFamily(int part) {
    if(part>=0 && part<9) return PartFamily::Drum;
    if(part>=9 && part<11) return PartFamily::Keyboard;
    if(part>=11 && part<13) return PartFamily::Stretch;
    if(part==13) return PartFamily::Slice;
    throw std::runtime_error("Parte del pattern non valida.");
}
std::size_t patternPartOffset(int part) {
    if(part<0 || part>=14) throw std::runtime_error("Parte del pattern non valida.");
    return part<9?24+std::size_t(part)*34:part<11?330+std::size_t(part-9)*274:878+std::size_t(part-11)*32;
}
std::size_t patternPartSize(int part) {
    if(part<0 || part>=14) throw std::runtime_error("Parte del pattern non valida.");
    return part<9?34:part<11?274:32;
}
bool patternSampleCompatible(int part,const Sample& sample) {
    if(part<0 || part>=14) return false;
    if(part==11 || part==12) return sample.stretch>=0 && sample.stretch<128;
    if(part==13) return sample.channels==1 && sample.slice;
    return true;
}
int patternStereoMaster(const Pattern& pattern,int part) {
    const int master=part==1?0:part==3?2:part==12?11:-1;
    return master>=0 && pattern.assignments[master]>=256 && pattern.assignments[master]<384?master:-1;
}
bool Document::commitPatternHeader(std::size_t index,int field,const std::vector<std::uint8_t>& value) {
    std::vector<std::pair<std::size_t,std::uint8_t>> fields;fields.reserve(value.size());
    for(std::size_t i=0;i<value.size();++i) fields.push_back({std::size_t(field)+i,value[i]});
    return commitPatternBytes(index,fields);
}
// Records the bytes (offsets relative to the pattern) that differ from their
// current value as one undo step.
bool Document::commitPatternBytes(std::size_t index,const std::vector<std::pair<std::size_t,std::uint8_t>>& fields) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const auto base=0x200+index*4280;HistoryEntry entry;std::set<std::size_t> seen;
    for(const auto& [field,value]:fields) {
        if(field>=4280) throw std::runtime_error("Offset del pattern non valido.");
        const auto offset=base+field;
        if(!seen.insert(offset).second) throw std::runtime_error("Byte del pattern modificato due volte nella stessa operazione.");
        const auto it=patternOverrides_.find(offset);const auto before=it==patternOverrides_.end()?bytes_.at(offset):it->second;
        if(before!=value) entry.patternBytes.push_back({offset,before,value});
    }
    if(entry.patternBytes.empty()) return false;
    history_.resize(historyPosition_);history_.push_back(std::move(entry));++historyPosition_;
    applyPatternBytes(history_.back().patternBytes,true);rebuildPatterns();return true;
}
void Document::applyPatternBytes(const std::vector<PatternByteEdit>& changes,bool forward) {
    for(const auto& change:changes) {
        const auto value=forward?change.after:change.before;
        if(value==bytes_.at(change.offset)) patternOverrides_.erase(change.offset);
        else patternOverrides_[change.offset]=value;
    }
}
bool Document::renamePattern(std::size_t index,const std::string& name) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const auto encoded=encodeName(name);if(decodeName(encoded)==patterns_[index].name) return false;
    return commitPatternHeader(index,0,{encoded.begin(),encoded.end()});
}
bool Document::setPatternTempo(std::size_t index,int tenths) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    if(tenths<200 || tenths>3000) throw std::runtime_error("Il tempo deve essere fra 20,0 e 300,0 BPM, con un solo decimale.");
    if(std::abs(patterns_[index].tempo-tenths/10.)<.00001) return false;
    const auto p=0x200+index*4280;
    const auto packed=std::uint16_t(((tenths/10)<<7)|(tenths%10)|(effectiveRawByte(p+9)&0x70));
    return commitPatternHeader(index,8,{static_cast<std::uint8_t>(packed>>8),static_cast<std::uint8_t>(packed&255)});
}
bool Document::setPatternSample(std::size_t index,int part,int number) {
    if(index>=patterns_.size() || part<0 || part>=14) throw std::runtime_error("Pattern o parte non validi.");
    if(number < -1 || number>=384) throw std::runtime_error("Slot campione non valido.");
    const auto value=static_cast<std::uint16_t>(number<0?65535:number),before=patterns_[index].assignments[part];
    if(value==before) return false;
    if(number>=0) {
        const auto sample=std::find_if(samples_.begin(),samples_.end(),[&](const auto& s){return s.number==number;});
        if(sample==samples_.end()) throw std::runtime_error("Lo slot scelto non contiene un campione.");
        if(!patternSampleCompatible(part,*sample)) throw std::runtime_error("La parte richiede un campione Stretch o Slice compatibile.");
    }
    std::vector<AssignmentEdit> changes{{assignmentOffset(static_cast<int>(index),part),before,value}};
    history_.resize(historyPosition_);history_.push_back({{},changes});++historyPosition_;
    applyAssignments(changes,true);rebuildSamples();return true;
}
std::pair<int,int> patternParameterRange(PatternParameter parameter) {
    switch(parameter) {
        case PatternParameter::Length: return {1,8};
        case PatternParameter::Beat: return {0,3};
        case PatternParameter::RollType: return {0,2};
        case PatternParameter::Swing: return {50,75};
        case PatternParameter::FxChain: return {0,3};
        case PatternParameter::LastStep: return {1,16};
        case PatternParameter::ArpScale: return {0,30};
        case PatternParameter::ArpCenterNote: return {0,127};
    }
    throw std::runtime_error("Parametro del pattern non valido.");
}
int Document::patternParameter(std::size_t index,PatternParameter parameter) const {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const auto& p=patterns_[index];
    switch(parameter) {
        case PatternParameter::Length: return p.bars;
        case PatternParameter::Beat: return p.beat;
        case PatternParameter::RollType: return p.rollType;
        case PatternParameter::Swing: return p.swing+50;
        case PatternParameter::FxChain: return p.fxChain;
        case PatternParameter::LastStep: return p.lastStep;
        case PatternParameter::ArpScale: return p.arpScale;
        case PatternParameter::ArpCenterNote: return p.arpCenter;
    }
    throw std::runtime_error("Parametro del pattern non valido.");
}
bool Document::setPatternParameter(std::size_t index,PatternParameter parameter,int value) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const auto range=patternParameterRange(parameter);
    if(value<range.first || value>range.second) {
        static const char* names[]={"Lunghezza","Beat","Roll type","Swing","Catena FX","Last step","Scala arpeggiatore","Nota centrale"};
        throw std::runtime_error(std::string(names[int(parameter)])+": valore fuori intervallo ("+std::to_string(range.first)+"–"+std::to_string(range.second)+").");
    }
    if(patternParameter(index,parameter)==value) return false;
    const auto p=0x200+index*4280;
    // Bytes 10..15 as currently effective; only the parameter's bits change.
    std::vector<std::uint8_t> f(6); for(int i=0;i<6;++i) f[i]=effectiveRawByte(p+10+i);
    auto& b11=f[1];
    switch(parameter) {
        case PatternParameter::Length: b11=static_cast<std::uint8_t>((b11&~7)|(value-1)); break;
        case PatternParameter::Beat: {
            const bool wasTriplet=((b11>>4)&3)>=2,triplet=value>=2;
            b11=static_cast<std::uint8_t>((b11&~0x30)|(value<<4));
            if(wasTriplet!=triplet) f[3]=triplet?11:15;
            break;
        }
        case PatternParameter::RollType: b11=static_cast<std::uint8_t>((b11&0x3f)|(value<<6)); break;
        case PatternParameter::Swing: f[0]=static_cast<std::uint8_t>(value-50); break;
        case PatternParameter::FxChain: f[2]=static_cast<std::uint8_t>(value); break;
        case PatternParameter::LastStep: f[3]=static_cast<std::uint8_t>(value-1); break;
        case PatternParameter::ArpScale: f[4]=static_cast<std::uint8_t>((f[4]&~31)|value); break;
        case PatternParameter::ArpCenterNote: f[5]=static_cast<std::uint8_t>(value); break;
    }
    return commitPatternHeader(index,10,f);
}
std::string patternStatusPartName(int part) {
    return part==14?std::string("Audio In"):patternPartName(part);
}
bool Document::patternSoloMode(std::size_t index) const {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    return patterns_[index].partStatus[0]&0x8000;
}
bool Document::patternPartFlag(std::size_t index,PatternPartFlag flag,int part) const {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    if(part<0 || part>=patternStatusParts) throw std::runtime_error("Parte del pattern non valida.");
    const auto mask=patterns_[index].partStatus[int(flag)];
    if(flag==PatternPartFlag::Mute && (mask&0x8000)) return false;
    return (mask>>part)&1;
}
bool Document::patternPartSoloed(std::size_t index,int part) const {
    if(part<0 || part>=patternStatusParts) throw std::runtime_error("Parte del pattern non valida.");
    return patternSoloMode(index) && !((patterns_[index].partStatus[0]>>part)&1);
}
bool Document::setPatternPartFlag(std::size_t index,PatternPartFlag flag,int part,bool on) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    if(part<0 || part>=patternStatusParts) throw std::runtime_error("Parte del pattern non valida.");
    if(flag==PatternPartFlag::Mute && patternSoloMode(index))
        throw std::runtime_error("Il pattern è salvato in modalità Solo: il mute delle parti non è modificabile finché resta attivo il Solo.");
    if(patternPartFlag(index,flag,part)==on) return false;
    const int field=16+int(flag)*2;
    auto mask=static_cast<std::uint16_t>(patterns_[index].partStatus[int(flag)]^(1u<<part));
    return commitPatternHeader(index,field,{static_cast<std::uint8_t>(mask>>8),static_cast<std::uint8_t>(mask&255)});
}
std::string patternStepRowName(int row) {
    if(row==15) return "Accent";
    if(row<0 || row>15) throw std::runtime_error("Riga step non valida.");
    return patternStatusPartName(row);
}
bool patternRowHasNotes(int row) {
    if(row<0 || row>=patternStepRows) throw std::runtime_error("Riga step non valida.");
    return row==9 || row==10;
}
bool patternRowHasGates(int row) {return patternRowHasNotes(row) || row==14;}
double patternGateSteps(int gate) {
    if(gate<0 || gate>255) throw std::runtime_error("Gate non valido.");
    if(gate<128) return (gate+1)*0.25;
    if(gate<192) return 32+(gate-127)*0.5;
    return 64+(gate-191);
}
std::string patternGateLabel(int gate) {
    const int hundredths=int(std::lround(patternGateSteps(gate)*100));
    const auto cents=std::to_string(hundredths%100);
    return std::to_string(hundredths/100)+","+(cents.size()<2?"0":"")+cents;
}
std::string patternNoteName(int note) {
    if(note<0 || note>127) throw std::runtime_error("Nota non valida.");
    static const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    return names[note%12]+std::to_string(note/12-1);
}
// Offset inside the pattern of the 16-byte step bitmap (or, for Keyboard rows,
// of the 128 per-step note bytes).
static std::size_t patternStepOffset(int row) {
    if(row<0 || row>=patternStepRows) throw std::runtime_error("Riga step non valida.");
    if(row<9) return 24+std::size_t(row)*34+18;
    if(row<11) return 330+std::size_t(row-9)*274+18;
    if(row<14) return 878+std::size_t(row-11)*32+16;
    return row==14?974+12:1130+2;
}
// Offset of the 128 gate bytes (TABLE7 146..273, TABLE9 28..155).
static std::size_t patternGateOffset(int row) {
    if(!patternRowHasGates(row)) throw std::runtime_error(patternStepRowName(row)+" non ha gate.");
    return row==14?974+28:330+std::size_t(row-9)*274+146;
}
PatternSteps Document::patternSteps(std::size_t index,int row) const {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const auto base=0x200+index*4280+patternStepOffset(row);PatternSteps steps;
    if(patternRowHasNotes(row)) {
        for(int s=0;s<patternStepCount;++s) steps[s]=!(effectiveRawByte(base+s)&0x80);
        return steps;
    }
    for(int b=0;b<16;++b) {const auto value=effectiveRawByte(base+b);for(int bit=0;bit<8;++bit) steps[b*8+bit]=(value>>bit)&1;}
    return steps;
}
bool Document::setPatternSteps(std::size_t index,int row,const PatternSteps& steps) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    if(patternRowHasNotes(row)) {
        // Only the on/off bit changes: off steps keep their pitch.
        std::vector<PatternStepEdit> edits;
        for(int s=0;s<patternStepCount;++s) edits.push_back({s,steps[s],{},{}});
        return editPatternSteps(index,row,edits);
    }
    std::vector<std::uint8_t> bytes(16,0);
    for(int s=0;s<patternStepCount;++s) if(steps[s]) bytes[s/8]|=std::uint8_t(1u<<(s%8));
    return commitPatternHeader(index,int(patternStepOffset(row)),bytes);
}
bool Document::setPatternStep(std::size_t index,int row,int step,bool on) {
    if(step<0 || step>=patternStepCount) throw std::runtime_error("Step non valido.");
    auto steps=patternSteps(index,row);
    if(steps[step]==on) return false;
    steps[step]=on;return setPatternSteps(index,row,steps);
}
PatternStep Document::patternStep(std::size_t index,int row,int step) const {
    if(step<0 || step>=patternStepCount) throw std::runtime_error("Step non valido.");
    PatternStep result;result.on=patternSteps(index,row)[step];
    const auto base=0x200+index*4280;
    if(patternRowHasNotes(row)) result.note=effectiveRawByte(base+patternStepOffset(row)+step)&0x7f;
    if(patternRowHasGates(row)) result.gate=effectiveRawByte(base+patternGateOffset(row)+step);
    return result;
}
bool Document::editPatternSteps(std::size_t index,int row,const std::vector<PatternStepEdit>& edits) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const bool notes=patternRowHasNotes(row),gates=patternRowHasGates(row);
    const auto name=patternStepRowName(row);const auto base=0x200+index*4280;
    // Bitmap rows: work on the 16 bytes, then write them once.
    std::vector<std::uint8_t> bitmap;
    if(!notes) for(int b=0;b<16;++b) bitmap.push_back(effectiveRawByte(base+patternStepOffset(row)+b));
    std::map<std::size_t,std::uint8_t> fields;std::set<int> steps;
    for(const auto& edit:edits) {
        if(edit.step<0 || edit.step>=patternStepCount) throw std::runtime_error("Step non valido.");
        if(!steps.insert(edit.step).second) throw std::runtime_error("Step modificato due volte nella stessa operazione.");
        if(edit.note && !notes) throw std::runtime_error(name+" non ha note.");
        if(edit.gate && !gates) throw std::runtime_error(name+" non ha gate.");
        if(edit.note && (*edit.note<0 || *edit.note>127)) throw std::runtime_error("La nota deve essere fra C-1 e G9 (0–127).");
        if(edit.gate && (*edit.gate<0 || *edit.gate>255)) throw std::runtime_error("Gate non valido.");
        if(notes) {
            const auto field=patternStepOffset(row)+std::size_t(edit.step);const auto current=effectiveRawByte(base+field);
            const bool on=edit.on.value_or(!(current&0x80));const int note=edit.note.value_or(current&0x7f);
            fields[field]=std::uint8_t((on?0:0x80)|note);
        } else if(edit.on) {
            auto& byte=bitmap[std::size_t(edit.step/8)];const auto bit=std::uint8_t(1u<<(edit.step%8));
            byte=*edit.on?std::uint8_t(byte|bit):std::uint8_t(byte&~bit);
        }
        if(edit.gate) fields[patternGateOffset(row)+std::size_t(edit.step)]=std::uint8_t(*edit.gate);
    }
    if(!notes) for(int b=0;b<16;++b) fields[patternStepOffset(row)+std::size_t(b)]=bitmap[std::size_t(b)];
    return commitPatternBytes(index,{fields.begin(),fields.end()});
}
namespace {
struct PartField {std::size_t offset;int shift,bits;};
// Byte offset (inside the pattern) and bit field of a row parameter.
std::optional<PartField> partField(int row,PartParameter parameter) {
    using P=PartParameter;
    if(row<0 || row>=patternStepRows) throw std::runtime_error("Riga step non valida.");
    if(row==15) {
        if(parameter==P::Level) return PartField{1130,0,8};
        if(parameter==P::MotionStatus) return PartField{1131,0,8};
        return std::nullopt;
    }
    // Byte positions per family: Drum, Keyboard, Stretch/Slice, Audio In (-1 = absent).
    struct Layout {int pitch,glide,filter,cutoff,resonance,egInt,level,pan,egTime,start,flags,mod,speed,depth,motion;};
    static constexpr Layout drum{8,-1,4,5,6,7,9,10,11,12,13,14,15,16,17},keyboard{-1,4,5,6,7,8,9,10,11,12,13,14,15,16,17},
                            stretch{6,-1,2,3,4,5,7,8,9,10,11,12,13,14,15},audio{-1,-1,0,1,2,3,4,5,6,-1,7,8,9,10,11};
    const Layout& l=row<9?drum:row<11?keyboard:row<14?stretch:audio;
    const std::size_t base=row<9?24+std::size_t(row)*34:row<11?330+std::size_t(row-9)*274:row<14?878+std::size_t(row-11)*32:974;
    auto at=[&](int byte,int shift=0,int bits=8)->std::optional<PartField>{if(byte<0) return std::nullopt;return PartField{base+std::size_t(byte),shift,bits};};
    switch(parameter) {
        case P::Pitch: return at(l.pitch);
        case P::Glide: return at(l.glide);
        case P::StartPoint: return at(l.start);
        case P::Level: return at(l.level);
        case P::Pan: return at(l.pan);
        case P::Reverse: return row==14?std::nullopt:at(l.flags,5,1); // Audio In bit 5 is reserved
        case P::Roll: return at(l.flags,3,1);
        case P::FilterType: return at(l.filter);
        case P::Cutoff: return at(l.cutoff);
        case P::Resonance: return at(l.resonance);
        case P::EgIntensity: return at(l.egInt);
        case P::AmpEg: return at(l.flags,4,1);
        case P::EgTime: return at(l.egTime);
        case P::ModType: return at(l.mod,4,3);
        case P::ModDest: return at(l.mod,0,3);
        case P::ModSpeed: return at(l.speed);
        case P::ModDepth: return at(l.depth);
        case P::BpmSync: return at(l.mod,7,1);
        case P::FxSend: return at(l.flags,2,1);
        case P::FxSelect: return at(l.flags,0,2);
        case P::MotionStatus: return at(l.motion);
    }
    return std::nullopt;
}
}
bool patternPartHasParameter(int row,PartParameter parameter) {return partField(row,parameter).has_value();}
std::pair<int,int> patternPartParameterRange(int row,PartParameter parameter) {
    using P=PartParameter;
    if(!partField(row,parameter)) throw std::runtime_error(patternStepRowName(row)+" non ha questo parametro.");
    switch(parameter) {
        case P::Reverse: case P::Roll: case P::AmpEg: case P::BpmSync: case P::FxSend: return {0,1};
        case P::FilterType: return {0,3};
        case P::ModType: return {0,4};
        case P::ModDest: return row==14?std::pair{1,3}:std::pair{0,3};
        case P::FxSelect: return {0,2};
        case P::MotionStatus: return {0,2};
        default: return {0,127};
    }
}
bool patternPartParameterValid(int row,PartParameter parameter,int value) {
    const auto range=patternPartParameterRange(row,parameter);
    if(value<range.first || value>range.second) return false;
    return !(row==15 && parameter==PartParameter::MotionStatus && value==1); // Accent: Off or TrigHold
}
int Document::patternPartParameter(std::size_t index,int row,PartParameter parameter) const {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const auto field=partField(row,parameter);
    if(!field) throw std::runtime_error(patternStepRowName(row)+" non ha questo parametro.");
    return (effectiveRawByte(0x200+index*4280+field->offset)>>field->shift)&((1<<field->bits)-1);
}
bool Document::setPatternPartParameter(std::size_t index,int row,PartParameter parameter,int value) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const auto field=partField(row,parameter);
    if(!field) throw std::runtime_error(patternStepRowName(row)+" non ha questo parametro.");
    if(!patternPartParameterValid(row,parameter,value)) throw std::runtime_error("Valore non valido per "+patternStepRowName(row)+".");
    const auto current=effectiveRawByte(0x200+index*4280+field->offset);
    const int mask=((1<<field->bits)-1)<<field->shift;
    const auto next=std::uint8_t((current&~mask)|(value<<field->shift));
    return commitPatternHeader(index,int(field->offset),{next});
}
bool patternPartHasSlice(int row) {return row>=0 && row<11;}
namespace {
std::size_t sliceOffset(int row) {
    if(!patternPartHasSlice(row)) throw std::runtime_error(patternStepRowName(row)+" non ha il numero di slice.");
    return patternPartOffset(row)+2;
}
}
int Document::patternPartSlice(std::size_t index,int row) const {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const auto value=effectiveRawByte(0x200+index*4280+sliceOffset(row));
    return value&0x80?-1:int(value);
}
int Document::patternPartSliceCount(std::size_t index,int row) const {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    sliceOffset(row);
    const int number=patterns_[index].assignments[std::size_t(row)];
    for(const auto& sample:samples_) if(sample.number==number) return sample.channels==1 && sample.slice?sample.slices:0;
    return 0;
}
int Document::sampleSliceSteps(const Sample& sample) const {
    if(sample.channels!=1 || !sample.slice || sample.number<0 || sample.number>=256) return 0;
    return sliceData(sample.number).flags[2];
}
std::vector<SampleSlice> Document::sampleSlices(const Sample& sample) const {
    std::vector<SampleSlice> result;
    if(sample.channels!=1 || !sample.slice || sample.slices<=0 || sample.number<0 || sample.number>=256) return result;
    const auto data=sliceData(sample.number);
    const auto field=[&](std::size_t p) {return std::uint32_t(data.table[p])<<24|std::uint32_t(data.table[p+1])<<16|std::uint32_t(data.table[p+2])<<8|data.table[p+3];};
    const int steps=data.flags[2];
    for(int i=0;i<std::min(sample.slices,128);++i) {
        SampleSlice slice{field(std::size_t(i)*16),field(std::size_t(i)*16+8)};
        if(steps>0 && sample.frames>0) slice.step=std::min(steps-1,int(std::lround(double(slice.start)*steps/sample.frames)));
        result.push_back(slice);
    }
    return result;
}
bool Document::setPatternPartSlice(std::size_t index,int row,int slice) {
    const auto offset=sliceOffset(row);
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const int count=patternPartSliceCount(index,row);
    if(count<=0) throw std::runtime_error(patternStepRowName(row)+": il numero di slice richiede un campione Slice assegnato alla parte.");
    if(slice<-1 || slice>=count) throw std::runtime_error("Il campione ha "+std::to_string(count)+" slice: scegli All o una slice da 1 a "+std::to_string(count)+".");
    const auto current=effectiveRawByte(0x200+index*4280+offset);
    const auto next=slice<0?std::uint8_t(current|0x80):std::uint8_t(slice);
    return commitPatternHeader(index,int(offset),{next});
}
std::string patternEffectTypeName(int type) {
    static const char* names[]={"Reverb","BPM Sync Delay","Short Delay","Mod Delay","Grain Shifter","Cho/Flg","Phaser","Ring Mod",
        "Talking Mod","Pitch Shifter","Compressor","Distortion","Decimator","EQ","LPF","HPF"};
    if(type<0 || type>=patternEffectTypes) throw std::runtime_error("Tipo di effetto non valido.");
    return names[type];
}
std::string patternEffectEditName(int type,int edit) {
    static const char* names[][2]={{"Time","Level"},{"Time","Depth"},{"Time","Depth"},{"Time","Depth"},{"Speed","Depth"},{"LFO Rate","Depth"},
        {"LFO Rate","Depth"},{"Frequency","Balance"},{"Formant","Offset"},{"Pitch","Balance"},{"Sensitivity","Attack"},{"Gain","Level"},
        {"Sampling Freq","Sampling Bit"},{"Low Gain (80Hz)","High Gain (12kHz)"},{"Cutoff Freq","Resonance"},{"Cutoff Freq","Resonance"}};
    if(type<0 || type>=patternEffectTypes) throw std::runtime_error("Tipo di effetto non valido.");
    if(edit!=1 && edit!=2) throw std::runtime_error("Edit dell'effetto non valido.");
    return names[type][edit-1];
}
std::string patternEffectEditText(int type,int edit,int value) {
    if(value<0 || value>127) throw std::runtime_error("Valore dell'effetto non valido.");
    patternEffectEditName(type,edit);
    const bool isSigned=(type==13) || (type==8 && edit==2);
    if(isSigned) {const int v=value-64;return v>0?"+"+std::to_string(v):std::to_string(v);}
    if((type==1 || type==3) && edit==1) {
        static const char* divisions[]={"1/64","1/32","1/24","1/16","1/12","1/8","1/6","3/16","1/4","1/3","3/8","1/2","3/4","1/1"};
        return divisions[value*14/128];
    }
    return std::to_string(value);
}
int Document::patternEffectParameter(std::size_t index,int effect,EffectParameter parameter) const {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    if(effect<0 || effect>=patternEffectCount) throw std::runtime_error("Effetto non valido.");
    return effectiveRawByte(0x200+index*4280+1148+std::size_t(effect)*4+std::size_t(parameter));
}
bool Document::setPatternEffectParameter(std::size_t index,int effect,EffectParameter parameter,int value) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    if(effect<0 || effect>=patternEffectCount) throw std::runtime_error("Effetto non valido.");
    const int maximum=parameter==EffectParameter::Type?patternEffectTypes-1:parameter==EffectParameter::Motion?1:127;
    if(value<0 || value>maximum) throw std::runtime_error("Valore non valido per FX"+std::to_string(effect+1)+".");
    return commitPatternHeader(index,1148+effect*4+int(parameter),{std::uint8_t(value)});
}
namespace {
// Parameter recorded by a motion operation of a part (TABLE25 low 5 bits).
std::optional<PartParameter> motionPartParameter(int low) {
    using P=PartParameter;
    switch(low) {
        case 0x03: return P::Glide;case 0x04: return P::Pitch;case 0x05: return P::FilterType;case 0x06: return P::Cutoff;
        case 0x07: return P::Resonance;case 0x08: return P::EgIntensity;case 0x09: return P::StartPoint;case 0x0a: return P::Level;
        case 0x0b: return P::Pan;case 0x0c: return P::EgTime;case 0x0d: return P::AmpEg;case 0x0e: return P::Roll;case 0x0f: return P::Reverse;
        case 0x10: return P::FxSend;case 0x11: return P::FxSelect;case 0x12: return P::ModType;case 0x13: return P::ModDepth;
        case 0x14: return P::ModSpeed;case 0x15: return P::ModDest;case 0x16: return P::BpmSync;
        default: return std::nullopt;
    }
}
const char* motionParameterName(PartParameter parameter) {
    using P=PartParameter;
    switch(parameter) {
        case P::Pitch: return "Pitch";case P::Glide: return "Glide";case P::StartPoint: return "Start Point";case P::Level: return "Level";
        case P::Pan: return "Pan";case P::Reverse: return "Reverse";case P::Roll: return "Roll";case P::FilterType: return "Filter Type";
        case P::Cutoff: return "Cutoff";case P::Resonance: return "Resonance";case P::EgIntensity: return "EG Int";case P::AmpEg: return "Amp EG";
        case P::EgTime: return "EG Time";case P::ModType: return "Mod Type";case P::ModDest: return "Mod Dest";case P::ModSpeed: return "Mod Speed";
        case P::ModDepth: return "Mod Depth";case P::BpmSync: return "BPM Sync";case P::FxSend: return "FX Send";case P::FxSelect: return "FX Select";
        case P::MotionStatus: return "Motion";
    }
    return "";
}
// The recorded parameter of a part operation, if it is recordable for that row.
std::optional<PartParameter> motionParameter(int operation) {
    if(operation==0x1e0) return PartParameter::Level;
    const int row=patternMotionRow(operation);
    if(row<0 || row>14) return std::nullopt;
    const auto parameter=motionPartParameter(operation&0x1f);
    if(!parameter || !patternPartHasParameter(row,*parameter)) return std::nullopt;
    return parameter;
}
}
int patternMotionRow(int operation) {
    if(operation<0 || operation>=0x1e4) return -1;
    if(operation>=0x1e0) return 15;
    return operation>>5;
}
std::optional<PartParameter> patternMotionParameter(int operation) {return motionParameter(operation);}
int patternMotionEffect(int operation) {
    if(operation<0x1e4 || operation>=0x1f0) return -1;
    const int edit=(operation-0x1e4)%4;
    return edit==1 || edit==2?(operation-0x1e4)/4:-1;
}
std::string patternMotionName(int operation) {
    const int fx=patternMotionEffect(operation);
    if(fx>=0) return "FX"+std::to_string(fx+1)+" · Edit "+std::to_string((operation-0x1e4)%4);
    const auto parameter=motionParameter(operation);
    if(!parameter) throw std::runtime_error("Parametro di motion sequence non riconosciuto.");
    return patternStepRowName(patternMotionRow(operation))+" · "+motionParameterName(*parameter);
}
std::string patternMotionValueText(int operation,int value) {
    using P=PartParameter;
    if(value<0 || value>127) throw std::runtime_error("Valore di motion sequence non valido.");
    if(patternMotionEffect(operation)>=0) return std::to_string(value);
    const auto parameter=motionParameter(operation);
    if(!parameter) throw std::runtime_error("Parametro di motion sequence non riconosciuto.");
    auto signedText=[](int v){return v>0?"+"+std::to_string(v):std::to_string(v);};
    switch(*parameter) {
        case P::Pitch: case P::EgIntensity: case P::ModDepth: return signedText(value-64);
        case P::Pan: return value==64?"C":value<64?"L"+std::to_string(64-value):"R"+std::to_string(value-64);
        case P::Glide: return value==0?"Off":std::to_string(value);
        case P::AmpEg: return value>=64?"EG":"Gate";
        case P::Roll: case P::Reverse: case P::FxSend: case P::BpmSync: return value>=64?"On":"Off";
        case P::FilterType: {static const char* n[]={"LPF","HPF","BPF","BPF+"};return n[value/32];}           // *T1-2
        case P::FxSelect: return "FX"+std::to_string(value*3/128+1);                                         // *T1-3
        case P::ModType: {static const char* n[]={"Saw","Squ","Tri","S&H"};return value>=64?"EG":n[value/16];} // *T1-4
        case P::ModDest: {
            if(patternMotionRow(operation)==14) return value<64?"Cutoff":value<96?"Amp":"Pan";              // *T1-7
            static const char* n[]={"Pitch","Cutoff","Amp","Pan"};return n[value/32];                        // *T1-5
        }
        default: return std::to_string(value);
    }
}
std::vector<int> patternMotionOperations() {
    std::vector<int> result;
    for(int op=0;op<0x1f0;++op) {
        if(patternMotionEffect(op)>=0 || (op<0x1e4 && motionParameter(op))) result.push_back(op);
    }
    return result;
}
namespace {
using MotionBlock=std::array<std::uint8_t,130>;
MotionBlock emptyMotionBlock() {MotionBlock b;b.fill(0x80);b[0]=b[1]=0xff;return b;}
}
int Document::addPatternMotion(std::size_t index,int operation) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const auto recordable=patternMotionOperations();
    if(!std::binary_search(recordable.begin(),recordable.end(),operation)) throw std::runtime_error("Questo parametro non si può registrare nella motion sequence.");
    const auto base=0x200+index*4280+1160;
    std::vector<MotionBlock> blocks;
    for(int slot=0;slot<patternMotionSlots;++slot) {
        MotionBlock b;for(std::size_t i=0;i<b.size();++i) b[i]=effectiveRawByte(base+std::size_t(slot)*130+i);
        const int op=(b[0]<<8)|b[1];
        if(op==patternMotionEmpty) continue;
        if(op==operation) throw std::runtime_error(patternMotionName(operation)+" ha già una motion sequence.");
        blocks.push_back(b);
    }
    if(blocks.size()>=std::size_t(patternMotionSlots)) throw std::runtime_error("Il pattern ha già 24 motion sequence, il massimo della ESX-1.");
    MotionBlock added=emptyMotionBlock();added[0]=std::uint8_t(operation>>8);added[1]=std::uint8_t(operation&255);
    auto at=std::find_if(blocks.begin(),blocks.end(),[&](const MotionBlock& b){return ((b[0]<<8)|b[1])>operation;});
    const int slot=int(at-blocks.begin());blocks.insert(at,added);
    std::vector<std::pair<std::size_t,std::uint8_t>> fields;
    for(int s=0;s<patternMotionSlots;++s) {
        const auto b=std::size_t(s)<blocks.size()?blocks[std::size_t(s)]:emptyMotionBlock();
        for(std::size_t i=0;i<b.size();++i) fields.push_back({1160+std::size_t(s)*130+i,b[i]});
    }
    // Switch the Motion of the part (Smooth) or effect on, so the ESX-1 plays it.
    const int fx=patternMotionEffect(operation),row=patternMotionRow(operation);
    if(fx>=0) {if(patternEffectParameter(index,fx,EffectParameter::Motion)==0) fields.push_back({1148+std::size_t(fx)*4+3,1});}
    else {
        const auto field=partField(row,PartParameter::MotionStatus);
        if(field && patternPartParameter(index,row,PartParameter::MotionStatus)==0) fields.push_back({field->offset,std::uint8_t(row==15?2:1)});
    }
    commitPatternBytes(index,fields);
    return slot;
}
bool Document::removePatternMotion(std::size_t index,int slot) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    if(slot<0 || slot>=patternMotionSlots) throw std::runtime_error("Motion sequence non valida.");
    const auto base=0x200+index*4280+1160;
    std::vector<MotionBlock> blocks;bool found=false;
    for(int s=0;s<patternMotionSlots;++s) {
        MotionBlock b;for(std::size_t i=0;i<b.size();++i) b[i]=effectiveRawByte(base+std::size_t(s)*130+i);
        if(((b[0]<<8)|b[1])==patternMotionEmpty) continue;
        if(s==slot) {found=true;continue;}
        blocks.push_back(b);
    }
    if(!found) throw std::runtime_error("Motion sequence vuota.");
    std::vector<std::pair<std::size_t,std::uint8_t>> fields;
    for(int s=0;s<patternMotionSlots;++s) {
        const auto b=std::size_t(s)<blocks.size()?blocks[std::size_t(s)]:emptyMotionBlock();
        for(std::size_t i=0;i<b.size();++i) fields.push_back({1160+std::size_t(s)*130+i,b[i]});
    }
    return commitPatternBytes(index,fields);
}
std::vector<PatternMotion> Document::patternMotions(std::size_t index) const {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    std::vector<PatternMotion> result;
    for(int slot=0;slot<patternMotionSlots;++slot) {
        const auto base=0x200+index*4280+1160+std::size_t(slot)*130;
        const int operation=(effectiveRawByte(base)<<8)|effectiveRawByte(base+1);
        if(operation==patternMotionEmpty) continue;
        PatternMotion motion;motion.slot=slot;motion.operation=operation;
        for(int s=0;s<patternStepCount;++s) {const auto v=effectiveRawByte(base+2+std::size_t(s));motion.values[std::size_t(s)]=v&0x80?-1:v;}
        result.push_back(motion);
    }
    return result;
}
bool Document::editPatternMotion(std::size_t index,int slot,const std::vector<PatternMotionEdit>& edits) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    if(slot<0 || slot>=patternMotionSlots) throw std::runtime_error("Motion sequence non valida.");
    const std::size_t field=1160+std::size_t(slot)*130,base=0x200+index*4280+field;
    if(((effectiveRawByte(base)<<8)|effectiveRawByte(base+1))==patternMotionEmpty) throw std::runtime_error("Motion sequence vuota.");
    std::vector<std::pair<std::size_t,std::uint8_t>> fields;std::set<int> steps;
    for(const auto& edit:edits) {
        if(edit.step<0 || edit.step>=patternStepCount) throw std::runtime_error("Step non valido.");
        if(edit.value<-1 || edit.value>127) throw std::runtime_error("I valori della motion sequence vanno da 0 a 127.");
        if(!steps.insert(edit.step).second) throw std::runtime_error("Step modificato due volte nella stessa operazione.");
        const auto current=effectiveRawByte(base+2+std::size_t(edit.step));
        // Clearing keeps the last value in the low bits, as the instrument does.
        fields.push_back({field+2+std::size_t(edit.step),edit.value<0?std::uint8_t(current|0x80):std::uint8_t(edit.value)});
    }
    return commitPatternBytes(index,fields);
}
bool Document::undo() {
    if(!canUndo()) return false;
    const auto& batch=history_[historyPosition_-1];
    for(auto i=batch.samples.rbegin();i!=batch.samples.rend();++i) applyEdit(*i,false);
    applyPatternBytes(batch.patternBytes,false);
    applyAssignments(batch.assignments,false);
    rebuildSamples(); --historyPosition_; return true;
}
bool Document::redo() {
    if(!canRedo()) return false;
    const auto& batch=history_[historyPosition_];
    for(const auto& edit:batch.samples) applyEdit(edit,true);
    applyPatternBytes(batch.patternBytes,true);
    applyAssignments(batch.assignments,true);
    rebuildSamples(); ++historyPosition_; return true;
}
void Document::applyEdit(const Edit& change,bool forward) {
    if(change.changesSlices) {
        const auto& data=forward?change.afterSlices:change.beforeSlices;
        if(data) slices_[change.number]=data; else slices_.erase(change.number);
    }
    if(change.changesParameters) {
        const auto& parameters=forward?change.afterParameters:change.beforeParameters;
        if(parameters) parameters_.insert_or_assign(change.number,*parameters); else parameters_.erase(change.number);
    }
    if(change.changesRange) {
        const auto& range=forward?change.afterRange:change.beforeRange;
        if(range) ranges_.insert_or_assign(change.number,*range); else ranges_.erase(change.number);
    }
    const auto& name=forward?change.after:change.before;
    // Pure renames (and range/parameter edits) keep audio, copies and removal state.
    if(change.before && change.after && !change.beforeAudio && !change.afterAudio && !change.beforeCopy && !change.afterCopy
       && change.beforeRemoved==change.afterRemoved) { applyName(change.number,*name); return; }
    const auto& audio=forward?change.afterAudio:change.beforeAudio;
    if(audio) imports_[change.number]=audio; else imports_.erase(change.number);
    if(name) names_[change.number]=*name; else names_.erase(change.number);
    if(forward?change.afterRemoved:change.beforeRemoved) removed_.insert(change.number); else removed_.erase(change.number);
    const auto& copy=forward?change.afterCopy:change.beforeCopy;
    if(copy) copies_[change.number]=copy; else copies_.erase(change.number);
}
void Document::applyAssignments(const std::vector<AssignmentEdit>& changes,bool forward) {
    Reader r{bytes_};
    for(const auto& change:changes) {
        auto value=forward?change.after:change.before;
        if(value==r.u16(change.offset)) assignmentOverrides_.erase(change.offset);
        else assignmentOverrides_[change.offset]=value;
    }
    rebuildPatterns();
}
void Document::rebuildPatterns() {
    Reader r{bytes_};
    for(auto& pattern:patterns_) {
        const auto header=0x200+std::size_t(pattern.number)*4280;
        std::vector<std::uint8_t> fields(bytes_.begin()+header,bytes_.begin()+header+24);
        for(int i=0;i<24;++i) {auto it=patternOverrides_.find(header+i);if(it!=patternOverrides_.end()) fields[i]=it->second;}
        pattern.name=Reader{fields}.name(0);pattern.tempo=tempo(Reader{fields}.u16(8));
        decodePatternHeader(pattern,fields.data());
        pattern.samples.clear();
        for(int part=0;part<14;++part) {
            auto offset=assignmentOffset(pattern.number,part);
            auto override=assignmentOverrides_.find(offset);
            auto value=override==assignmentOverrides_.end()?r.u16(offset):override->second;
            pattern.assignments[part]=value;
            if(value<384 && std::find(pattern.samples.begin(),pattern.samples.end(),value)==pattern.samples.end())
                pattern.samples.push_back(value);
        }
    }
    rebuildSongs();
}
void Document::rebuildSamples() {
    samples_=baseSamples_;
    samples_.erase(std::remove_if(samples_.begin(),samples_.end(),[this](const auto& s){return removed_.count(s.number)!=0;}),samples_.end());
    for(const auto& entry:copies_) {
        auto s=entry.second->metadata; s.number=entry.first;
        auto existing=std::find_if(samples_.begin(),samples_.end(),[&](const auto& old){return old.number==s.number;});
        if(existing==samples_.end()) samples_.push_back(std::move(s)); else *existing=std::move(s);
    }
    for(const auto& entry:imports_) {
        const auto& audio=*entry.second;
        Sample s; s.number=entry.first; s.channels=audio.channels; s.rate=audio.rate; s.tune=tuneForRate(audio.rate);
        s.frames=static_cast<std::uint32_t>(audio.frames()); s.end=s.frames-1;
        if(s.channels==1) s.loop=s.end;
        for(const auto& p:patterns_)
            if(std::find(p.samples.begin(),p.samples.end(),s.number)!=p.samples.end()) s.patterns.push_back(p.number);
        auto existing=std::find_if(samples_.begin(),samples_.end(),[&](const auto& old){return old.number==s.number;});
        if(existing==samples_.end()) samples_.push_back(std::move(s));
        else { s.level=existing->level; *existing=std::move(s); }
    }
    std::sort(samples_.begin(),samples_.end(),[](const auto& a,const auto& b){return a.number<b.number;});
    for(auto& sample:samples_) {
        if(const auto data=slices_.find(sample.number);data!=slices_.end()) {
            sample.slices=data->second->flags[0];
            sample.slice=sample.slices || data->second->flags[1] || data->second->flags[2];
        }
        auto parameters=parameters_.find(sample.number);
        if(parameters!=parameters_.end()) {
            if(parameters->second.stretch) sample.stretch=*parameters->second.stretch;
            if(parameters->second.level) sample.level=*parameters->second.level;
        }
        auto range=ranges_.find(sample.number);
        if(range!=ranges_.end()) { sample.start=range->second.start; sample.end=range->second.end; sample.loop=range->second.loop; }
        sample.name=decodeName(names_.at(sample.number)); sample.patterns.clear();
        for(const auto& p:patterns_)
            if(std::find(p.samples.begin(),p.samples.end(),sample.number)!=p.samples.end()) sample.patterns.push_back(p.number);
    }
}
std::vector<int> Document::freeSlots(int channels) const {
    if(channels!=1 && channels!=2) throw std::runtime_error("Il WAV deve essere mono o stereo.");
    std::vector<int> slots;
    for(int n=channels==1?0:256;n<(channels==1?256:384);++n)
        if(std::none_of(samples_.begin(),samples_.end(),[n](const auto& s){return s.number==n;})) slots.push_back(n);
    return slots;
}
int Document::assignmentCount(int number) const {
    int count=0;
    for(const auto& p:patterns_) if(std::find(p.samples.begin(),p.samples.end(),number)!=p.samples.end()) ++count;
    return count;
}
int Document::importWav(WavAudio audio,const std::string& name,int number) {
    audio.validate();
    auto value=encodeName(name); auto slots=freeSlots(audio.channels);
    if(slots.empty()) throw std::runtime_error("Nessuno slot libero per questo tipo di campione.");
    if(number==-1) {
        auto unused=std::find_if(slots.begin(),slots.end(),[this](int n){return assignmentCount(n)==0;});
        number=unused==slots.end()?slots.front():*unused;
    }
    if(std::find(slots.begin(),slots.end(),number)==slots.end()) throw std::runtime_error("Scegli uno slot libero compatibile con il WAV mono o stereo.");
    if(audio.pcm.size()*2>maxAudioBytes-audioBytes()) throw std::runtime_error("Memoria campioni insufficiente per importare questo WAV.");
    auto imported=std::make_shared<const WavAudio>(std::move(audio));
    auto next=*this;
    next.imports_[number]=imported; next.names_[number]=value; next.ranges_.erase(number); next.slices_.erase(number); next.parameters_.erase(number); next.rebuildSamples();
    Document::parse(next.serialize()); // Reject unsupported layouts/capacity before changing history.
    bool removed=removed_.count(number)!=0;
    Edit edit{number,{},value,{},imported,removed,removed,{},{}}; captureRangeChange(edit);
    captureParameterChange(edit); captureSliceChange(edit);
    history_.resize(historyPosition_); history_.push_back({{std::move(edit)},{}}); ++historyPosition_;
    imports_=std::move(next.imports_); names_=std::move(next.names_); ranges_=std::move(next.ranges_); parameters_=std::move(next.parameters_); slices_=std::move(next.slices_); samples_=std::move(next.samples_);
    return number;
}
std::size_t Document::replacementAudioBytes(int number,const WavAudio& audio) const {
    audio.validate();
    auto found=std::find_if(samples_.begin(),samples_.end(),[number](const auto& s){return s.number==number;});
    if(found==samples_.end()) throw std::runtime_error("Lo slot da sostituire non contiene un campione.");
    if(found->channels!=audio.channels) throw std::runtime_error("Sostituisci un campione mono con un WAV mono e un campione stereo con un WAV stereo.");
    auto total=audioBytes()-std::size_t(found->frames)*found->channels*2+audio.pcm.size()*2;
    if(total>maxAudioBytes) throw std::runtime_error("Memoria campioni insufficiente per sostituire questo campione.");
    auto stored=total;
    for(const auto& s:samples_) {
        auto frames=s.number==number?audio.frames():s.frames;
        stored+=(16+(frames%2?2:4))*s.channels;
    }
    if(stored>maxAudioBytes) throw std::runtime_error("Spazio ESX insufficiente per l'audio, le intestazioni e il padding.");
    return total;
}
bool Document::replaceWav(int number,WavAudio audio) {
    replacementAudioBytes(number,audio);
    const auto& current=*std::find_if(samples_.begin(),samples_.end(),[number](const auto& s){return s.number==number;});
    bool same=current.rate==audio.rate && current.frames==audio.frames();
    for(std::size_t frame=0;same && frame<audio.frames();++frame)
        for(int ch=0;ch<audio.channels;++ch)
            if(amplitude(current,frame,ch)!=audio.pcm[frame*audio.channels+ch]) { same=false; break; }
    if(same) return false;
    auto replacement=std::make_shared<const WavAudio>(std::move(audio));
    auto next=*this;
    next.imports_[number]=replacement; next.ranges_.erase(number); next.slices_.erase(number);
    auto parameters=next.parameters_.find(number);
    if(parameters!=next.parameters_.end()) {
        parameters->second.stretch.reset();
        if(!parameters->second.level) next.parameters_.erase(parameters);
    }
    next.rebuildSamples();
    Document::parse(next.serialize()); // Validate layout and the complete replacement before committing it.
    auto previous=imports_.find(number);
    bool removed=removed_.count(number)!=0;
    Edit edit{number,names_.at(number),names_.at(number),previous==imports_.end()?nullptr:previous->second,replacement,removed,removed,{},{}};
    captureRangeChange(edit); captureSliceChange(edit);
    auto afterParameters=next.parameters_.find(number);
    captureParameterChange(edit,afterParameters==next.parameters_.end()?std::optional<SampleParameters>{}:afterParameters->second);
    auto copy=copies_.find(number);
    if(copy!=copies_.end()) edit.beforeCopy=edit.afterCopy=copy->second;
    history_.resize(historyPosition_); history_.push_back({{std::move(edit)},{}}); ++historyPosition_;
    imports_=std::move(next.imports_); ranges_=std::move(next.ranges_); parameters_=std::move(next.parameters_); slices_=std::move(next.slices_); samples_=std::move(next.samples_);
    return true;
}
DeletionPreview Document::previewDeletion(const std::vector<int>& numbers) const {
    DeletionPreview preview;
    std::set<int> unique(numbers.begin(),numbers.end()),patterns;
    for(int number:unique) {
        auto found=std::find_if(samples_.begin(),samples_.end(),[number](const auto& s){return s.number==number;});
        if(found==samples_.end()) throw std::runtime_error("Uno slot da eliminare non contiene un campione.");
        preview.numbers.push_back(number);
        preview.audioBytes+=std::size_t(found->frames)*found->channels*2;
        preview.storageBytes+=(16+std::size_t(found->frames)*2+(found->frames%2?2:4))*found->channels;
        patterns.insert(found->patterns.begin(),found->patterns.end());
    }
    preview.patterns.assign(patterns.begin(),patterns.end());
    return preview;
}
bool Document::deleteSamples(const std::vector<int>& numbers,bool allowAssigned) {
    auto preview=previewDeletion(numbers);
    if(preview.numbers.empty()) return false;
    if(!allowAssigned && !preview.patterns.empty())
        throw std::runtime_error("Conferma l'eliminazione dei campioni assegnati: i pattern resteranno collegati a slot vuoti.");
    std::vector<Edit> batch;
    auto next=*this;
    for(int number:preview.numbers) {
        auto audio=imports_.find(number);
        bool original=std::any_of(baseSamples_.begin(),baseSamples_.end(),[number](const auto& s){return s.number==number;});
        batch.push_back({number,names_.at(number),{},audio==imports_.end()?nullptr:audio->second,{},removed_.count(number)!=0,original,{},{}});
        auto copy=copies_.find(number); if(copy!=copies_.end()) batch.back().beforeCopy=copy->second;
        captureRangeChange(batch.back());
        captureParameterChange(batch.back()); captureSliceChange(batch.back());
        next.applyEdit(batch.back(),true);
    }
    next.rebuildSamples();
    Document::parse(next.serialize()); // Validate the entire batch before recording one undo action.
    history_.resize(historyPosition_); history_.push_back({std::move(batch),{}}); ++historyPosition_;
    imports_=std::move(next.imports_); names_=std::move(next.names_);
    removed_=std::move(next.removed_); copies_=std::move(next.copies_); ranges_=std::move(next.ranges_); parameters_=std::move(next.parameters_); slices_=std::move(next.slices_); samples_=std::move(next.samples_);
    return true;
}
std::vector<std::uint8_t> Document::serialize() const {
    auto result = bytes_;
    for(const auto& entry:patternOverrides_) result.at(entry.first)=entry.second;
    for(const auto& entry:names_)
        std::copy(entry.second.begin(),entry.second.end(),result.begin()+nameOffset(entry.first));
    for(const auto& entry:assignmentOverrides_) be16(result,entry.first,entry.second);
    auto applyRanges=[&] {
        for(const auto& [number,data]:slices_) {
            const auto header=nameOffset(number);
            std::copy(data->flags.begin(),data->flags.end(),result.begin()+header+37);
            std::copy(data->table.begin(),data->table.end(),result.begin()+0x1b4200+number*2048);
        }
        for(const auto& entry:parameters_) {
            auto header=nameOffset(entry.first); bool mono=entry.first<256;
            if(entry.second.stretch) result[header+(mono?36:40)]=*entry.second.stretch;
            if(entry.second.level) result[header+(mono?34:38)]=*entry.second.level;
        }
        for(const auto& entry:ranges_) {
            auto header=nameOffset(entry.first); auto offset=entry.first<256?16:24;
            be32(result,header+offset,entry.second.start); be32(result,header+offset+4,entry.second.end);
            if(entry.first<256 && entry.second.loop) be32(result,header+24,*entry.second.loop);
        }
    };
    if(imports_.empty() && removed_.empty() && copies_.empty()) { applyRanges(); return result; }
    Reader r{bytes_};
    // Repack complete audio blocks in hardware slot order. Preserve existing
    // PCM, padding, chunk flags, slice data and all non-sample sections.
    auto originalEnd=r.u32(0x1b0028);
    if(std::uint64_t(audioBase)+originalEnd+16!=bytes_.size() || r.u32(audioBase+originalEnd)!=0x80007fff
       || r.u32(audioBase+originalEnd+4)!=originalEnd)
        throw std::runtime_error("Disposizione audio ESX non supportata per la modifica audio. La libreria rimane invariata.");
    std::vector<std::pair<std::size_t,std::size_t>> intervals;
    for(const auto& s:baseSamples_) for(int ch=0;ch<s.channels;++ch) {
        auto a=s.pcmOffset[ch]-16; auto size=16+std::size_t(s.frames)*2+(s.frames%2?2:4);
        r.require(a,size);
        if(r.u32(a)!=0x80007fff || r.u32(a+4)!=a-audioBase || r.u32(a+8)!=a-audioBase+16+std::size_t(s.frames)*2
           || bytes_[a+12]!=(s.number%256) || bytes_[a+13]!=(s.channels==1?0:ch+1))
            throw std::runtime_error("Intestazione di un blocco audio ESX non riconosciuta.");
        intervals.emplace_back(a,a+size);
    }
    std::sort(intervals.begin(),intervals.end());
    std::size_t cursor=audioBase;
    for(const auto& range:intervals) {
        if(range.first!=cursor) throw std::runtime_error("Blocchi audio ESX non contigui: modifica audio non supportata.");
        cursor=range.second;
    }
    if(cursor!=audioBase+originalEnd) throw std::runtime_error("Fine dei blocchi audio ESX non riconosciuta.");
    result.resize(audioBase);
    for(int number:removed_) {
        auto header=nameOffset(number); bool stereo=number>=256;
        // Same empty-header convention as the factory ESX: blank name,
        // absent channel starts, zero lengths, default rate and stretch marker.
        std::fill(result.begin()+header,result.begin()+header+(stereo?44:40),0);
        std::fill_n(result.begin()+header,8,' ');
        be32(result,header+8,empty); if(stereo) be32(result,header+16,empty);
        be32(result,header+(stereo?32:28),44100); result[header+(stereo?40:36)]=128;
        if(!stereo) std::fill(result.begin()+0x1b4200+number*2048,result.begin()+0x1b4200+(number+1)*2048,0);
    }
    std::uint32_t mono=0,stereo=0;
    for(const auto& s:samples_) {
        auto header=nameOffset(s.number); auto added=imports_.find(s.number);
        auto copied=copies_.find(s.number);
        if(copied!=copies_.end()) {
            std::copy(copied->second->header.begin(),copied->second->header.end(),result.begin()+header);
            const auto& name=names_.at(s.number); std::copy(name.begin(),name.end(),result.begin()+header);
            if(s.channels==1) std::copy(copied->second->slice.begin(),copied->second->slice.end(),result.begin()+0x1b4200+s.number*2048);
        }
        if(added!=imports_.end()) {
            bool original=copied!=copies_.end() || (!removed_.count(s.number) && std::any_of(baseSamples_.begin(),baseSamples_.end(),[&](const auto& old){return old.number==s.number;}));
            if(!original) std::fill(result.begin()+header,result.begin()+header+(s.channels==1?40:44),0);
            const auto& value=names_.at(s.number); std::copy(value.begin(),value.end(),result.begin()+header);
            int meta=s.channels==1?16:24;
            be32(result,header+meta,0); be32(result,header+meta+4,s.frames-1);
            if(s.channels==1) be32(result,header+24,s.frames-1);
            auto rateOffset=header+(s.channels==1?28:32);
            be32(result,rateOffset,s.rate);
            const int tune=tuneForRate(s.rate);
            const auto cents=static_cast<unsigned>(std::abs(tune));
            be16(result,rateOffset+4,static_cast<std::uint16_t>((tune<0?0x8000:0)|((cents/100)<<8)|(cents%100)));
            result[header+(s.channels==1?36:40)]=255;
            result[header+(s.channels==1?34:38)]=static_cast<std::uint8_t>(s.level);
            if(s.channels==1) std::fill(result.begin()+header+37,result.begin()+header+40,0);
            if(s.channels==1) std::fill(result.begin()+0x1b4200+s.number*2048,result.begin()+0x1b4200+(s.number+1)*2048,0);
        }
        for(int ch=0;ch<s.channels;++ch) {
            auto start=result.size()-audioBase;
            auto length=16+std::size_t(s.frames)*2;
            auto padding=s.frames%2?2:4;
            if(start+length+padding>maxAudioBytes) throw std::runtime_error("Spazio ESX insufficiente per l'audio e le intestazioni del WAV.");
            if(added==imports_.end() && copied!=copies_.end()) {
                const auto& block=copied->second->blocks[ch]; result.insert(result.end(),block.begin(),block.end());
                result[audioBase+start+12]=s.number%256;
            } else if(added==imports_.end()) {
                auto a=s.pcmOffset[ch]-16;
                if(r.u32(a)!=0x80007fff || bytes_[a+12]!=(s.number%256) || bytes_[a+13]!=(s.channels==1?0:ch+1))
                    throw std::runtime_error("Intestazione di un blocco audio ESX non riconosciuta.");
                result.insert(result.end(),bytes_.begin()+a,bytes_.begin()+a+length+padding);
            } else {
                result.resize(result.size()+length+padding,0);
                be32(result,audioBase+start,0x80007fff);
                result[audioBase+start+12]=s.number%256; result[audioBase+start+13]=s.channels==1?0:ch+1;
                be16(result,audioBase+start+14,65535);
                for(std::size_t frame=0;frame<s.frames;++frame)
                    be16(result,audioBase+start+16+frame*2,static_cast<std::uint16_t>(added->second->pcm[frame*s.channels+ch]));
            }
            auto end=start+length;
            be32(result,audioBase+start+4,static_cast<std::uint32_t>(start)); be32(result,audioBase+start+8,static_cast<std::uint32_t>(end));
            be32(result,header+8+ch*8,static_cast<std::uint32_t>(start)); be32(result,header+12+ch*8,static_cast<std::uint32_t>(end));
        }
        if(s.channels==1) ++mono; else ++stereo;
    }
    auto end=static_cast<std::uint32_t>(result.size()-audioBase);
    be32(result,0x1b0020,mono); be32(result,0x1b0024,stereo); be32(result,0x1b0028,end);
    result.insert(result.end(),bytes_.end()-16,bytes_.end()); be32(result,result.size()-12,end);
    applyRanges();
    return result;
}

std::size_t Document::audioBytes() const {
    std::size_t sum=0;
    for (const auto& s : samples_) sum+=std::size_t(s.frames)*s.channels*2;
    return sum;
}
std::int16_t Document::amplitude(const Sample& s, std::size_t frame, int channel) const {
    if (frame>=s.frames || channel<0 || channel>=s.channels) throw std::out_of_range("Frame audio fuori intervallo.");
    auto added=imports_.find(s.number);
    if(added!=imports_.end()) return added->second->pcm.at(frame*s.channels+channel);
    auto copied=copies_.find(s.number);
    if(copied!=copies_.end()) {
        Reader r{copied->second->blocks[channel]}; auto value=r.u16(16+frame*2);
        return static_cast<std::int16_t>(value<=32767?int(value):int(value)-65536);
    }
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
namespace esx {
namespace {
constexpr std::size_t songBase=0x130000,songSize=528,songEventBase=0x138400;
std::size_t songOffset(std::size_t song) {
    if(song>=std::size_t(songCount)) throw std::runtime_error("Song non trovata.");
    return songBase+song*songSize;
}
}
std::string Song::slot() const { return digits(number+1,2); }
void Document::rebuildSongs() {
    for(auto& s:songs_) {
        const auto p=songOffset(std::size_t(s.number));
        std::vector<std::uint8_t> head(16);for(std::size_t i=0;i<16;++i) head[i]=effectiveRawByte(p+i);
        s.name=Reader{head}.name(0);s.tempo=tempo(Reader{head}.u16(8));
        s.tempoLock=head[10]!=0;s.length=int(head[11])+1;s.muteHold=head[12]!=0;s.nextSong=head[13];s.events=Reader{head}.u16(14);
        s.positions.resize(std::size_t(s.length));
        for(std::size_t i=0;i<s.positions.size();++i) s.positions[i]={effectiveRawByte(p+16+i),int(static_cast<std::int8_t>(effectiveRawByte(p+272+i)))};
    }
}
bool Document::commitRawBytes(const std::map<std::size_t,std::uint8_t>& bytes) {
    HistoryEntry entry;
    for(const auto& [offset,value]:bytes) {const auto before=effectiveRawByte(offset);if(before!=value) entry.patternBytes.push_back({offset,before,value});}
    return commitPatternHistory(std::move(entry));
}
bool Document::renameSong(std::size_t index,const std::string& name) {
    const auto p=songOffset(index);
    NameBytes value;value.fill(' ');
    if(!name.empty() && name.find_first_not_of(' ')!=std::string::npos) value=encodeName(name);
    else if(name.size()>8) throw std::runtime_error("Il nome deve contenere da 1 a 8 caratteri stampabili, senza accenti.");
    std::map<std::size_t,std::uint8_t> bytes;for(std::size_t i=0;i<8;++i) bytes[p+i]=value[i];
    return commitRawBytes(bytes);
}
bool Document::setSongTempo(std::size_t index,int tenths) {
    const auto p=songOffset(index);
    if(tenths<200 || tenths>3000) throw std::runtime_error("Il tempo deve essere fra 20,0 e 300,0 BPM, con un solo decimale.");
    if(std::abs(songs_[index].tempo-tenths/10.)<.00001) return false;
    const auto packed=std::uint16_t(((tenths/10)<<7)|(tenths%10)|(effectiveRawByte(p+9)&0x70));
    return commitRawBytes({{p+8,std::uint8_t(packed>>8)},{p+9,std::uint8_t(packed&255)}});
}
bool Document::setSongParameter(std::size_t index,SongParameter parameter,int value) {
    const auto p=songOffset(index);
    const int maximum=parameter==SongParameter::NextSong?songCount:1;
    if(value<0 || value>maximum) throw std::runtime_error(parameter==SongParameter::NextSong?"Song successiva: Off o da 01 a 64.":"Valore non valido per la song.");
    const std::size_t field=parameter==SongParameter::TempoLock?10:parameter==SongParameter::MuteHold?12:13;
    // Switches written as 0/1 only when their meaning changes.
    if(parameter!=SongParameter::NextSong && (effectiveRawByte(p+field)!=0)==(value!=0)) return false;
    return commitRawBytes({{p+field,std::uint8_t(value)}});
}
bool Document::setSongPosition(std::size_t index,int position,SongPosition value) {
    const auto p=songOffset(index);
    if(position<0 || position>=songs_[index].length) throw std::runtime_error("Posizione della song non valida.");
    if(value.pattern<0 || value.pattern>255) throw std::runtime_error("Pattern non valido: da A.01 a D.64.");
    if(value.noteOffset<-24 || value.noteOffset>24) throw std::runtime_error("La trasposizione deve essere fra −24 e +24 semitoni.");
    return commitRawBytes({{p+16+std::size_t(position),std::uint8_t(value.pattern)},{p+272+std::size_t(position),std::uint8_t(static_cast<std::int8_t>(value.noteOffset))}});
}
std::string Document::songEventProblem() const {
    std::size_t start=0;
    for(const auto& s:songs_) {
        if(start+std::size_t(s.events)>std::size_t(songMaxEvents)) return "Gli eventi registrati superano i 20000 previsti dalla ESX-1.";
        for(std::size_t e=start;e<start+std::size_t(s.events);++e)
            if(effectiveRawByte(songEventBase+e*8)>=s.length) return "La song "+s.slot()+" ha eventi registrati su posizioni che non esistono.";
        start+=std::size_t(s.events);
    }
    return {};
}
std::vector<std::array<std::uint8_t,8>> Document::songEvents(std::size_t index) const {
    songOffset(index);
    std::size_t start=0;for(std::size_t i=0;i<index;++i) start+=std::size_t(songs_[i].events);
    std::vector<std::array<std::uint8_t,8>> events(std::size_t(songs_[index].events));
    for(std::size_t e=0;e<events.size();++e) for(std::size_t b=0;b<8;++b) events[e][b]=effectiveRawByte(songEventBase+(start+e)*8+b);
    return events;
}
std::vector<int> Document::songPositionEvents(std::size_t index) const {
    songOffset(index);
    std::vector<int> counts(std::size_t(songs_[index].length),0);
    if(!songEventProblem().empty()) return counts;
    for(const auto& event:songEvents(index)) ++counts[event[0]];
    return counts;
}
bool Document::commitSongLayout(std::size_t index,const std::vector<SongPosition>& positions,const std::vector<std::array<std::uint8_t,8>>& events) {
    const auto p=songOffset(index);const auto& song=songs_[index];
    if(positions.empty() || positions.size()>std::size_t(songMaxPositions)) throw std::runtime_error("Una song ha da 1 a 256 posizioni.");
    std::map<std::size_t,std::uint8_t> bytes;
    bytes[p+11]=std::uint8_t(positions.size()-1);
    for(std::size_t i=0;i<std::max(positions.size(),std::size_t(song.length));++i) {
        // Positions past the length are cleared, as in the factory songs.
        const auto value=i<positions.size()?positions[i]:SongPosition{};
        bytes[p+16+i]=std::uint8_t(value.pattern);bytes[p+272+i]=std::uint8_t(static_cast<std::int8_t>(value.noteOffset));
    }
    const std::size_t oldCount=std::size_t(song.events),newCount=events.size();
    std::size_t start=0,total=0;
    for(std::size_t i=0;i<songs_.size();++i) {if(i<index) start+=std::size_t(songs_[i].events);total+=std::size_t(songs_[i].events);}
    for(std::size_t e=0;e<newCount;++e) for(std::size_t b=0;b<8;++b) bytes[songEventBase+(start+e)*8+b]=events[e][b];
    if(newCount!=oldCount) {
        // Following songs' events move up; the freed tail is cleared.
        std::vector<std::uint8_t> rest;
        for(std::size_t o=songEventBase+(start+oldCount)*8;o<songEventBase+total*8;++o) rest.push_back(effectiveRawByte(o));
        const auto restStart=songEventBase+(start+newCount)*8;
        for(std::size_t i=0;i<rest.size();++i) bytes[restStart+i]=rest[i];
        for(std::size_t o=restStart+rest.size();o<songEventBase+total*8;++o) bytes[o]=0;
        bytes[p+14]=std::uint8_t(newCount>>8);bytes[p+15]=std::uint8_t(newCount&255);
    }
    return commitRawBytes(bytes);
}
bool Document::insertSongPosition(std::size_t index,int position,SongPosition value) {
    songOffset(index);auto positions=songs_[index].positions;
    if(position<0 || position>int(positions.size())) throw std::runtime_error("Posizione della song non valida.");
    if(positions.size()>=std::size_t(songMaxPositions)) throw std::runtime_error("La song ha già 256 posizioni.");
    if(value.pattern<0 || value.pattern>255 || value.noteOffset<-24 || value.noteOffset>24) throw std::runtime_error("Posizione della song non valida.");
    if(songs_[index].events>0 && !songEventProblem().empty()) throw std::runtime_error(songEventProblem());
    positions.insert(positions.begin()+position,value);
    auto events=songEvents(index);for(auto& e:events) if(e[0]>=position) ++e[0];
    return commitSongLayout(index,positions,events);
}
bool Document::removeSongPosition(std::size_t index,int position) {
    songOffset(index);auto positions=songs_[index].positions;
    if(position<0 || position>=int(positions.size())) throw std::runtime_error("Posizione della song non valida.");
    if(positions.size()==1) throw std::runtime_error("Una song deve avere almeno una posizione.");
    if(songs_[index].events>0 && !songEventProblem().empty()) throw std::runtime_error(songEventProblem());
    positions.erase(positions.begin()+position);
    std::vector<std::array<std::uint8_t,8>> events;
    for(auto e:songEvents(index)) {if(e[0]==position) continue;if(e[0]>position) --e[0];events.push_back(e);}
    return commitSongLayout(index,positions,events);
}
bool Document::moveSongPosition(std::size_t index,int from,int to) {
    songOffset(index);auto positions=songs_[index].positions;const int count=int(positions.size());
    if(from<0 || from>=count || to<0 || to>=count) throw std::runtime_error("Posizione della song non valida.");
    if(from==to) return false;
    if(songs_[index].events>0 && !songEventProblem().empty()) throw std::runtime_error(songEventProblem());
    std::vector<int> order(static_cast<std::size_t>(count));for(int i=0;i<count;++i) order[std::size_t(i)]=i; // new index -> old index
    order.erase(order.begin()+from);order.insert(order.begin()+to,from);
    std::vector<SongPosition> moved;for(int old:order) moved.push_back(positions[std::size_t(old)]);
    // Events stay sorted by position: each position's events move as a block.
    const auto old=songEvents(index);std::vector<std::array<std::uint8_t,8>> events;
    for(int n=0;n<count;++n) for(auto e:old) if(e[0]==order[std::size_t(n)]) {e[0]=std::uint8_t(n);events.push_back(e);}
    return commitSongLayout(index,moved,events);
}
} // namespace esx
namespace esx {
namespace {
constexpr std::size_t globalBase=0x20;
struct GlobalField {std::size_t byte;int bit;int offset;}; // bit < 0: whole byte; offset added for display
GlobalField globalField(GlobalParameter parameter) {
    using G=GlobalParameter;
    switch(parameter) {
        case G::MemoryProtect: return {0,-1,0};case G::ArpControl: return {2,-1,0};case G::AudioInMode: return {3,-1,0};case G::MidiClock: return {4,-1,0};
        case G::NoteEnable: return {5,0,0};case G::SysExEnable: return {5,1,0};case G::ControlChangeEnable: return {5,2,0};case G::ProgramChangeEnable: return {5,3,0};
        case G::PitchBendRange: return {6,-1,-12};case G::Keyboard1Channel: return {7,-1,1};case G::Keyboard2Channel: return {8,-1,1};case G::DrumChannel: return {9,-1,1};
    }
    throw std::runtime_error("Parametro globale non valido.");
}
}
std::pair<int,int> globalParameterRange(GlobalParameter parameter) {
    using G=GlobalParameter;
    switch(parameter) {
        case G::MidiClock: return {0,2};
        case G::PitchBendRange: return {-12,12};
        case G::Keyboard1Channel: case G::Keyboard2Channel: case G::DrumChannel: return {1,16};
        default: globalField(parameter);return {0,1};
    }
}
std::string globalDrumNotePart(int index) {
    static const char* names[]={"Drum 1","Drum 2","Drum 3","Drum 4","Drum 5","Drum 6A","Drum 6B","Drum 7A","Drum 7B","Stretch 1","Stretch 2","Slice","Audio In"};
    if(index<0 || index>=globalDrumNotes) throw std::runtime_error("Parte non valida.");
    return names[index];
}
std::string globalControlName(int index) {
    static const char* names[]={"Mod Speed","Mod Depth","Mod Type","Mod Dest","Mod BPM Sync","Filter Cutoff","Filter Resonance","Filter EG Int","Filter Type",
        "Glide","Pan","EG Time","Level","Start Point","Amp EG","Roll","Reverse","Effect Send","Effect Select","Part Motion Seq",
        "FX1 Type","FX1 Edit 1","FX1 Edit 2","FX1 Motion Seq","FX2 Type","FX2 Edit 1","FX2 Edit 2","FX2 Motion Seq",
        "FX3 Type","FX3 Edit 1","FX3 Edit 2","FX3 Motion Seq","FX Chain"};
    if(index<0 || index>=globalControls) throw std::runtime_error("Controllo non valido.");
    return names[index];
}
bool globalControlNumberValid(int cc) {return (cc>=1 && cc<=5) || (cc>=7 && cc<=31) || (cc>=33 && cc<=37) || (cc>=39 && cc<=95);}
int Document::globalParameter(GlobalParameter parameter) const {
    const auto f=globalField(parameter);const auto raw=effectiveRawByte(globalBase+f.byte);
    return f.bit>=0?(raw>>f.bit)&1:int(raw)+f.offset;
}
bool Document::setGlobalParameter(GlobalParameter parameter,int value) {
    const auto f=globalField(parameter);const auto range=globalParameterRange(parameter);
    if(value<range.first || value>range.second) throw std::runtime_error("Valore non valido per l'impostazione globale.");
    const auto raw=effectiveRawByte(globalBase+f.byte);
    const auto next=f.bit>=0?std::uint8_t(value?raw|(1u<<f.bit):raw&~(1u<<f.bit)):std::uint8_t(value-f.offset);
    return commitRawBytes({{globalBase+f.byte,next}});
}
int Document::globalDrumNote(int index) const {globalDrumNotePart(index);return effectiveRawByte(globalBase+10+std::size_t(index));}
bool Document::setGlobalDrumNote(int index,int note) {
    globalDrumNotePart(index);
    if(note<0 || note>127) throw std::runtime_error("La nota deve essere fra C-1 e G9 (0–127).");
    return commitRawBytes({{globalBase+10+std::size_t(index),std::uint8_t(note)}});
}
int Document::globalControlNumber(int index) const {globalControlName(index);return effectiveRawByte(globalBase+23+std::size_t(index));}
bool Document::setGlobalControlNumber(int index,int cc) {
    globalControlName(index);
    if(!globalControlNumberValid(cc)) throw std::runtime_error("Control change non assegnabile: usa 1–5, 7–31, 33–37 o 39–95.");
    return commitRawBytes({{globalBase+23+std::size_t(index),std::uint8_t(cc)}});
}
int Document::patternSetPattern(int slot) const {
    if(slot<0 || slot>=patternSetSlots) throw std::runtime_error("Posizione del pattern set non valida.");
    return effectiveRawByte(globalBase+64+std::size_t(slot));
}
bool Document::setPatternSetPattern(int slot,int pattern) {
    if(slot<0 || slot>=patternSetSlots) throw std::runtime_error("Posizione del pattern set non valida.");
    if(pattern<0 || pattern>255) throw std::runtime_error("Pattern non valido: da A.01 a D.64.");
    return commitRawBytes({{globalBase+64+std::size_t(slot),std::uint8_t(pattern)}});
}
} // namespace esx
