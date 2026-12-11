#include "esx.hpp"
#include <algorithm>
#include <stdexcept>

namespace esx {
namespace {
std::size_t headerOffset(int number) {
    return number<256?0x1b0100+std::size_t(number)*40:0x1b2900+std::size_t(number-256)*44;
}
std::size_t partOffset(int pattern,int part) {
    return 0x200+std::size_t(pattern)*4280+(part<9?24+part*34:part<11?330+(part-9)*274:878+(part-11)*32);
}
std::uint32_t read32(const std::vector<std::uint8_t>& b,std::size_t p) {
    return (std::uint32_t(b.at(p))<<24)|(std::uint32_t(b.at(p+1))<<16)|(std::uint32_t(b.at(p+2))<<8)|b.at(p+3);
}
std::size_t storage(const Sample& s) {
    return (16+std::size_t(s.frames)*2+(s.frames%2?2:4))*s.channels;
}
}
TransferPreview Document::previewTransfer(int source,int destination,bool move) const {
    auto found=std::find_if(samples_.begin(),samples_.end(),[source](const auto& s){return s.number==source;});
    if(found==samples_.end()) throw std::runtime_error("Lo slot di origine non contiene un campione.");
    if(destination<0 || destination>=384 || (destination<256?1:2)!=found->channels)
        throw std::runtime_error("Scegli uno slot dello stesso banco mono o stereo.");
    if(std::any_of(samples_.begin(),samples_.end(),[destination](const auto& s){return s.number==destination;}))
        throw std::runtime_error("La destinazione deve essere uno slot libero diverso dall'origine.");
    TransferPreview p; p.source=source; p.destination=destination; p.move=move;
    p.audioBytesBefore=audioBytes(); p.audioBytesAfter=p.audioBytesBefore+(move?0:std::size_t(found->frames)*found->channels*2);
    p.sourcePatterns=found->patterns;
    for(const auto& sample:samples_) p.storageBytesAfter+=storage(sample);
    if(!move) p.storageBytesAfter+=storage(*found);
    if(p.audioBytesAfter>maxAudioBytes || p.storageBytesAfter>maxAudioBytes)
        throw std::runtime_error("Memoria ESX insufficiente per duplicare il campione, incluse intestazioni e padding.");
    for(const auto& pattern:patterns_) {
        if(std::find(pattern.samples.begin(),pattern.samples.end(),destination)!=pattern.samples.end()) p.destinationPatterns.push_back(pattern.number);
        if(move) p.assignmentsToUpdate+=std::count(pattern.assignments.begin(),pattern.assignments.end(),source);
    }
    return p;
}
bool Document::transferSample(int source,int destination,bool move,bool allowAssignedDestination) {
    auto preview=previewTransfer(source,destination,move);
    if(!allowAssignedDestination && !preview.destinationPatterns.empty())
        throw std::runtime_error("Conferma la destinazione: alcuni pattern sono già assegnati a questo slot vuoto e useranno il nuovo suono.");
    const auto& sample=*std::find_if(samples_.begin(),samples_.end(),[source](const auto& s){return s.number==source;});
    // Snapshot the effective on-disk representation, including prior edits.
    // This preserves raw names, tuning, loop/stretch/slice, reserved fields,
    // chunk flags and padding without a conversion through the WAV importer.
    auto bytes=serialize(); auto h=headerOffset(source);
    auto copy=std::make_shared<StoredSample>(); copy->metadata=sample;
    copy->header.assign(bytes.begin()+h,bytes.begin()+h+(sample.channels==1?40:44));
    if(sample.channels==1) copy->slice.assign(bytes.begin()+0x1b4200+source*2048,bytes.begin()+0x1b4200+(source+1)*2048);
    for(int ch=0;ch<sample.channels;++ch) {
        auto start=audioBase+read32(bytes,h+8+ch*8);
        auto length=16+std::size_t(sample.frames)*2+(sample.frames%2?2:4);
        if(start>bytes.size() || length>bytes.size()-start) throw std::runtime_error("Blocco audio di origine fuori dal file.");
        copy->blocks[ch].assign(bytes.begin()+start,bytes.begin()+start+length);
    }
    HistoryEntry change;
    Edit target{destination,{},names_.at(source),{},{},removed_.count(destination)!=0,removed_.count(destination)!=0,{},{}};
    captureRangeChange(target);
    captureParameterChange(target);
    target.afterCopy=std::move(copy); change.samples.push_back(std::move(target));
    if(move) {
        auto imported=imports_.find(source); auto copied=copies_.find(source);
        bool original=std::any_of(baseSamples_.begin(),baseSamples_.end(),[source](const auto& s){return s.number==source;});
        Edit removal{source,names_.at(source),{},imported==imports_.end()?nullptr:imported->second,{},removed_.count(source)!=0,original,{},{}};
        if(copied!=copies_.end()) removal.beforeCopy=copied->second;
        captureRangeChange(removal);
        captureParameterChange(removal);
        change.samples.push_back(std::move(removal));
        for(const auto& pattern:patterns_) for(int part=0;part<14;++part)
            if(pattern.assignments[part]==source)
                change.assignments.push_back({partOffset(pattern.number,part),static_cast<std::uint16_t>(source),static_cast<std::uint16_t>(destination)});
    }
    auto next=*this;
    for(const auto& edit:change.samples) next.applyEdit(edit,true);
    next.applyAssignments(change.assignments,true); next.rebuildSamples();
    Document::parse(next.serialize()); // All-or-nothing validation before committing history.
    history_.resize(historyPosition_); history_.push_back(std::move(change)); ++historyPosition_;
    names_=std::move(next.names_); imports_=std::move(next.imports_); copies_=std::move(next.copies_);
    removed_=std::move(next.removed_); assignmentOverrides_=std::move(next.assignmentOverrides_);
    ranges_=std::move(next.ranges_);
    parameters_=std::move(next.parameters_);
    samples_=std::move(next.samples_); patterns_=std::move(next.patterns_);
    return true;
}
} // namespace esx
