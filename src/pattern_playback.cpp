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
PatternPlayback PatternPlayback::prepare(const Document& doc,std::size_t index,int outputRate) {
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
    for(int row=0;row<11;++row) {
        if(patternStereoMaster(pattern,row)>=0) continue;
        const bool audible=doc.patternSoloMode(index)?doc.patternPartSoloed(index,row):!doc.patternPartFlag(index,PatternPartFlag::Mute,row);
        if(!audible) continue;
        const auto number=pattern.assignments[std::size_t(row)];
        const auto found=std::find_if(doc.samples().begin(),doc.samples().end(),[&](const auto& s){return s.number==number;});
        if(found==doc.samples().end()) continue;
        auto& part=out.parts[std::size_t(row)];part.sample=*found;
        // A single slice plays its region of the slice table as a one shot;
        // All (or a sample without slices) plays the markers as usual. A
        // slice the sample doesn't have stays silent rather than playing
        // the whole waveform in its place.
        std::optional<SampleSlice> region;
        if(found->channels==1 && found->slice && doc.patternPartSlice(index,row)>=0) {
            const auto slices=doc.sampleSlices(*found);
            const auto chosen=std::size_t(doc.patternPartSlice(index,row));
            if(chosen>=slices.size() || slices[chosen].length==0) continue;
            region=slices[chosen];
        }
        if(!cache.count(number)) cache[number]=std::make_shared<WavAudio>(WavAudio::parse(doc.wav(*found)));
        if(region) {
            if(std::uint64_t(region->start)+region->length>cache.at(number)->frames()) continue;
            part.sample.start=region->start;part.sample.end=region->start+region->length-1;part.sample.loop.reset();
        } else if(found->start>found->end || found->end>=cache.at(number)->frames()) throw std::runtime_error("Marker del campione non validi.");
        part.audio=cache.at(number);
        const auto parameter=[&](PartParameter p){return doc.patternPartParameter(index,row,p);};
        part.gain=std::clamp(parameter(PartParameter::Level),0,127)/127.*(found->level==1?1.:std::pow(10.,-12./20.));
        const int pan=std::clamp(parameter(PartParameter::Pan),0,127);
        part.pan=pan<64?(pan-64)/64.:(pan-64)/63.;
        part.pitch=row<9?drumPitch(parameter(PartParameter::Pitch)):1.;
        part.reverse=parameter(PartParameter::Reverse)!=0;
        part.stereo=found->channels==2 && (row==0 || row==2);
        const double start=std::clamp(parameter(PartParameter::StartPoint),0,127)/127.;
        part.sample.start+=static_cast<std::uint32_t>(start*(part.sample.end-part.sample.start));
        if(part.sample.loop && (*part.sample.loop<part.sample.start || *part.sample.loop>=part.sample.end)) part.sample.loop.reset();
        for(int bar=0;bar<out.bars;++bar) for(int step=0;step<out.lastStep;++step) {
            const int position=bar*16+step;
            const auto s=doc.patternStep(index,row,position);
            if(!s.on) continue;
            double time=(bar*out.lastStep+step)*out.stepFrames;
            if(pattern.beat<2 && step%2 && doc.patternPartFlag(index,PatternPartFlag::Swing,row))
                time+=std::clamp(pattern.swing,0,25)/50.*out.stepFrames;
            const double pitch=row>=9?std::exp2((s.note-60)/12.):part.pitch;
            const double gate=row>=9?patternGateSteps(s.gate)*out.stepFrames:std::numeric_limits<double>::infinity();
            // Preview accent: reduce soft hits, keep hard hits at part level.
            const double gain=doc.patternPartFlag(index,PatternPartFlag::Accent,row) && !accentSteps[position]?1.-accentLevel*0.5:1.;
            out.events.push_back({time,row,pitch,gate,gain});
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
PatternRenderer::PatternRenderer(PatternPlayback data,bool loop):data_(std::move(data)),loop_(loop) {
    declickFrames_=std::max(1,int(std::lround(data_.rate*0.002)));
    if(data_.rate<8000 || data_.rate>192000 || !std::isfinite(data_.cycleFrames) || data_.cycleFrames<1 || !std::isfinite(data_.stepFrames) || data_.stepFrames<=0)
        throw std::runtime_error("Durata del playback non valida.");
    double previous=-1;
    for(const auto& e:data_.events) {
        if(e.part<0 || e.part>=11 || !std::isfinite(e.frame) || e.frame<previous || e.frame<0 || e.frame>=data_.cycleFrames || !std::isfinite(e.pitch) || e.pitch<=0 || !(e.gate>0) || !std::isfinite(e.gain))
            throw std::runtime_error("Evento del playback non valido.");
        previous=e.frame;
    }
    for(const auto& p:data_.parts) if(p.audio) {
        p.audio->validate();
        if(p.sample.start>p.sample.end || p.sample.end>=p.audio->frames() || !std::isfinite(p.gain) || !std::isfinite(p.pan) || (p.stereo && p.audio->channels!=2) ||
            (p.sample.loop && (*p.sample.loop<p.sample.start || *p.sample.loop>=p.sample.end)))
            throw std::runtime_error("Campione del playback non valido.");
    }
}
bool PatternRenderer::finished() const noexcept {return !loop_ && double(frame_)>=data_.cycleFrames;}
void PatternRenderer::release(std::size_t part) noexcept {
    // A voice cut while still sounding fades out on the part's tail voice
    // instead of stopping on a non-zero sample.
    auto& v=voices_[part];
    if(v.active) {tails_[part]=v;tails_[part].fade=declickFrames_;}
    v.active=false;
}
void PatternRenderer::trigger(const PatternPlayback::Event& e) noexcept {
    auto& v=voices_[std::size_t(e.part)];const auto& p=data_.parts[std::size_t(e.part)];
    if(!p.audio) return;
    // Shared amplifiers for Drum 6A/B and 7A/B.
    if(e.part==5 || e.part==6) release(std::size_t(e.part==5?6:5));
    if(e.part==7 || e.part==8) release(std::size_t(e.part==7?8:7));
    const bool legato=e.part>=9 && v.active && double(frame_)<=v.gate;
    if(!legato) {release(std::size_t(e.part));v.position=p.reverse?p.sample.end:p.sample.start;v.age=0;v.fade=-1;}
    v.increment=e.pitch*p.audio->rate/data_.rate*(p.reverse?-1.:1.);
    v.gate=double(frame_)+e.gate;v.gain=e.gain;v.active=true;
}
void PatternRenderer::play(Voice& v,const PatternPlayback::Part& p,double& l,double& r) noexcept {
    if(double(frame_)>=v.gate+64.) {v.active=false;return;}
    const auto& s=p.sample;
    // The end marker is inclusive: fractional positions in the
    // last frame interpolate toward the loop head, not past PCM.
    if(v.position<s.start || v.position>=double(s.end)+1.) {v.active=false;return;}
    double envelope=std::min(1.,double(v.age+1)/32.);
    if(v.fade>=0) {
        if(v.fade==0) {v.active=false;return;}
        envelope*=double(v.fade--)/declickFrames_;
    }
    const auto a=std::size_t(v.position);auto b=std::min<std::size_t>(a+1,s.end);
    if(a==s.end && !p.reverse && s.loop) b=*s.loop;
    const double fraction=v.position-a;
    auto value=[&](int ch) {const auto channels=std::size_t(p.audio->channels);return (p.audio->pcm[a*channels+ch]*(1.-fraction)+p.audio->pcm[b*channels+ch]*fraction)/32768.;};
    if(std::isfinite(v.gate)) envelope*=std::clamp((v.gate+64.-double(frame_))/64.,0.,1.);
    if(!s.loop || p.reverse) {
        const double remaining=p.reverse?(v.position-s.start+1):(s.end-v.position+1);
        envelope*=std::clamp(remaining/std::abs(v.increment)/32.,0.,1.);
    }
    const double gain=p.gain*v.gain*envelope*0.5;
    const double vl=value(0),vr=p.stereo?value(1):vl;
    l+=vl*gain*(p.pan>0?1.-p.pan:1.);r+=vr*gain*(p.pan<0?1.+p.pan:1.);
    v.position+=v.increment;++v.age;
    if(!p.reverse && s.loop && v.position>=double(s.end)+1.) v.position=*s.loop+std::fmod(v.position-*s.loop,double(s.end-*s.loop+1));
}
void PatternRenderer::render(float* left,float* right,std::size_t count) noexcept {
    for(std::size_t f=0;f<count;++f) {
        double l=0,r=0;
        if(!finished()) {
            while(event_<data_.events.size() && double(frame_)>=cycle_*data_.cycleFrames+data_.events[event_].frame) trigger(data_.events[event_++]);
            for(std::size_t i=0;i<voices_.size();++i) {
                const auto& p=data_.parts[i];if(!p.audio) continue;
                if(tails_[i].active) play(tails_[i],p,l,r);
                if(voices_[i].active) play(voices_[i],p,l,r);
            }
            // A short final fade for finite playback, without truncating loops.
            const double fade=loop_?1.:std::clamp((data_.cycleFrames-double(frame_))/64.,0.,1.);
            l*=fade;r*=fade;
        }
        left[f]=float(std::clamp(l,-1.,1.));right[f]=float(std::clamp(r,-1.,1.));++frame_;
        if(loop_ && double(frame_)>=(cycle_+1)*data_.cycleFrames) {++cycle_;event_=0;}
    }
}
}
