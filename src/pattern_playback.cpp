#include "pattern_playback.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace esx {
namespace {
// Semitone anchors from ESX-1 manual p.47. Intermediate knob values use
// linear interpolation in semitones; the exact hardware curve is unmeasured.
double drumPitch(int raw) {
    static constexpr int anchors[]={0,6,9,12,15,18,21,24,27,30,33,36,39,41,43,45,47,49,51,53,55,57,59,61,63};
    const int value=std::clamp(raw-64,-63,63),x=std::abs(value);
    int n=0;while(n<24 && x>anchors[n+1]) ++n;
    const double semitones=n==24?24:n+double(x-anchors[n])/(anchors[n+1]-anchors[n]);
    return std::exp2((value<0?-semitones:semitones)/12.);
}
}
double ampEgSeconds(int raw) {
    // Not documented by Korg: an exponential curve from 10 ms (0) to about
    // 5 s (126). 127, the factory default (802 of the 1474 factory parts
    // with steps, nearly all Gate), lets the sample play out.
    if(raw>=127) return std::numeric_limits<double>::infinity();
    return 0.01*std::pow(500.,std::clamp(raw,0,126)/127.);
}
double filterCutoffHz(double knob) {return 20.*std::exp2(std::clamp(knob,0.,127.)/127.*10.);}
double filterDamping(int resonance) {return 2./std::pow(30.,std::clamp(resonance,0,127)/127.);}
double modulationHz(int speed) {return 0.1*std::pow(300.,std::clamp(speed,0,127)/127.);}
double modulationSyncNotes(int speed) {
    static constexpr double notes[]={8,6,4,3,2,1.5,1,0.75,0.5,0.375,1./3,0.25,0.1875,1./6,0.125,1./12,0.0625,1./24,1./32,1./64};
    return notes[std::clamp(speed,0,127)*20/128];
}
double glideSteps(int glide) {return std::clamp(glide,0,127)/127.*4.;}
PatternPlayback PatternPlayback::prepare(const Document& doc,std::size_t index,int outputRate,const PatternPlayback* reuse) {
    if(index>=doc.patterns().size()) throw std::runtime_error("Pattern non trovato.");
    if(outputRate<8000 || outputRate>192000) throw std::runtime_error("Frequenza di ascolto non valida.");
    const auto& pattern=doc.patterns()[index];
    if(!std::isfinite(pattern.tempo) || pattern.tempo<20 || pattern.tempo>300 || pattern.bars<1 || pattern.bars>8 || pattern.lastStep<1 || pattern.lastStep>16)
        throw std::runtime_error("Tempo o lunghezza del pattern non validi per l'ascolto.");
    PatternPlayback out;out.rate=outputRate;out.bars=pattern.bars;out.lastStep=pattern.lastStep;
    static constexpr double stepsPerQuarter[]={4,8,3,6};
    if(pattern.beat<0 || pattern.beat>3) throw std::runtime_error("Beat non valido per l'ascolto.");
    out.stepFrames=outputRate*60./pattern.tempo/stepsPerQuarter[pattern.beat];
    out.cycleFrames=out.stepFrames*out.bars*out.lastStep;
    std::map<int,std::shared_ptr<const WavAudio>> cache;
    const auto accentSteps=doc.patternSteps(index,15);
    const double accentLevel=std::clamp(doc.patternPartParameter(index,15,PartParameter::Level),0,127)/127.;
    for(int row=0;row<patternPlaybackParts;++row) {
        // The Stretch parts need time stretching, which isn't implemented.
        if(row==11 || row==12 || patternStereoMaster(pattern,row)>=0) continue;
        const bool keyboard=row==9 || row==10,slicePart=row==13;
        const bool audible=doc.patternSoloMode(index)?doc.patternPartSoloed(index,row):!doc.patternPartFlag(index,PatternPartFlag::Mute,row);
        if(!audible) continue;
        const auto number=pattern.assignments[std::size_t(row)];
        const auto found=std::find_if(doc.samples().begin(),doc.samples().end(),[&](const auto& s){return s.number==number;});
        if(found==doc.samples().end() || !patternSampleCompatible(row,*found)) continue;
        // Slice part: each step plays the slice whose position in the slice
        // sample matches the step (counting from the start of the pattern,
        // repeated every slice-step count), and stays silent where none does.
        std::vector<SampleSlice> slices;
        std::vector<int> sliceAt;
        if(slicePart) {
            slices=doc.sampleSlices(*found);
            sliceAt.assign(std::size_t(std::max(0,doc.sampleSliceSteps(*found))),-1);
            for(std::size_t i=0;i<slices.size();++i)
                if(slices[i].length>0 && slices[i].step>=0 && std::size_t(slices[i].step)<sliceAt.size() && sliceAt[std::size_t(slices[i].step)]<0)
                    sliceAt[std::size_t(slices[i].step)]=int(i);
            if(std::none_of(sliceAt.begin(),sliceAt.end(),[](int i){return i>=0;})) continue;
        }
        auto& part=out.parts[std::size_t(row)];part.sample=*found;
        // A single slice plays its region of the slice table as a one shot;
        // All (or a sample without slices) plays the markers as usual. A
        // slice the sample doesn't have stays silent rather than playing
        // the whole waveform in its place.
        std::optional<SampleSlice> region;
        if(!slicePart && found->channels==1 && found->slice && doc.patternPartSlice(index,row)>=0) {
            const auto slices=doc.sampleSlices(*found);
            const auto chosen=std::size_t(doc.patternPartSlice(index,row));
            if(chosen>=slices.size() || slices[chosen].length==0) continue;
            region=slices[chosen];
        }
        if(!cache.count(number)) {
            auto decoded=std::make_shared<WavAudio>(WavAudio::parse(doc.wav(*found)));
            std::shared_ptr<const WavAudio> shared=decoded;
            if(reuse) for(const auto& other:reuse->parts)
                if(other.audio && other.audio->rate==decoded->rate && other.audio->channels==decoded->channels && other.audio->pcm==decoded->pcm) {shared=other.audio;break;}
            cache[number]=shared;
        }
        if(region) {
            if(std::uint64_t(region->start)+region->length>cache.at(number)->frames()) continue;
            part.sample.start=region->start;part.sample.end=region->start+region->length-1;part.sample.loop.reset();
        } else if(found->start>found->end || found->end>=cache.at(number)->frames()) throw std::runtime_error("Marker del campione non validi.");
        part.audio=cache.at(number);
        const auto parameter=[&](PartParameter p){return doc.patternPartParameter(index,row,p);};
        part.gain=std::clamp(parameter(PartParameter::Level),0,127)/127.*(found->level==1?1.:std::pow(10.,-12./20.));
        const int pan=std::clamp(parameter(PartParameter::Pan),0,127);
        part.pan=pan<64?(pan-64)/64.:(pan-64)/63.;
        part.pitch=keyboard?1.:drumPitch(parameter(PartParameter::Pitch));
        part.reverse=parameter(PartParameter::Reverse)!=0;
        part.stereo=found->channels==2 && (row==0 || row==2);
        const double start=std::clamp(parameter(PartParameter::StartPoint),0,127)/127.;
        part.sample.start+=static_cast<std::uint32_t>(start*(part.sample.end-part.sample.start));
        // Manual p.41: the loop point is ignored for drum parts (one shot);
        // slices play one shot too.
        if(!keyboard) part.sample.loop.reset();
        if(part.sample.loop && (*part.sample.loop<part.sample.start || *part.sample.loop>=part.sample.end)) part.sample.loop.reset();
        // TABLE6/7 Amp EG 0 = Gate (full level, off after EG Time), 1 = EG (decay over EG Time).
        part.decay=parameter(PartParameter::AmpEg)!=0;
        part.egFrames=ampEgSeconds(parameter(PartParameter::EgTime))*outputRate;
        // Filter: a fully open LPF (127) or HPF (0) without EG leaves the
        // sound unchanged and is skipped.
        const int filterType=parameter(PartParameter::FilterType),cutoff=std::clamp(parameter(PartParameter::Cutoff),0,127);
        part.filterEg=std::clamp(parameter(PartParameter::EgIntensity),1,127)-64;
        part.cutoff=cutoff;part.damping=filterDamping(parameter(PartParameter::Resonance));
        // Modulation; Mod Type 5..7 and Mod Dest 4..7 aren't defined.
        part.modType=parameter(PartParameter::ModType);part.modDest=parameter(PartParameter::ModDest);
        part.modDepth=part.modType<=4 && part.modDest<=3?std::clamp(parameter(PartParameter::ModDepth),1,127)-64:0;
        const int speed=parameter(PartParameter::ModSpeed);
        part.modFrames=parameter(PartParameter::BpmSync)?modulationSyncNotes(speed)*4*outputRate*60./pattern.tempo:outputRate/modulationHz(speed);
        if(keyboard) part.glideFrames=glideSteps(parameter(PartParameter::Glide))*out.stepFrames;
        const bool open=part.filterEg==0 && !(part.modDest==1 && part.modDepth!=0) && ((filterType==0 && cutoff==127) || (filterType==1 && cutoff==0));
        part.filter=filterType>=0 && filterType<=3 && !open?filterType:-1;
        // Roll: Roll Type 2/3/4 notes per step (manual p.42), spread over the
        // step as swing actually lengthens or shortens it.
        const int rolls=parameter(PartParameter::Roll)?std::clamp(pattern.rollType,0,2)+2:1;
        const double swing=pattern.beat<2 && doc.patternPartFlag(index,PatternPartFlag::Swing,row)?std::clamp(pattern.swing,0,25)/50.*out.stepFrames:0.;
        for(int bar=0;bar<out.bars;++bar) for(int step=0;step<out.lastStep;++step) {
            const int position=bar*16+step;
            const auto s=doc.patternStep(index,row,position);
            if(!s.on) continue;
            PatternPlayback::Event event{0,row};
            if(slicePart) {
                const int chosen=sliceAt[std::size_t((bar*out.lastStep+step)%int(sliceAt.size()))];
                if(chosen<0) continue;
                const auto& slice=slices[std::size_t(chosen)];
                if(std::uint64_t(slice.start)+slice.length>part.audio->frames()) continue;
                event.region=true;event.end=slice.start+slice.length-1;
                event.start=slice.start+static_cast<std::uint32_t>(start*(event.end-slice.start));
            }
            const double time=(bar*out.lastStep+step)*out.stepFrames+(step%2?swing:0.);
            const double length=out.stepFrames+(step%2?-swing:(step+1<out.lastStep?swing:0.));
            event.pitch=keyboard?std::exp2((s.note-60)/12.):part.pitch;
            event.gate=keyboard?patternGateSteps(s.gate)*out.stepFrames:std::numeric_limits<double>::infinity();
            if(rolls>1) event.gate=std::min(event.gate,length/rolls);
            // Preview accent: reduce soft hits, keep hard hits at part level.
            event.gain=doc.patternPartFlag(index,PatternPartFlag::Accent,row) && !accentSteps[position]?1.-accentLevel*0.5:1.;
            event.retrigger=rolls>1;
            for(int k=0;k<rolls;++k) {event.frame=time+k*length/rolls;out.events.push_back(event);}
        }
    }
    std::stable_sort(out.events.begin(),out.events.end(),[](const auto& a,const auto& b){return a.frame<b.frame;});
    return out;
}
int PatternPlayback::stepAt(std::uint64_t frame,bool loop) const noexcept {
    if(cycleFrames<=0 || (!loop && frame>=std::ceil(cycleFrames))) return -1;
    const double local=loop?std::fmod(double(frame),cycleFrames):double(frame);
    const int n=std::min(bars*lastStep-1,int(local/stepFrames));
    return (n/lastStep)*16+n%lastStep;
}
void PatternRenderer::validate(const PatternPlayback& data) {
    if(data.rate<8000 || data.rate>192000 || !std::isfinite(data.cycleFrames) || data.cycleFrames<1 || !std::isfinite(data.stepFrames) || data.stepFrames<=0 ||
        data.bars<1 || data.bars>8 || data.lastStep<1 || data.lastStep>16)
        throw std::runtime_error("Durata del playback non valida.");
    double previous=-1;
    for(const auto& e:data.events) {
        if(e.part<0 || e.part>=patternPlaybackParts || !std::isfinite(e.frame) || e.frame<previous || e.frame<0 || e.frame>=data.cycleFrames || !std::isfinite(e.pitch) || e.pitch<=0 || !(e.gate>0) || !std::isfinite(e.gain))
            throw std::runtime_error("Evento del playback non valido.");
        if(e.region) {
            const auto& p=data.parts[std::size_t(e.part)];
            if(!p.audio || e.start>e.end || e.end>=p.audio->frames()) throw std::runtime_error("Slice del playback non valida.");
        }
        previous=e.frame;
    }
    for(const auto& p:data.parts) if(p.audio) {
        p.audio->validate();
        if(p.sample.start>p.sample.end || p.sample.end>=p.audio->frames() || !std::isfinite(p.gain) || !std::isfinite(p.pan) || !(p.egFrames>0) || (p.stereo && p.audio->channels!=2) ||
            (p.sample.loop && (*p.sample.loop<p.sample.start || *p.sample.loop>=p.sample.end)))
            throw std::runtime_error("Campione del playback non valido.");
        if(p.filter<-1 || p.filter>3 || !(p.cutoff>=0 && p.cutoff<=127) || !(p.damping>0 && p.damping<=2) || !(p.filterEg>=-63 && p.filterEg<=63))
            throw std::runtime_error("Filtro del playback non valido.");
        if(p.modType<0 || p.modType>4 || p.modDest<0 || p.modDest>3 || !(p.modDepth>=-63 && p.modDepth<=63) || !(p.modFrames>=1) || !std::isfinite(p.modFrames) ||
            !(p.glideFrames>=0) || !std::isfinite(p.glideFrames))
            throw std::runtime_error("Modulazione del playback non valida.");
    }
}
PatternRenderer::PatternRenderer(PatternPlayback data,bool loop):loop_(loop) {
    validate(data);
    slots_[0]=std::move(data);
    declickFrames_=std::max(1,int(std::lround(current().rate*0.002)));
}
bool PatternRenderer::finished() const noexcept {return !loop_ && double(frame_)-cycleStart()>=current().cycleFrames;}
int PatternRenderer::step() const noexcept {
    if(finished()) return -1;
    const auto& d=current();
    const int n=std::clamp(int((double(frame_)-cycleStart())/d.stepFrames),0,d.bars*d.lastStep-1);
    return (n/d.lastStep)*16+n%d.lastStep;
}
namespace {
// Same PCM region played the same way: a sounding voice can carry on.
bool sameSound(const PatternPlayback::Part& a,const PatternPlayback::Part& b) noexcept {
    return a.audio && a.audio==b.audio && a.sample.start==b.sample.start && a.sample.end==b.sample.end && a.sample.loop==b.sample.loop &&
        a.reverse==b.reverse && a.stereo==b.stereo;
}
}
void PatternRenderer::replace(PatternPlayback& next) noexcept {
    const auto& old=current();
    const double local=double(frame_)-cycleStart();
    const std::size_t previous=std::size_t(current_),incoming=1-previous;
    // Tails still fading on the generation about to be retired end here.
    for(auto* bank:{&voices_,&tails_}) for(auto& v:*bank) if(v.active && v.slot==int(incoming)) v.active=false;
    std::swap(slots_[incoming],next);
    current_=int(incoming);
    const auto& now=current();
    for(std::size_t i=0;i<voices_.size();++i) {
        auto& v=voices_[i];
        if(!v.active) continue;
        if(sameSound(slots_[previous].parts[i],now.parts[i])) v.slot=current_;
        else release(i);
    }
    // Same step position in the new timing (exact when the tempo is unchanged).
    double position=now.stepFrames==old.stepFrames?local:local/old.stepFrames*now.stepFrames;
    if(position>=now.cycleFrames) position=loop_?std::fmod(position,now.cycleFrames):now.cycleFrames;
    origin_=double(frame_)-position;cycle_=0;
    // Events up to the previous frame have been played.
    event_=0;while(event_<now.events.size() && now.events[event_].frame<=position-1.) ++event_;
}
void PatternRenderer::release(std::size_t part) noexcept {
    // A voice cut while still sounding fades out on the part's tail voice
    // instead of stopping on a non-zero sample.
    auto& v=voices_[part];
    if(v.active) {tails_[part]=v;tails_[part].fade=declickFrames_;}
    v.active=false;
}
void PatternRenderer::trigger(const PatternPlayback::Event& e) noexcept {
    const auto& d=current();
    auto& v=voices_[std::size_t(e.part)];const auto& p=d.parts[std::size_t(e.part)];
    if(!p.audio) return;
    // Shared amplifiers for Drum 6A/B and 7A/B.
    if(e.part==5 || e.part==6) release(std::size_t(e.part==5?6:5));
    if(e.part==7 || e.part==8) release(std::size_t(e.part==7?8:7));
    const bool legato=(e.part==9 || e.part==10) && !e.retrigger && v.active && v.slot==current_ && double(frame_)<=v.gate;
    const double increment=e.pitch*p.audio->rate/d.rate*(p.reverse?-1.:1.);
    // Glide (manual p.48): a legato note slides from the sounding pitch
    // over the glide time; Glide Off changes pitch at once. Rolls always
    // retrigger, which disables it as on the ESX-1.
    if(legato && p.glideFrames>0) {
        v.glide+=12.*std::log2(v.increment/increment);
        v.glideStep=v.glide/p.glideFrames;
    } else if(!legato) v.glide=v.glideStep=0;
    if(!legato) {
        release(std::size_t(e.part));
        v.start=e.region?e.start:p.sample.start;v.end=e.region?e.end:p.sample.end;
        v.looping=!e.region && p.sample.loop;v.loop=v.looping?*p.sample.loop:0;
        v.position=p.reverse?v.end:v.start;v.age=0;v.fade=-1;
        for(int c=0;c<2;++c) v.s1[c]=v.s2[c]=0;
        // Modulation restarts with the note, not with legato ones (p.48).
        v.phase=0;v.random=0x9e3779b9u*(++triggers_)^std::uint32_t(e.part+1);v.held=-2;
    }
    v.increment=increment;
    v.gate=double(frame_)+e.gate;v.gain=e.gain;v.slot=current_;v.active=true;
}
void PatternRenderer::play(Voice& v,double& l,double& r,std::size_t part) noexcept {
    const auto& p=slots_[std::size_t(v.slot)].parts[part];
    if(!p.audio || double(frame_)>=v.gate+64.) {v.active=false;return;}
    // The end marker is inclusive: fractional positions in the
    // last frame interpolate toward the loop head, not past PCM.
    if(v.position<v.start || v.position>=double(v.end)+1.) {v.active=false;return;}
    const bool loop=v.looping && !p.reverse;
    double envelope=std::min(1.,double(v.age+1)/32.);
    if(v.fade>=0) {
        if(v.fade==0) {v.active=false;return;}
        envelope*=double(v.fade--)/declickFrames_;
    }
    // Modulation and glide, evaluated per frame.
    double semitones=0,amp=1,pan=p.pan,cutoff=0;
    if(p.modDepth!=0) {
        // Depth ±63 moves pitch by ±12 semitones, cutoff by ±63, pan
        // across the field and the level by ±100% (0 to twice). The EG is
        // strongest at the note start (manual p.49): with Amp it accents
        // the attack, or softens it with negative depth. All estimates.
        const double m=p.modDepth/63.*modulation(v,p);
        switch(p.modDest) {
            case 0: semitones=m*12.;break;
            case 1: cutoff=m*63.;break;
            case 2: amp=std::max(0.,1.+m);break;
            default: pan=std::clamp(pan+m,-1.,1.);break;
        }
    }
    if(v.glide!=0) {semitones+=v.glide;v.glide=std::abs(v.glide)<=std::abs(v.glideStep)?0.:v.glide-v.glideStep;}
    const double step=semitones!=0?v.increment*std::exp2(semitones/12.):v.increment;
    const auto a=std::size_t(v.position);auto b=std::min<std::size_t>(a+1,v.end);
    if(a==v.end && loop) b=v.loop;
    const double fraction=v.position-a;
    auto value=[&](int ch) {const auto channels=std::size_t(p.audio->channels);return (p.audio->pcm[a*channels+ch]*(1.-fraction)+p.audio->pcm[b*channels+ch]*fraction)/32768.;};
    if(std::isfinite(v.gate)) envelope*=std::clamp((v.gate+64.-double(frame_))/64.,0.,1.);
    // Amp EG from the trigger (legato notes don't restart it): Gate holds
    // full level, then closes with the declick fade; EG decays
    // exponentially to -60 dB at EG Time.
    if(std::isfinite(p.egFrames)) {
        const double t=double(v.age);
        if(p.decay) {
            if(t>=p.egFrames) {v.active=false;return;}
            envelope*=std::exp(-6.907755*t/p.egFrames);
        } else {
            if(t>=p.egFrames+declickFrames_) {v.active=false;return;}
            envelope*=std::clamp((p.egFrames+declickFrames_-t)/declickFrames_,0.,1.);
        }
    }
    if(!loop) {
        const double remaining=p.reverse?(v.position-v.start+1):(v.end-v.position+1);
        envelope*=std::clamp(remaining/std::abs(step)/32.,0.,1.);
    }
    const double gain=p.gain*v.gain*envelope*amp*0.5;
    double vl=value(0),vr=p.stereo?value(1):vl;
    if(p.filter>=0) filter(v,p,vl,vr,cutoff);
    l+=vl*gain*(pan>0?1.-pan:1.);r+=vr*gain*(pan<0?1.+pan:1.);
    v.position+=step;++v.age;
    if(loop && v.position>=double(v.end)+1.) v.position=v.loop+std::fmod(v.position-v.loop,double(v.end-v.loop+1));
}
double PatternRenderer::modulation(Voice& v,const PatternPlayback::Part& p) noexcept {
    // Waveform at the voice's phase, then one frame forward. LFOs are
    // bipolar (-1..1) and start at the beginning of their cycle; the EG
    // falls linearly from 1 to 0 over one cycle and stays there.
    const auto next=[&] {v.random=v.random*1664525u+1013904223u;return double(v.random>>8)/double(1u<<23)-1.;};
    const double f=v.phase-std::floor(v.phase);
    double w;
    switch(p.modType) {
        case 0: w=2.*f-1.;break;
        case 1: w=f<0.5?1.:-1.;break;
        case 2: w=f<0.25?4.*f:f<0.75?2.-4.*f:4.*f-4.;break;
        case 3:
            if(v.held<-1 || std::floor(v.phase)!=std::floor(v.phase-1./p.modFrames)) v.held=next();
            w=v.held;break;
        default: w=std::max(0.,1.-v.phase);break;
    }
    v.phase+=1./p.modFrames;
    return w;
}
void PatternRenderer::filter(Voice& v,const PatternPlayback::Part& p,double& l,double& r,double offset) const noexcept {
    // Filter EG: from the trigger (legato notes don't restart it, manual
    // p.49) the cutoff moves by EG Int and returns over EG Time, decaying
    // exponentially to 1%. EG Int ±63 spans the whole cutoff range; EG Time
    // 127 holds the offset. Curve and range are estimates.
    double knob=p.cutoff+offset;
    if(p.filterEg!=0) knob+=p.filterEg*2.*(std::isfinite(p.egFrames)?std::exp(-4.60517*double(v.age)/p.egFrames):1.);
    const double rate=current().rate,hz=std::min(filterCutoffHz(knob),0.45*rate);
    // Trapezoidal state variable filter: stable while the cutoff moves.
    const double g=std::tan(3.14159265358979323846*hz/rate),k=p.damping;
    const double a1=1./(1.+g*(g+k)),a2=g*a1,a3=g*a2;
    auto run=[&](double x,int c) {
        const double v3=x-v.s2[c],band=a1*v.s1[c]+a2*v3,low=v.s2[c]+a2*v.s1[c]+a3*v3;
        v.s1[c]=2.*band-v.s1[c];v.s2[c]=2.*low-v.s2[c];
        switch(p.filter) {
            case 0: return low;
            case 1: return x-k*band-low;
            case 2: return k*band; // unity gain at the cutoff
            default: return x+band; // BPF+: the band added to the dry sound
        }
    };
    l=run(l,0);r=p.stereo?run(r,1):l;
}
void PatternRenderer::render(float* left,float* right,std::size_t count) noexcept {
    for(std::size_t f=0;f<count;++f) {
        double l=0,r=0;
        if(!finished()) {
            const auto& d=current();
            while(event_<d.events.size() && double(frame_)>=cycleStart()+d.events[event_].frame) trigger(d.events[event_++]);
            for(std::size_t i=0;i<voices_.size();++i) {
                if(tails_[i].active) play(tails_[i],l,r,i);
                if(voices_[i].active) play(voices_[i],l,r,i);
            }
            // A short final fade for finite playback, without truncating loops.
            const double fade=loop_?1.:std::clamp((d.cycleFrames-(double(frame_)-cycleStart()))/64.,0.,1.);
            l*=fade;r*=fade;
        }
        left[f]=float(std::clamp(l,-1.,1.));right[f]=float(std::clamp(r,-1.,1.));++frame_;
        if(loop_ && double(frame_)>=cycleStart()+current().cycleFrames) {++cycle_;event_=0;}
    }
}
}
