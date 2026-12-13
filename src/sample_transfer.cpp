#include "esx.hpp"
#include <algorithm>
#include <stdexcept>

namespace esx {
namespace {
std::size_t headerOffset(int number) {
    return number<256?0x1b0100+std::size_t(number)*40:0x1b2900+std::size_t(number-256)*44;
}
std::size_t partOffset(int pattern,int part) {
    return 0x200+std::size_t(pattern)*4280+patternPartOffset(part);
}
std::uint32_t read32(const std::vector<std::uint8_t>& b,std::size_t p) {
    return (std::uint32_t(b.at(p))<<24)|(std::uint32_t(b.at(p+1))<<16)|(std::uint32_t(b.at(p+2))<<8)|b.at(p+3);
}
std::size_t storage(const Sample& s) {
    return (16+std::size_t(s.frames)*2+(s.frames%2?2:4))*s.channels;
}
int bankChannels(int number) { return number<256?1:2; }
std::string slotText(int number) {
    Sample s; s.number=number; s.channels=bankChannels(number); return s.slot();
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
    captureParameterChange(target); captureSliceChange(target);
    target.afterCopy=std::move(copy); change.samples.push_back(std::move(target));
    if(move) {
        auto imported=imports_.find(source); auto copied=copies_.find(source);
        bool original=std::any_of(baseSamples_.begin(),baseSamples_.end(),[source](const auto& s){return s.number==source;});
        Edit removal{source,names_.at(source),{},imported==imports_.end()?nullptr:imported->second,{},removed_.count(source)!=0,original,{},{}};
        if(copied!=copies_.end()) removal.beforeCopy=copied->second;
        captureRangeChange(removal);
        captureParameterChange(removal); captureSliceChange(removal);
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
    parameters_=std::move(next.parameters_); slices_=std::move(next.slices_);
    samples_=std::move(next.samples_); patterns_=std::move(next.patterns_);
    return true;
}
std::shared_ptr<const Document::StoredSample> Document::snapshotSample(int number,const std::vector<std::uint8_t>& bytes) const {
    auto found=std::find_if(samples_.begin(),samples_.end(),[number](const auto& s){return s.number==number;});
    if(found==samples_.end()) throw std::runtime_error("Lo slot "+slotText(number)+" non contiene un campione.");
    const auto& sample=*found; auto h=headerOffset(number);
    // Snapshot the effective on-disk representation, including prior edits.
    auto copy=std::make_shared<StoredSample>(); copy->metadata=sample;
    copy->header.assign(bytes.begin()+h,bytes.begin()+h+(sample.channels==1?40:44));
    if(sample.channels==1) copy->slice.assign(bytes.begin()+0x1b4200+number*2048,bytes.begin()+0x1b4200+(number+1)*2048);
    for(int ch=0;ch<sample.channels;++ch) {
        auto start=audioBase+read32(bytes,h+8+ch*8);
        auto length=16+std::size_t(sample.frames)*2+(sample.frames%2?2:4);
        if(start>bytes.size() || length>bytes.size()-start) throw std::runtime_error("Blocco audio di origine fuori dal file.");
        copy->blocks[ch].assign(bytes.begin()+start,bytes.begin()+start+length);
    }
    return copy;
}
SampleBatchPreview Document::previewLayout(const std::map<int,std::shared_ptr<const StoredSample>>& placed,const std::set<int>& vacated,const std::map<int,int>& remap) const {
    SampleBatchPreview p; p.audioBytesBefore=audioBytes();
    std::map<int,const Sample*> after;
    for(const auto& s:samples_) after[s.number]=&s;
    for(int n:vacated) after.erase(n);
    for(const auto& entry:placed) after[entry.first]=&entry.second->metadata;
    for(const auto& entry:after) {
        p.audioBytesAfter+=std::size_t(entry.second->frames)*entry.second->channels*2;
        p.storageBytesAfter+=storage(*entry.second);
    }
    if(p.audioBytesAfter>maxAudioBytes || p.storageBytesAfter>maxAudioBytes)
        throw std::runtime_error("Memoria ESX insufficiente per questa operazione, incluse intestazioni e padding.");
    std::set<int> destinations;
    for(const auto& pattern:patterns_) for(auto value:pattern.assignments) {
        if(remap.count(value)) ++p.assignmentsToUpdate;
        if(placed.count(value) && !remap.count(value)) destinations.insert(pattern.number);
    }
    p.destinationPatterns.assign(destinations.begin(),destinations.end());
    return p;
}
bool Document::commitLayout(const std::map<int,std::shared_ptr<const StoredSample>>& placed,std::set<int> vacated,const std::map<int,int>& remap) {
    for(const auto& entry:placed) vacated.erase(entry.first);
    auto isBase=[this](int n){return std::any_of(baseSamples_.begin(),baseSamples_.end(),[n](const auto& s){return s.number==n;});};
    auto before=[&](int n) {
        auto imported=imports_.find(n); auto copied=copies_.find(n); auto name=names_.find(n);
        Edit e{n,name==names_.end()?std::optional<NameBytes>{}:name->second,{},imported==imports_.end()?nullptr:imported->second,{},removed_.count(n)!=0,false,{},{}};
        if(copied!=copies_.end()) e.beforeCopy=copied->second;
        captureRangeChange(e); captureParameterChange(e); captureSliceChange(e);
        return e;
    };
    HistoryEntry change;
    for(const auto& entry:placed) {
        auto e=before(entry.first);
        NameBytes name; std::copy_n(entry.second->header.begin(),8,name.begin());
        e.after=name; e.afterCopy=entry.second;
        // A base sample at this slot is hidden; the copy supplies the header.
        e.afterRemoved=removed_.count(entry.first)!=0 || isBase(entry.first);
        change.samples.push_back(std::move(e));
    }
    for(int n:vacated) {
        auto e=before(n); e.afterRemoved=isBase(n);
        change.samples.push_back(std::move(e));
    }
    for(const auto& pattern:patterns_) for(int part=0;part<14;++part) {
        auto target=remap.find(pattern.assignments[part]);
        if(target!=remap.end())
            change.assignments.push_back({partOffset(pattern.number,part),pattern.assignments[part],static_cast<std::uint16_t>(target->second)});
    }
    if(change.samples.empty() && change.assignments.empty()) return false;
    auto next=*this;
    for(const auto& edit:change.samples) next.applyEdit(edit,true);
    next.applyAssignments(change.assignments,true); next.rebuildSamples();
    Document::parse(next.serialize()); // All-or-nothing validation before committing history.
    history_.resize(historyPosition_); history_.push_back(std::move(change)); ++historyPosition_;
    names_=std::move(next.names_); imports_=std::move(next.imports_); copies_=std::move(next.copies_);
    removed_=std::move(next.removed_); assignmentOverrides_=std::move(next.assignmentOverrides_);
    ranges_=std::move(next.ranges_); parameters_=std::move(next.parameters_); slices_=std::move(next.slices_);
    samples_=std::move(next.samples_); patterns_=std::move(next.patterns_);
    return true;
}
std::vector<std::pair<int,int>> Document::planSampleTransfer(const std::vector<int>& input,int first) const {
    std::set<int> sources(input.begin(),input.end());
    if(sources.empty()) throw std::runtime_error("Seleziona almeno un campione.");
    const int channels=bankChannels(*sources.begin());
    if(bankChannels(*sources.rbegin())!=channels) throw std::runtime_error("Seleziona campioni dello stesso tipo: soltanto mono oppure soltanto stereo.");
    if(bankChannels(first)!=channels || first<0 || first>=384) throw std::runtime_error("Il primo slot di destinazione deve essere nello stesso banco dei campioni.");
    std::vector<std::pair<int,int>> plan; auto slots=freeSlots(channels); auto source=sources.begin();
    for(int slot:slots) {
        if(slot<first) continue;
        if(source==sources.end()) break;
        plan.emplace_back(*source++,slot);
    }
    if(source!=sources.end())
        throw std::runtime_error("Dopo lo slot "+slotText(first)+" ci sono soltanto "+std::to_string(plan.size())+" slot liberi per "+std::to_string(sources.size())+" campioni.");
    return plan;
}
SampleBatchPreview Document::previewSampleBatch(const std::vector<std::pair<int,int>>& plan,SampleTransferMode mode) const {
    if(plan.empty()) throw std::runtime_error("Nessun campione da trasferire.");
    auto occupied=[this](int n){return std::any_of(samples_.begin(),samples_.end(),[n](const auto& s){return s.number==n;});};
    std::set<int> sources,destinations;
    for(const auto& item:plan) {
        if(!occupied(item.first)) throw std::runtime_error("Lo slot di origine "+slotText(item.first)+" non contiene un campione.");
        if(item.second<0 || item.second>=384 || bankChannels(item.second)!=bankChannels(item.first))
            throw std::runtime_error("Scegli destinazioni nello stesso banco mono o stereo dell'origine.");
        if(item.first==item.second) throw std::runtime_error("Origine e destinazione devono essere diverse.");
        if(!sources.insert(item.first).second || !destinations.insert(item.second).second)
            throw std::runtime_error("Ogni slot può comparire una sola volta come origine e come destinazione.");
    }
    std::map<int,std::shared_ptr<const StoredSample>> placed; std::set<int> vacated; std::map<int,int> remap;
    auto metadata=[this](int n){auto c=std::make_shared<StoredSample>(); c->metadata=*std::find_if(samples_.begin(),samples_.end(),[n](const auto& s){return s.number==n;}); return c;};
    if(mode==SampleTransferMode::Swap) {
        if(plan.size()!=1) throw std::runtime_error("Lo scambio riguarda esattamente due campioni.");
        const auto [a,b]=plan.front();
        if(!occupied(b)) throw std::runtime_error("Lo scambio richiede due slot occupati; per uno slot libero usa Sposta.");
        placed[b]=metadata(a); placed[a]=metadata(b); remap={{a,b},{b,a}};
    } else {
        for(const auto& item:plan) {
            if(occupied(item.second) && !(mode==SampleTransferMode::Move && sources.count(item.second)))
                throw std::runtime_error("La destinazione "+slotText(item.second)+" è occupata. Usa uno slot libero oppure Scambia.");
            placed[item.second]=metadata(item.first);
            if(mode==SampleTransferMode::Move) {vacated.insert(item.first); remap[item.first]=item.second;}
        }
    }
    auto p=previewLayout(placed,vacated,remap); p.mode=mode; p.plan=plan;
    std::set<int> used;
    for(const auto& pattern:patterns_) for(auto value:pattern.assignments) if(sources.count(value) || (mode==SampleTransferMode::Swap && destinations.count(value))) used.insert(pattern.number);
    p.sourcePatterns.assign(used.begin(),used.end());
    return p;
}
bool Document::transferSamples(const std::vector<std::pair<int,int>>& plan,SampleTransferMode mode,bool allowAssigned) {
    auto preview=previewSampleBatch(plan,mode);
    if(!allowAssigned && !preview.destinationPatterns.empty())
        throw std::runtime_error("Conferma le destinazioni: alcuni pattern sono già assegnati a slot vuoti di destinazione e useranno i nuovi suoni.");
    auto bytes=serialize();
    std::map<int,std::shared_ptr<const StoredSample>> placed; std::set<int> vacated; std::map<int,int> remap;
    if(mode==SampleTransferMode::Swap) {
        const auto [a,b]=plan.front();
        placed[b]=snapshotSample(a,bytes); placed[a]=snapshotSample(b,bytes); remap={{a,b},{b,a}};
    } else for(const auto& item:plan) {
        placed[item.second]=snapshotSample(item.first,bytes);
        if(mode==SampleTransferMode::Move) {vacated.insert(item.first); remap[item.first]=item.second;}
    }
    return commitLayout(placed,vacated,remap);
}
SampleClip Document::copySample(int number) const {
    return *snapshotSample(number,serialize());
}
std::vector<int> Document::planPaste(const std::vector<SampleClip>& clips,int start) const {
    std::vector<int> result; std::set<int> taken;
    for(const auto& clip:clips) {
        const int channels=clip.metadata.channels;
        if(channels!=1 && channels!=2) throw std::runtime_error("Campione negli appunti non valido.");
        const int low=channels==1?0:256,high=channels==1?256:384;
        const int begin=start>=low && start<high?start:low;
        auto slots=freeSlots(channels); int chosen=-1;
        for(int i=0;i<high-low && chosen<0;++i) {
            int n=low+(begin-low+i)%(high-low);
            if(!taken.count(n) && std::binary_search(slots.begin(),slots.end(),n) && assignmentCount(n)==0) chosen=n;
        }
        if(chosen<0) throw std::runtime_error(std::string("Nessuno slot ")+(channels==1?"mono":"stereo")+" libero e senza assegnazioni per incollare tutti i campioni.");
        taken.insert(chosen); result.push_back(chosen);
    }
    return result;
}
namespace {
void validateClip(const SampleClip& clip,int destination) {
    const auto& m=clip.metadata; auto length=16+std::size_t(m.frames)*2+(m.frames%2?2:4);
    if(m.channels!=bankChannels(destination) || destination<0 || destination>=384)
        throw std::runtime_error("Incolla i campioni mono negli slot mono e quelli stereo negli slot stereo.");
    if(clip.header.size()!=(m.channels==1?40u:44u) || clip.slice.size()!=(m.channels==1?2048u:0u))
        throw std::runtime_error("Campione negli appunti non valido.");
    for(int ch=0;ch<2;++ch)
        if(clip.blocks[ch].size()!=(ch<m.channels?length:0)) throw std::runtime_error("Audio del campione negli appunti non valido.");
}
}
SampleBatchPreview Document::previewPaste(const std::vector<SampleClip>& clips,const std::vector<int>& destinations) const {
    if(clips.empty()) throw std::runtime_error("Gli appunti non contengono campioni.");
    if(clips.size()!=destinations.size()) throw std::runtime_error("Indica una destinazione per ogni campione da incollare.");
    std::map<int,std::shared_ptr<const StoredSample>> placed;
    for(std::size_t i=0;i<clips.size();++i) {
        int d=destinations[i]; validateClip(clips[i],d);
        if(std::any_of(samples_.begin(),samples_.end(),[d](const auto& s){return s.number==d;}))
            throw std::runtime_error("La destinazione "+slotText(d)+" è occupata.");
        if(!placed.emplace(d,std::make_shared<StoredSample>(clips[i])).second) throw std::runtime_error("Destinazioni ripetute.");
    }
    auto p=previewLayout(placed,{},{});
    for(std::size_t i=0;i<clips.size();++i) p.plan.emplace_back(static_cast<int>(i),destinations[i]);
    return p;
}
bool Document::pasteSamples(const std::vector<SampleClip>& clips,const std::vector<int>& destinations,bool allowAssigned) {
    auto preview=previewPaste(clips,destinations);
    if(!allowAssigned && !preview.destinationPatterns.empty())
        throw std::runtime_error("Conferma le destinazioni: alcuni pattern sono già assegnati a slot vuoti di destinazione e useranno i nuovi suoni.");
    std::map<int,std::shared_ptr<const StoredSample>> placed;
    for(std::size_t i=0;i<clips.size();++i) placed[destinations[i]]=std::make_shared<StoredSample>(clips[i]);
    return commitLayout(placed,{},{});
}
} // namespace esx
