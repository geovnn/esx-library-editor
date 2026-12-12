#include "esx.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace esx {
namespace {
std::vector<std::uint8_t> defaultPartBytes(int part) {
    if(part<0 || part>=14) throw std::runtime_error("Parte del pattern non valida.");
    if(part<9) {
        std::vector<std::uint8_t> out(34,0);
        const std::uint8_t header[18]={0xff,0xff,0x80,0x00,0x00,0x7f,0x00,0x40,0x40,0x64,0x40,0x7f,0x00,0x00,0x20,0x40,0x40,0x00};
        std::copy(std::begin(header),std::end(header),out.begin());
        return out;
    }
    if(part<11) {
        std::vector<std::uint8_t> out(274,0);
        const std::uint8_t header[18]={0xff,0xff,0x00,0x00,0x00,0x00,0x7f,0x00,0x40,0x64,0x40,0x40,0x00,0x00,0x20,0x40,0x40,0x00};
        std::copy(std::begin(header),std::end(header),out.begin());
        std::fill_n(out.begin()+18,128,0xbc);
        std::fill_n(out.begin()+146,128,0x02);
        return out;
    }
    std::vector<std::uint8_t> out(32,0);
    const std::uint8_t header[16]={0xff,0xff,0x00,0x7f,0x00,0x40,0x40,0x64,0x40,0x7f,0x00,0x00,0x20,0x40,0x40,0x00};
    std::copy(std::begin(header),std::end(header),out.begin());
    return out;
}

std::array<std::uint8_t,4280> initPatternBytes() {
    std::array<std::uint8_t,4280> out{};
    const char name[8]={'I','n','i','t',' ',' ',' ',' '};
    std::copy(std::begin(name),std::end(name),out.begin());
    const std::uint8_t header[16]={0x3c,0x00,0x00,0x00,0x00,0x0f,0x00,0x3c,0x00,0x00,0x7f,0xff,0x7f,0xff,0x7f,0xff};
    std::copy(std::begin(header),std::end(header),out.begin()+8);
    for(int part=0;part<14;++part) {
        const auto partBytes=defaultPartBytes(part);
        std::copy(partBytes.begin(),partBytes.end(),out.begin()+patternPartOffset(part));
    }
    const std::uint8_t audioIn[12]={0x00,0x7f,0x00,0x40,0x64,0x40,0x40,0x00,0x21,0x40,0x40,0x00};
    std::copy(std::begin(audioIn),std::end(audioIn),out.begin()+974);
    std::fill_n(out.begin()+1002,128,0x02);
    out[1130]=0x40;
    out[1131]=0x00;
    std::fill_n(out.begin()+1132,16,0xff);
    for(int fx=0;fx<3;++fx) {
        const std::uint8_t defFx[4]={0x01,0x40,0x40,0x00};
        std::copy(std::begin(defFx),std::end(defFx),out.begin()+1148+fx*4);
    }
    for(int m=0;m<24;++m) {
        const std::size_t off=1160+std::size_t(m)*130;
        out[off]=0xff;
        out[off+1]=0xff;
        std::fill_n(out.begin()+off+2,128,0x80);
    }
    return out;
}

bool isPartPointerByte(std::size_t rel) {
    for(int part=0;part<14;++part) {
        const auto off=patternPartOffset(part);
        if(rel==off || rel==off+1) return true;
    }
    return false;
}

bool isSongActive(const Song& s,std::uint8_t firstPattern) {
    return !s.name.empty() || s.length>1 || s.events>0 || firstPattern!=0;
}
} // namespace

std::uint8_t Document::effectiveRawByte(std::size_t offset) const {
    const auto it=patternOverrides_.find(offset);
    return it==patternOverrides_.end()?bytes_.at(offset):it->second;
}

std::array<std::uint8_t,4280> Document::effectivePatternBytes(std::size_t index) const {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const std::size_t base=0x200+index*4280;
    std::array<std::uint8_t,4280> out{};
    std::copy_n(bytes_.begin()+base,4280,out.begin());
    for(auto it=patternOverrides_.lower_bound(base);it!=patternOverrides_.end() && it->first<base+4280;++it)
        out[it->first-base]=it->second;
    for(int part=0;part<14;++part) {
        const auto off=patternPartOffset(part);
        const auto ptr=patterns_[index].assignments[part];
        out[off]=static_cast<std::uint8_t>(ptr>>8);
        out[off+1]=static_cast<std::uint8_t>(ptr&255);
    }
    return out;
}

void Document::stagePatternRange(HistoryEntry& entry,std::size_t index,std::size_t relStart,std::size_t relEnd,const std::uint8_t* data) const {
    if(index>=patterns_.size() || relStart>relEnd || relEnd>4280)
        throw std::runtime_error("Intervallo del pattern non valido.");
    const std::size_t base=0x200+index*4280;
    for(int part=0;part<14;++part) {
        const auto pOff=patternPartOffset(part);
        if(pOff>=relStart && pOff+2<=relEnd) {
            const auto before=patterns_[index].assignments[part];
            const auto after=static_cast<std::uint16_t>((std::uint16_t(data[pOff-relStart])<<8)|data[pOff-relStart+1]);
            if(before!=after) entry.assignments.push_back({base+pOff,before,after});
        }
    }
    for(std::size_t rel=relStart;rel<relEnd;++rel) {
        if(isPartPointerByte(rel)) continue;
        const std::size_t absOff=base+rel;
        const auto before=effectiveRawByte(absOff);
        const auto after=data[rel-relStart];
        if(before!=after) entry.patternBytes.push_back({absOff,before,after});
    }
}

void Document::stageSongRemap(HistoryEntry& entry,int source,int destination,bool swap) const {
    for(const auto& s:songs_) {
        const std::size_t base=0x130000+std::size_t(s.number)*528;
        const int len=std::clamp(s.length,1,256);
        if(!isSongActive(s,effectiveRawByte(base+16))) continue;
        for(int pos=0;pos<len;++pos) {
            const std::size_t absOff=base+16+std::size_t(pos);
            const auto before=effectiveRawByte(absOff);
            auto after=before;
            if(before==source) after=static_cast<std::uint8_t>(destination);
            else if(swap && before==destination) after=static_cast<std::uint8_t>(source);
            if(before!=after) entry.patternBytes.push_back({absOff,before,after});
        }
    }
}

bool Document::commitPatternHistory(HistoryEntry entry) {
    if(entry.assignments.empty() && entry.patternBytes.empty()) return false;
    history_.resize(historyPosition_);
    history_.push_back(std::move(entry));
    ++historyPosition_;
    applyPatternBytes(history_.back().patternBytes,true);
    applyAssignments(history_.back().assignments,true);
    rebuildSamples();
    return true;
}

std::vector<SongReference> Document::patternSongReferences(int patternIndex) const {
    if(patternIndex<0 || patternIndex>=int(patterns_.size()))
        throw std::runtime_error("Pattern non trovato.");
    std::vector<SongReference> refs;
    for(const auto& s:songs_) {
        const std::size_t base=0x130000+std::size_t(s.number)*528;
        const int len=std::clamp(s.length,1,256);
        if(!isSongActive(s,effectiveRawByte(base+16))) continue;
        SongReference ref{s.number,{}};
        for(int pos=0;pos<len;++pos) {
            if(effectiveRawByte(base+16+std::size_t(pos))==patternIndex)
                ref.positions.push_back(pos);
        }
        if(!ref.positions.empty()) refs.push_back(std::move(ref));
    }
    return refs;
}

bool Document::isInitPattern(std::size_t index) const {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const auto bytes=effectivePatternBytes(index);
    const auto init=initPatternBytes();
    if(bytes==init) return true;
    const auto& p=patterns_[index];
    if(p.name!="Init" || p.bars!=1 || std::abs(p.tempo-120.)>.00001) return false;
    // Allow factory Init patterns (e.g., C.25..D.64) that ship with default
    // sample pointers or the factory 4-on-the-floor Drum 1 pattern (0x11).
    bool drum1FactoryKick=true;
    for(std::size_t rel=42;rel<58;++rel) if(bytes[rel]!=0x11) { drum1FactoryKick=false; break; }
    for(std::size_t rel=0;rel<4280;++rel) {
        if(isPartPointerByte(rel)) continue;
        if(rel<8) continue;
        if(drum1FactoryKick && rel>=42 && rel<58) continue;
        if(bytes[rel]!=init[rel]) return false;
    }
    return true;
}

PatternData Document::copyPattern(std::size_t index) const {
    return PatternData{effectivePatternBytes(index)};
}

bool Document::pastePattern(std::size_t index,const PatternData& data) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    HistoryEntry entry;
    stagePatternRange(entry,index,0,4280,data.bytes.data());
    return commitPatternHistory(std::move(entry));
}

bool Document::resetPattern(std::size_t index) {
    if(index>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const auto init=initPatternBytes();
    HistoryEntry entry;
    stagePatternRange(entry,index,0,4280,init.data());
    return commitPatternHistory(std::move(entry));
}

PatternTransferPreview Document::previewPatternTransfer(int source,int destination,PatternTransferMode mode) const {
    if(source<0 || source>=int(patterns_.size()) || destination<0 || destination>=int(patterns_.size()))
        throw std::runtime_error("Slot pattern non valido.");
    if(source==destination)
        throw std::runtime_error("Scegli uno slot di destinazione diverso dall'origine.");
    PatternTransferPreview preview;
    preview.source=source;
    preview.destination=destination;
    preview.mode=mode;
    preview.sourceIsInit=isInitPattern(static_cast<std::size_t>(source));
    preview.destinationIsInit=isInitPattern(static_cast<std::size_t>(destination));
    preview.sourceSongs=patternSongReferences(source);
    preview.destinationSongs=patternSongReferences(destination);
    for(const auto& r:preview.sourceSongs) preview.sourceSongPositions+=r.positions.size();
    for(const auto& r:preview.destinationSongs) preview.destinationSongPositions+=r.positions.size();
    return preview;
}

bool Document::transferPattern(int source,int destination,PatternTransferMode mode,bool updateSongs,bool allowOverwrite) {
    const auto preview=previewPatternTransfer(source,destination,mode);
    if(mode!=PatternTransferMode::Swap && !allowOverwrite && (!preview.destinationIsInit || !preview.destinationSongs.empty()))
        throw std::runtime_error("Conferma la sovrascrittura del pattern di destinazione.");
    const auto srcBytes=effectivePatternBytes(static_cast<std::size_t>(source));
    HistoryEntry entry;
    if(mode==PatternTransferMode::Copy) {
        stagePatternRange(entry,static_cast<std::size_t>(destination),0,4280,srcBytes.data());
    } else if(mode==PatternTransferMode::Move) {
        const auto init=initPatternBytes();
        stagePatternRange(entry,static_cast<std::size_t>(destination),0,4280,srcBytes.data());
        stagePatternRange(entry,static_cast<std::size_t>(source),0,4280,init.data());
        if(updateSongs) stageSongRemap(entry,source,destination,false);
    } else {
        const auto dstBytes=effectivePatternBytes(static_cast<std::size_t>(destination));
        stagePatternRange(entry,static_cast<std::size_t>(destination),0,4280,srcBytes.data());
        stagePatternRange(entry,static_cast<std::size_t>(source),0,4280,dstBytes.data());
        if(updateSongs) stageSongRemap(entry,source,destination,true);
    }
    return commitPatternHistory(std::move(entry));
}

PartData Document::copyPatternPart(std::size_t patternIndex,int part) const {
    const auto bytes=effectivePatternBytes(patternIndex);
    const auto off=patternPartOffset(part);
    const auto size=patternPartSize(part);
    PartData out;
    out.family=patternPartFamily(part);
    out.bytes.assign(bytes.begin()+off,bytes.begin()+off+size);
    return out;
}

bool Document::pastePatternPart(std::size_t patternIndex,int part,const PartData& data) {
    if(patternIndex>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const auto family=patternPartFamily(part);
    const auto size=patternPartSize(part);
    if(data.family!=family || data.bytes.size()!=size)
        throw std::runtime_error("La parte negli appunti non è compatibile con il tipo della parte selezionata.");
    const auto off=patternPartOffset(part);
    HistoryEntry entry;
    stagePatternRange(entry,patternIndex,off,off+size,data.bytes.data());
    return commitPatternHistory(std::move(entry));
}

bool Document::resetPatternPart(std::size_t patternIndex,int part) {
    if(patternIndex>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    const auto def=defaultPartBytes(part);
    const auto off=patternPartOffset(part);
    HistoryEntry entry;
    stagePatternRange(entry,patternIndex,off,off+def.size(),def.data());
    return commitPatternHistory(std::move(entry));
}

bool Document::swapPatternParts(std::size_t patternIndex,int firstPart,int secondPart) {
    if(patternIndex>=patterns_.size()) throw std::runtime_error("Pattern non trovato.");
    if(firstPart==secondPart) return false;
    if(patternPartFamily(firstPart)!=patternPartFamily(secondPart))
        throw std::runtime_error("È possibile scambiare soltanto parti dello stesso tipo.");
    const auto a=copyPatternPart(patternIndex,firstPart);
    const auto b=copyPatternPart(patternIndex,secondPart);
    const auto aOff=patternPartOffset(firstPart),bOff=patternPartOffset(secondPart);
    HistoryEntry entry;
    stagePatternRange(entry,patternIndex,aOff,aOff+b.bytes.size(),b.bytes.data());
    stagePatternRange(entry,patternIndex,bOff,bOff+a.bytes.size(),a.bytes.data());
    return commitPatternHistory(std::move(entry));
}
} // namespace esx
