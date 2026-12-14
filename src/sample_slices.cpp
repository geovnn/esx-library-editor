#include "esx.hpp"
#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace esx {
namespace {
const Sample& monoSample(const Document& doc,int number) {
    const auto& samples=doc.samples();
    const auto found=std::find_if(samples.begin(),samples.end(),[&](const auto& s){return s.number==number;});
    if(found==samples.end()) throw std::runtime_error("Campione non trovato.");
    if(found->channels!=1) throw std::runtime_error("Le slice richiedono un campione mono.");
    return *found;
}
std::uint32_t read32(const std::array<std::uint8_t,2048>& data,std::size_t p) {
    return std::uint32_t(data[p])<<24|std::uint32_t(data[p+1])<<16|std::uint32_t(data[p+2])<<8|data[p+3];
}
void write32(std::array<std::uint8_t,2048>& data,std::size_t p,std::uint32_t value) {
    for(int i=0;i<4;++i) data[p+i]=static_cast<std::uint8_t>(value>>(24-i*8));
}
void requireSlice(int index,int count) {
    if(index<0 || index>=count || count>128) throw std::runtime_error("Slice non valida.");
}
}
Document::SliceData Document::sliceData(int number) const {
    monoSample(*this,number);
    if(const auto it=slices_.find(number);it!=slices_.end()) return *it->second;
    SliceData data;
    if(imports_.count(number)) return data;
    if(const auto it=copies_.find(number);it!=copies_.end()) {
        std::copy_n(it->second->header.begin()+37,3,data.flags.begin());
        std::copy_n(it->second->slice.begin(),2048,data.table.begin());
    } else {
        std::copy_n(bytes_.begin()+0x1b0100+number*40+37,3,data.flags.begin());
        std::copy_n(bytes_.begin()+0x1b4200+number*2048,2048,data.table.begin());
    }
    return data;
}
void Document::recalculateSliceTail(const Sample& sample,SliceData& data,int slice) const {
    const auto offset=std::size_t(slice)*16;
    const auto start=read32(data.table,offset),length=read32(data.table,offset+8);
    if(!length || std::uint64_t(start)+length>sample.frames)
        throw std::runtime_error("Confini della slice fuori dal campione.");
    std::uint32_t loop=length,gain=65536;
    // Fixed-end editing policy: retain +0/+8 exactly. The documented stock
    // loop search balances 88 frames on each side of 264 candidates. Its
    // automatic end search is deliberately omitted for a user-chosen end.
    if(length>=1320) {
        constexpr std::uint32_t radius=88,candidates=264;
        const auto first=length-std::clamp(length/2,std::uint32_t(528),std::uint32_t(8192));
        auto pcm=[&](std::uint32_t frame)->std::int32_t {return amplitude(sample,std::size_t(start)+frame,0);};
        std::int64_t balance=0;
        for(std::uint32_t i=1;i<=radius;++i) balance+=std::int64_t(pcm(first-i))-pcm(first+i);
        auto best=std::abs(balance);loop=first;
        // At length >= 1320 all reads, including the 88-frame neighbourhood,
        // lie strictly within the selected region. Ties choose the later point.
        for(std::uint32_t i=first+1;i<first+candidates;++i) {
            balance+=std::int64_t(pcm(i-1))+pcm(i)-pcm(i-radius-1)-pcm(i+radius);
            const auto score=std::abs(balance);
            if(score<=best) {best=score;loop=i;}
        }
        std::uint32_t tailPeak=0,loopPeak=0;
        // With a fixed end the reference peak is the final 264 selected
        // frames, rather than the stock automatic end-search window.
        for(auto i=length-candidates;i<length;++i) tailPeak=std::max(tailPeak,std::uint32_t(std::abs(pcm(i))));
        for(auto i=loop;i<length;++i) loopPeak=std::max(loopPeak,std::uint32_t(std::abs(pcm(i))));
        const auto peak=std::max(tailPeak,loopPeak);
        // Unity for complete silence avoids 0/0; unsigned 64-bit arithmetic
        // handles -32768 and a full-scale Q16 ratio without overflow.
        if(peak) gain=std::uint32_t((std::uint64_t(tailPeak)*65536)/peak);
    }
    write32(data.table,offset+4,loop);write32(data.table,offset+12,gain);
}
void Document::captureSliceChange(Edit& change,std::shared_ptr<const SliceData> after) {
    if(const auto it=slices_.find(change.number);it!=slices_.end()) change.beforeSlices=it->second;
    change.afterSlices=std::move(after);change.changesSlices=true;
}
bool Document::commitSlices(int number,SliceData data,const std::vector<SliceReference>& remap) {
    const auto& sample=monoSample(*this,number);
    const int count=data.flags[0];
    if(count<1 || count>128) throw std::runtime_error("Il campione deve contenere da 1 a 128 slice.");
    std::uint64_t previousEnd=0;
    for(int i=0;i<count;++i) {
        const auto start=read32(data.table,i*16),length=read32(data.table,i*16+8);
        const auto end=std::uint64_t(start)+length;
        if(!length || end>sample.frames || start<previousEnd)
            throw std::runtime_error("Le slice devono essere ordinate, senza sovrapposizioni e all'interno del campione.");
        previousEnd=end;
    }
    const auto before=sliceData(number);
    if(before.flags==data.flags && before.table==data.table) return false;
    HistoryEntry entry;
    Edit edit{number,names_.at(number),names_.at(number),{},{},false,false,{},{}};
    captureSliceChange(edit,std::make_shared<const SliceData>(std::move(data)));
    entry.samples.push_back(std::move(edit));
    for(const auto& ref:remap) {
        const auto offset=0x200+std::size_t(ref.pattern)*4280+patternPartOffset(ref.row)+2;
        entry.patternBytes.push_back({offset,effectiveRawByte(offset),static_cast<std::uint8_t>(ref.after)});
    }
    history_.resize(historyPosition_);history_.push_back(std::move(entry));++historyPosition_;
    applyEdit(history_.back().samples[0],true);
    applyPatternBytes(history_.back().patternBytes,true);rebuildSamples();
    return true;
}
bool Document::setSampleSliceRange(int number,int slice,std::uint32_t start,std::uint32_t end) {
    auto data=sliceData(number);requireSlice(slice,data.flags[0]);
    const auto& sample=monoSample(*this,number);
    if(start>end || end>=sample.frames) throw std::runtime_error("Inizio e fine slice fuori intervallo.");
    if(read32(data.table,slice*16)==start && read32(data.table,slice*16+8)==end-start+1) return false;
    write32(data.table,slice*16,start);write32(data.table,slice*16+8,end-start+1);
    recalculateSliceTail(sample,data,slice);
    return commitSlices(number,std::move(data));
}
std::vector<Document::SliceReference> Document::previewSliceRemap(int number,int slice,bool split) const {
    const auto data=sliceData(number);requireSlice(slice,data.flags[0]);
    if(!split && slice+1>=data.flags[0]) throw std::runtime_error("Scegli una slice con una successiva da unire.");
    std::vector<SliceReference> result;
    for(const auto& pattern:patterns_) for(int row=0;row<11;++row) {
        if(pattern.assignments[row]!=number) continue;
        const int before=patternPartSlice(pattern.number,row);
        // All and dangling references retain their exact raw byte.
        if(before<0 || before>=data.flags[0]) continue;
        const int after=split?(before>slice?before+1:before):(before>slice?before-1:before);
        if(before!=after) result.push_back({pattern.number,row,before,after});
    }
    return result;
}
bool Document::splitSampleSlice(int number,int slice,std::uint32_t frame) {
    auto data=sliceData(number);const int count=data.flags[0];requireSlice(slice,count);
    if(count==128) throw std::runtime_error("Il campione contiene già 128 slice.");
    const auto start=read32(data.table,slice*16),length=read32(data.table,slice*16+8);
    if(std::uint64_t(start)+length>monoSample(*this,number).frames || frame<=start || std::uint64_t(frame)>=std::uint64_t(start)+length) throw std::runtime_error("Il punto di divisione deve essere interno alla slice.");
    // Shift untouched records byte for byte; only the two new halves get
    // recalculated tail metadata. The unused last record is the only one consumed.
    std::move_backward(data.table.begin()+(slice+1)*16,data.table.begin()+count*16,data.table.begin()+(count+1)*16);
    std::copy_n(data.table.begin()+slice*16,16,data.table.begin()+(slice+1)*16);
    write32(data.table,slice*16+8,frame-start);
    write32(data.table,(slice+1)*16,frame);write32(data.table,(slice+1)*16+8,start+length-frame);
    data.flags[0]=static_cast<std::uint8_t>(count+1);
    const auto& sample=monoSample(*this,number);
    recalculateSliceTail(sample,data,slice);recalculateSliceTail(sample,data,slice+1);
    return commitSlices(number,std::move(data),previewSliceRemap(number,slice,true));
}
bool Document::mergeSampleSlices(int number,int left) {
    auto data=sliceData(number);const int count=data.flags[0];requireSlice(left,count);
    const auto remap=previewSliceRemap(number,left,false);
    const auto start=read32(data.table,left*16),rightStart=read32(data.table,(left+1)*16),rightLength=read32(data.table,(left+1)*16+8);
    const auto end=std::uint64_t(rightStart)+rightLength;
    if(end<=start || end>monoSample(*this,number).frames) throw std::runtime_error("Confini delle slice non validi.");
    write32(data.table,left*16+8,static_cast<std::uint32_t>(end-start));
    std::move(data.table.begin()+(left+2)*16,data.table.begin()+count*16,data.table.begin()+(left+1)*16);
    // Retain the former last record as unused opaque data.
    data.flags[0]=static_cast<std::uint8_t>(count-1);
    recalculateSliceTail(monoSample(*this,number),data,left);
    return commitSlices(number,std::move(data),remap);
}
bool Document::createSampleSlices(int number,int steps) {
    const auto& sample=monoSample(*this,number);
    if(sample.slice) return false;
    if(steps<1 || steps>128) throw std::runtime_error("La durata Slice deve essere da 1 a 128 step.");
    auto data=sliceData(number);data.flags={1,0,static_cast<std::uint8_t>(steps)};
    data.table.fill(0);write32(data.table,0,sample.start);write32(data.table,8,sample.end-sample.start+1);
    recalculateSliceTail(sample,data,0);
    return commitSlices(number,std::move(data));
}
bool Document::setSampleSliceSteps(int number,int steps) {
    if(steps<1 || steps>128) throw std::runtime_error("La durata Slice deve essere da 1 a 128 step.");
    auto data=sliceData(number);requireSlice(0,data.flags[0]);
    data.flags[2]=static_cast<std::uint8_t>(steps);return commitSlices(number,std::move(data));
}
} // namespace esx
