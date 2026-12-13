#include "song_playback.hpp"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <tuple>

namespace esx {
namespace {
using Event=std::array<std::uint8_t,8>;
int word(const Event& e,int at) {return e[at]*256+e[at+1];}
int noteRow(int part) {return part<9?part:part==9?15:part<12?part-1:part<15?part-1:14;}
bool smoothOperation(int operation) {
    if(patternMotionEffect(operation)>=0 || operation==0x1e0) return true;
    const auto p=patternMotionParameter(operation);using P=PartParameter;
    return p && (*p==P::Pitch || *p==P::Cutoff || *p==P::Resonance || *p==P::EgIntensity || *p==P::Level || *p==P::Pan || *p==P::EgTime || *p==P::ModSpeed || *p==P::ModDepth);
}
bool controlOperation(int operation) {
    if(patternMotionParameter(operation)) return true;
    if(operation>=0 && operation<0x1e0 && (operation&31)==23) return true;
    return operation==0x1e1 || (operation>=0x1e4 && operation<=0x1ef) || operation==0x1f5;
}
double gateLength(int raw) {
    // TABLE19 extends the quarter/half/whole-step gate encoding to 16 bits.
    if(raw<32768) return (raw+1)*0.25;
    if(raw<49152) return 8192+(raw-32767)*0.5;
    return 16384+(raw-49151);
}
const PatternPlayback& first(const SongPlayback& data) {
    if(data.positions.empty() || data.positions.front().segments.empty() || !data.positions.front().segments.front().audio)
        throw std::runtime_error("La song non contiene posizioni riproducibili.");
    return *data.positions.front().segments.front().audio;
}
}
SongPlayback SongPlayback::prepare(const Document& doc,int song,int outputRate,double tube) {
    if(song<0 || song>=int(doc.songs().size())) throw std::runtime_error("Song non trovata.");
    if(outputRate<8000 || outputRate>192000 || !(tube>=0 && tube<=1)) throw std::runtime_error("Impostazioni del playback Song non valide.");
    if(const auto problem=doc.songEventProblem();!problem.empty()) throw std::runtime_error(problem);
    SongPlayback result;result.rate=outputRate;
    std::map<int,int> visited;
    std::map<int,std::shared_ptr<const WavAudio>> pcm;
    using Key=std::tuple<int,double,int,std::uint16_t,std::map<int,int>,std::map<int,std::array<float,patternStepCount>>,std::vector<Event>>;
    std::map<Key,std::shared_ptr<const PatternPlayback>> cache;
    std::size_t preparedBytes=0;
    while(!visited.count(song)) {
        visited[song]=int(result.positions.size());
        const auto& source=doc.songs()[song];
        if(source.positions.empty() || source.nextSong<0 || source.nextSong>songCount || !(source.tempo>=20 && source.tempo<=300))
            throw std::runtime_error("Song "+source.slot()+": tempo, lunghezza o song successiva non validi.");
        auto events=doc.songEvents(std::size_t(song));
        std::stable_sort(events.begin(),events.end(),[](const auto& a,const auto& b){return std::tie(a[0],a[1])<std::tie(b[0],b[1]);});
        PatternPlayback::Options options;options.pcm=&pcm;
        int previous=-1;
        std::size_t cursor=0;
        for(std::size_t pos=0;pos<source.positions.size();++pos) {
            const auto& assigned=source.positions[pos];
            if(assigned.pattern<0 || assigned.pattern>=int(doc.patterns().size()) || assigned.noteOffset<-24 || assigned.noteOffset>24)
                throw std::runtime_error("Song "+source.slot()+": pattern o trasposizione non validi.");
            const auto& pattern=doc.patterns()[assigned.pattern];
            if(previous<0 || assigned.pattern!=previous) {
                options.controls.clear();
                if(previous<0 || !source.tempoLock) options.tempo=source.tempoLock?source.tempo:pattern.tempo;
                if(previous<0 || !source.muteHold) options.mute=pattern.partStatus[0];
            }
            previous=assigned.pattern;options.transpose=assigned.noteOffset;options.notes.clear();options.smooth.clear();
            std::map<int,std::vector<Event>> changes;
            std::vector<Event> notes;
            while(cursor<events.size() && events[cursor][0]==pos) {
                auto event=events[cursor++];
                const int bar=event[1]/16,step=event[1]%16,operation=word(event,2);
                if(bar>=pattern.bars || step>=pattern.lastStep) continue; // masked recorded data stays in the file
                if(operation==0x4000) {
                    if(event[4]>15 || event[5]>127) throw std::runtime_error("Nota registrata non valida nella Song "+source.slot()+".");
                    const int row=noteRow(event[4]);
                    options.notes.push_back({int(event[1]),row,int(event[5]),gateLength(word(event,6))});
                    event[0]=0;notes.push_back(event);
                } else {
                    if(operation!=0x203 && operation!=0x1f7 && (!controlOperation(operation) || event[5]>127))
                        throw std::runtime_error("Evento registrato non supportato nella Song "+source.slot()+": operazione "+std::to_string(operation)+".");
                    changes[bar*pattern.lastStep+step].push_back(event);
                }
            }
            const int count=pattern.bars*pattern.lastStep;
            if(count<=0 || count>128) throw std::runtime_error("Lunghezza pattern non valida nella Song "+source.slot()+".");
            // Continuous recorded controls have precedence over pattern motion.
            // Interpolate to the next recorded value, then hold the last value.
            std::map<int,std::map<int,int>> curves;
            for(const auto& [operation,value]:options.controls) if(smoothOperation(operation)) curves[operation][0]=value;
            for(const auto& [step,recorded]:changes) for(const auto& event:recorded) if(smoothOperation(word(event,2))) curves[word(event,2)][step]=event[5];
            for(const auto& [operation,values]:curves) {
                auto& curve=options.smooth[operation];curve.fill(float(values.begin()->second));
                for(int n=0;n<count;++n) {
                    auto right=values.upper_bound(n);auto left=right==values.begin()?right:std::prev(right);
                    double value=left->second;
                    if(right!=values.end() && right!=left) value+=(right->second-value)*double(n-left->first)/(right->first-left->first);
                    curve[(n/pattern.lastStep)*16+n%pattern.lastStep]=float(value);
                }
            }
            changes[0];changes[count];
            Position position;position.song=song;position.position=int(pos);position.pattern=assigned.pattern;position.start=result.frames;
            for(auto it=changes.begin();it!=changes.end() && it->first<count;++it) {
                for(const auto& event:it->second) {
                    const int operation=word(event,2);
                    if(operation==0x203) {// Factory ESX events use seven fractional bits (all 216 factory tempo events are exact integers).
                    options.tempo=word(event,6)/128.;if(!(options.tempo>=20 && options.tempo<=300)) throw std::runtime_error("Evento tempo fuori intervallo nella Song "+source.slot()+".");}
                    else if(operation==0x1f7) options.mute=static_cast<std::uint16_t>(word(event,6));
                    else options.controls[operation]=event[5];
                }
                const Key key{assigned.pattern,options.tempo,options.transpose,*options.mute,options.controls,options.smooth,notes};
                auto found=cache.find(key);
                if(found==cache.end()) {
                    auto prepared=PatternPlayback::prepare(doc,std::size_t(assigned.pattern),outputRate,nullptr,&options);prepared.tubeGain=tube;
                    PatternRenderer::validate(prepared);
                    preparedBytes+=sizeof(prepared)+prepared.events.size()*sizeof(PatternPlayback::Event)+prepared.sounds.size()*sizeof(PatternPlayback::Part)+prepared.curves.size()*sizeof(PatternPlayback::Curve);
                    preparedBytes+=options.controls.size()*64+options.smooth.size()*(64+sizeof(std::array<float,patternStepCount>))+notes.size()*sizeof(Event);
                    for(const auto& p:prepared.parts) preparedBytes+=p.sample.patterns.size()*sizeof(int);
                    for(const auto& p:prepared.sounds) preparedBytes+=p.sample.patterns.size()*sizeof(int);
                    if(preparedBytes>256*1024*1024) throw std::runtime_error("La catena supera il limite di 256 MiB di dati preparati per l'anteprima Song.");
                    found=cache.emplace(key,std::make_shared<const PatternPlayback>(std::move(prepared))).first;
                }
                const double frames=(std::next(it)->first-it->first)*found->second->stepFrames;
                position.segments.push_back({found->second,it->first,frames,position.frames});position.frames+=frames;
            }
            result.frames+=position.frames;
            position.next=int(result.positions.size())+1;result.positions.push_back(std::move(position));
        }
        if(source.nextSong==0) {result.positions.back().next=-1;break;}
        song=source.nextSong-1;
        if(visited.count(song)) {result.cycle=visited.at(song);result.positions.back().next=result.cycle;break;}
    }
    return result;
}
SongPlayhead SongPlayback::at(std::uint64_t frame,bool loop) const noexcept {
    if(positions.empty()) return {};
    double local=double(frame);
    if(local>=frames) {
        const double start=cycle>=0?positions[cycle].start:0;
        if(cycle<0 && !loop) return {};
        local=start+std::fmod(local-start,frames-start);
    }
    auto node=std::upper_bound(positions.begin(),positions.end(),local,[](double f,const auto& p){return f<p.start;});
    if(node!=positions.begin()) --node;
    local-=node->start;
    auto segment=std::upper_bound(node->segments.begin(),node->segments.end(),local,[](double f,const auto& s){return f<s.start;});
    if(segment!=node->segments.begin()) --segment;
    const int n=segment->firstStep+int((local-segment->start)/segment->audio->stepFrames);
    const int last=segment->audio->lastStep;
    return {node->song,node->position,node->pattern,(n/last)*16+n%last};
}
SongRenderer::SongRenderer(SongPlayback data,bool loop):data_(std::move(data)),renderer_(first(data_),true),loop_(loop) {
    if(data_.cycle<-1 || data_.cycle>=int(data_.positions.size()) || !(data_.frames>0) || !std::isfinite(data_.frames)) throw std::runtime_error("Durata o ciclo Song non validi.");
    const auto near=[](double a,double b){return std::isfinite(a) && std::abs(a-b)<=std::max(1e-6,std::abs(b)*1e-12);};
    double total=0;
    for(std::size_t i=0;i<data_.positions.size();++i) {
        const auto& position=data_.positions[i];
        if(position.segments.empty() || position.next<-1 || position.next>=int(data_.positions.size())) throw std::runtime_error("Collegamento Song non valido.");
        if(position.song<0 || position.song>=64 || position.position<0 || position.position>=256 || position.pattern<0 || position.pattern>=256 || !near(position.start,total)) throw std::runtime_error("Posizione Song non valida.");
        if(position.next!=(i+1<data_.positions.size()?int(i+1):data_.cycle)) throw std::runtime_error("Catena Song non valida.");
        double local=0;
        for(std::size_t j=0;j<position.segments.size();++j) {
            const auto& segment=position.segments[j];
            if(!segment.audio || !(segment.frames>0) || !std::isfinite(segment.frames) || segment.audio->rate!=data_.rate) throw std::runtime_error("Segmento Song non valido.");
            PatternRenderer::validate(*segment.audio);
            const auto& audio=*segment.audio;
            const int end=j+1<position.segments.size()?position.segments[j+1].firstStep:audio.bars*audio.lastStep;
            if((j==0 && segment.firstStep!=0) || segment.firstStep<0 || end<=segment.firstStep || end>audio.bars*audio.lastStep || !near(segment.start,local) || !near(segment.frames,(end-segment.firstStep)*audio.stepFrames)) throw std::runtime_error("Confini del segmento Song non validi.");
            local+=segment.frames;
        }
        if(!near(position.frames,local)) throw std::runtime_error("Durata della posizione Song non valida.");
        total+=local;
    }
    if(!near(data_.frames,total)) throw std::runtime_error("Durata della catena Song non valida.");
    until_=data_.positions[0].segments[0].frames;
    renderer_.transition(*data_.positions[0].segments[0].audio,0,0);
}
void SongRenderer::advance() noexcept {
    while(!ended_ && double(frame())>=until_) {
        const int old=position_;
        if(++segment_>=int(data_.positions[position_].segments.size())) {
            segment_=0;position_=data_.positions[position_].next;
            if(position_<0) {if(loop_) position_=0;else {ended_=true;return;}}
        }
        const auto& position=data_.positions[position_];const auto& segment=position.segments[segment_];
        boundary_=until_;until_+=segment.frames;
        renderer_.transition(*segment.audio,boundary_,segment.firstStep*segment.audio->stepFrames,data_.positions[old].pattern==position.pattern);
    }
}
SongPlayhead SongRenderer::cursor() const noexcept {
    if(ended_) return {};
    const auto& p=data_.positions[position_];const auto& s=p.segments[segment_];
    const int last=s.audio->lastStep,n=std::clamp(s.firstStep+int((double(frame())-boundary_)/s.audio->stepFrames),0,s.audio->bars*last-1);
    return {p.song,p.position,p.pattern,(n/last)*16+n%last};
}
void SongRenderer::render(float* left,float* right,std::size_t count) noexcept {
    std::size_t done=0;
    while(done<count) {
        advance();
        if(ended_) {std::fill(left+done,left+count,0);std::fill(right+done,right+count,0);return;}
        const auto size=std::min(count-done,std::size_t(std::max(1.,std::ceil(until_-double(frame())))));
        const auto start=frame();renderer_.render(left+done,right+done,size);
        const auto& position=data_.positions[position_];
        if(!loop_ && position.next<0 && segment_+1==int(position.segments.size())) for(std::size_t i=0;i<size;++i) {
            const auto fade=std::clamp((until_-double(start+i))/64.,0.,1.);left[done+i]*=float(fade);right[done+i]*=float(fade);
        }
        done+=size;
    }
    advance();
}
}
