#include "pattern_playback.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace esx {
namespace {
// Semitone anchors from ESX-1 manual p.47. Intermediate knob values use
// linear interpolation in semitones; the exact hardware curve is unmeasured.
double drumPitch(double raw) {
    static constexpr int anchors[]={0,6,9,12,15,18,21,24,27,30,33,36,39,41,43,45,47,49,51,53,55,57,59,61,63};
    const double value=std::clamp(raw-64,-63.,63.),x=std::abs(value);
    int n=0;while(n<24 && x>anchors[n+1]) ++n;
    const double semitones=n==24?24:n+double(x-anchors[n])/(anchors[n+1]-anchors[n]);
    return std::exp2((value<0?-semitones:semitones)/12.);
}
}
double ampEgSeconds(int raw) {
    // Decay rates in dB/s measured on an ESX-1 (Keyboard, SynSin C4/C5) at
    // these EG Times; 0 and 8 decay too fast for a slope and continue the
    // curve, matching their measured time to -20 dB (10 and 25 ms). Between
    // points the rate is interpolated on a log scale. 127 never decays.
    static constexpr std::pair<int,double> measured[]={{0,1500},{8,965},{16,624},{24,403},{32,276},{40,192},{48,139},{56,103},{64,76.3},
        {72,56.9},{80,42.2},{88,31.0},{96,22.0},{104,15.1},{112,9.3},{116,6.8},{120,4.6},{124,2.6},{126,1.7}};
    if(raw>=127) return std::numeric_limits<double>::infinity();
    raw=std::max(raw,0);
    std::size_t k=1;
    while(measured[k].first<raw) ++k;
    const auto& [a,ra]=measured[k-1];const auto& [b,rb]=measured[k];
    const double rate=std::exp(std::log(ra)+(std::log(rb)-std::log(ra))*double(raw-a)/double(b-a));
    return 60./rate;   // seconds to -60 dB
}
double gateEgSeconds(int raw) {
    if(raw>=127) return std::numeric_limits<double>::infinity();
    return 0.016*(std::max(raw,0)+1);
}
double filterEgOffset(double egInt) {
    const double x=std::clamp(egInt,-63.,63.)/63.;
    return 107.8*x*x*x;
}
double filterEgSeconds(int raw) {
    // 127: 0.14 per second (Cutoff 0 and 40 with EG Int +36 to +63). Below
    // 32 the filter falls slower than the Amp EG: rates in dB/s measured at
    // 8, 16 and 24 (0 falls within a few ms, kept at the Amp EG's rate),
    // interpolated on a log scale; from 32 the Amp EG's table.
    if(raw>=127) return 6.907755/0.14;
    if(raw>=32) return ampEgSeconds(raw);
    static constexpr double rates[]={1500,673,494,368,276};
    const int r=std::max(raw,0),k=std::min(r/8,3);
    const double rate=std::exp(std::log(rates[k])+(std::log(rates[k+1])-std::log(rates[k]))*(r-8*k)/8.);
    return 60./rate;
}
double partLevelGain(double level) {
    const double x=std::clamp(level,0.,127.)/127.;
    return x*x;
}
double accentGain(double accentLevel,bool accented) {
    // dB at these Accent levels, measured from the energy of each click;
    // linear between them.
    static constexpr double levels[]={0,32,64,96,127},strong[]={0,1.3,1.9,2.1,2.2},weak[]={0,-1.95,-3.1,-5.05,-8.6};
    const double a=std::clamp(accentLevel,0.,127.);
    std::size_t k=1;
    while(k<4 && levels[k]<a) ++k;
    const double t=(a-levels[k-1])/(levels[k]-levels[k-1]);
    const auto& table=accented?strong:weak;
    return std::pow(10.,(table[k-1]+(table[k]-table[k-1])*t)/20.);
}
void panGains(double pan,double& left,double& right) {
    // The angle moves as d x (1.3 - 0.3 |d|) of the way from the centre to
    // a side (fitted on Pan 8 to 120; 0.5 dB rms).
    const double d=std::clamp(pan,-1.,1.),angle=(0.5+0.5*d*(1.3-0.3*std::abs(d)))*1.5707963267948966;
    left=std::cos(angle);right=std::sin(angle);
    if(d<=-1) right=0;
    if(d>=1) left=0;
}
void valveForceCurve(double gain,double& l,double& r) noexcept {
    if(!(gain>0)) return;
    gain=std::min(gain,1.);
    // Drive 1..6 into a biased tanh (the bias adds even harmonics), scaled
    // so small sounds gain up to 2x; mixed in over the first 0.25 so the
    // knob starts smoothly from the untouched sound.
    constexpr double bias=0.25;
    const double drive=1.+5.*gain,makeup=1.+gain,wet=std::min(1.,gain*4.);
    const double offset=std::tanh(bias),slope=1.-offset*offset;
    for(double* x:{&l,&r}) {
        const double y=(std::tanh(drive**x+bias)-offset)/(drive*slope)*makeup;
        *x+=(y-*x)*wet;
    }
}
FilterCoefficients filterCoefficients(double cutoff,double resonance) {
    // Fitted on the ESX-1's response to a Saw, harmonic by harmonic, at 50
    // cutoff, resonance and type settings (0.6 dB rms): f grows with the
    // square of Cutoff up to 1.02 (7.5 kHz, reached at about 115); Resonance
    // narrows the filter, raises its frequency up to 1.77 times and lowers
    // the input by up to 11 dB.
    const double c=std::clamp(cutoff,0.,127.),r=std::clamp(resonance,0.,127.)/127.;
    const double f0=std::min(7.667e-5*c*c,1.0177);
    return {f0*(1.+0.7736*r),std::max((1.8212-0.7978*f0)*std::pow(1.-r,2.0982),0.012),1.-0.7803*r};
}
double modulationHz(int speed) {return 0.1*std::pow(300.,std::clamp(speed,0,127)/127.);}
double modulationSyncNotes(int speed) {
    static constexpr double notes[]={8,6,4,3,2,1.5,1,0.75,0.5,0.375,1./3,0.25,0.1875,1./6,0.125,1./12,0.0625,1./24,1./32,1./64};
    return notes[std::clamp(speed,0,127)*20/128];
}
double glideSteps(int glide) {return std::clamp(glide,0,127)/127.*4.;}
namespace {
using Raw=std::array<int,partParameterCount>;
// Parameters a Smooth motion sequence changes continuously; the others
// (switches, start point, glide) take effect when a note starts (p.69).
bool smoothParameter(PartParameter p) {
    using P=PartParameter;
    return p==P::Pitch || p==P::Cutoff || p==P::Resonance || p==P::EgIntensity || p==P::Level || p==P::Pan || p==P::EgTime || p==P::ModSpeed || p==P::ModDepth;
}
// A recorded value (0..127 control scale) as the stored parameter value.
int motionRaw(PartParameter p,int value) {
    using P=PartParameter;
    switch(p) {
        case P::AmpEg: case P::Roll: case P::Reverse: case P::BpmSync: case P::FxSend: return value>=64;
        case P::FilterType: return value/32;
        case P::ModType: return value>=64?4:value/16;
        case P::ModDest: return value/32;
        case P::FxSelect: return value*3/128;
        default: return value;
    }
}
// Values of the playing steps, as stored values; a step without a value
// keeps the last recorded one, wrapping around the pattern. None when no
// playing step has a value.
std::optional<std::array<int,patternStepCount>> motionValues(PartParameter p,const std::array<int,patternStepCount>& recorded,int bars,int lastStep) {
    std::array<int,patternStepCount> result{};result.fill(-1);
    const int count=bars*lastStep;
    const auto at=[&](int n){return (n/lastStep)*16+n%lastStep;};
    int last=-1;
    for(int n=0;n<count;++n) if(recorded[std::size_t(at(n))]>=0) last=n;
    if(last<0) return std::nullopt;
    int value=recorded[std::size_t(at(last))];
    for(int n=0;n<count;++n) {
        if(recorded[std::size_t(at(n))]>=0) value=recorded[std::size_t(at(n))];
        result[std::size_t(at(n))]=motionRaw(p,value);
    }
    return result;
}
// The part as the stored values describe it; shell holds audio, sample
// region, stereo, level scale and note length.
PatternPlayback::Part makePart(const PatternPlayback::Part& shell,const Raw& raw,bool keyboard,bool smoothFilter,bool lr,int rate,double stepFrames) {
    using P=PartParameter;
    const auto value=[&](P p){return raw[std::size_t(p)];};
    auto part=shell;
    part.gain=partLevelGain(value(P::Level))*part.levelScale;
    const int pan=std::clamp(value(P::Pan),0,127);
    part.pan=pan<64?(pan-64)/64.:(pan-64)/63.;
    part.pitch=keyboard?1.:drumPitch(value(P::Pitch));
    part.reverse=value(P::Reverse)>0;
    const double start=std::clamp(value(P::StartPoint),0,127)/127.;
    part.sample.start+=static_cast<std::uint32_t>(start*(part.sample.end-part.sample.start));
    if(part.sample.loop && (*part.sample.loop<part.sample.start || *part.sample.loop>=part.sample.end)) part.sample.loop.reset();
    // TABLE6/7 Amp EG 0 = Gate, 1 = EG (decay over EG Time). On Gate a
    // Keyboard note lasts its gate; other parts stop after EG Time.
    part.decay=value(P::AmpEg)>0;
    part.egFrames=ampEgSeconds(value(P::EgTime))*rate;
    part.holdFrames=keyboard?std::numeric_limits<double>::infinity():gateEgSeconds(value(P::EgTime))*rate;
    const int filterType=value(P::FilterType),cutoff=std::clamp(value(P::Cutoff),0,127);
    part.filterEg=std::clamp(value(P::EgIntensity),1,127)-64;
    part.filterEgFrames=filterEgSeconds(value(P::EgTime))*rate;
    part.cutoff=cutoff;part.resonance=std::clamp(value(P::Resonance),0,127);
    // Modulation; Mod Type 5..7 and Mod Dest 4..7 aren't defined.
    part.modType=value(P::ModType);part.modDest=value(P::ModDest);
    part.modEnabled=part.modType>=0 && part.modType<=4 && part.modDest>=0 && part.modDest<=3;
    if(!part.modEnabled) part.modType=part.modDest=0;
    part.modDepth=part.modEnabled?std::clamp(value(P::ModDepth),1,127)-64:0;
    part.bpmSync=value(P::BpmSync)>0;
    const int speed=value(P::ModSpeed);
    part.modFrames=part.bpmSync?modulationSyncNotes(speed)*part.wholeFrames:rate/modulationHz(speed);
    part.glideFrames=keyboard?glideSteps(value(P::Glide))*stepFrames:0.;
    // Filter: a fully open LPF (127, flat within 1 dB) or HPF (0) without
    // resonance, EG, cutoff modulation or a Smooth filter motion leaves
    // the sound unchanged and is skipped.
    const bool open=!smoothFilter && part.resonance==0 && part.filterEg==0 && !(part.modDest==1 && part.modDepth!=0) &&
                    ((filterType==0 && cutoff==127) || (filterType==1 && cutoff==0));
    part.filter=filterType>=0 && filterType<=3 && !open?filterType:-1;
    part.fxSend=lr && value(P::FxSend)>0?std::clamp(value(P::FxSelect),0,2):-1;
    part.individual=!lr;
    return part;
}
}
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
    const int accentLevel=std::clamp(doc.patternPartParameter(index,15,PartParameter::Level),0,127);
    for(int row=0;row<patternPlaybackParts;++row) {
        if(patternStereoMaster(pattern,row)>=0) continue;
        const bool keyboard=row==9 || row==10,slicePart=row==13,stretchPart=row==11 || row==12;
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
        if(patternPartHasSlice(row) && found->channels==1 && found->slice && doc.patternPartSlice(index,row)>=0) {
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
        // The sample's tuning sets its reading rate (measured on the ESX-1);
        // imported samples play at their own rate.
        part.tuning=found->playbackRate()/found->rate;
        part.stereo=found->channels==2 && (row==0 || row==2 || row==11);
        // Stretch Step (stored as steps - 1) sixteenths at the pattern tempo
        // cover the sample from its start to its end marker.
        if(stretchPart) part.stretch=double(part.sample.end-part.sample.start+1)/((found->stretch+1)*outputRate*15./pattern.tempo);
        // Manual p.41: the loop point is ignored for drum parts (one shot);
        // slices play one shot too.
        if(!keyboard) part.sample.loop.reset();
        part.levelScale=found->level==1?1.:std::pow(10.,-12./20.);
        part.wholeFrames=4*outputRate*60./pattern.tempo;
        // The knob values, then the motion sequence (manual p.68-69): with
        // Smooth, continuous parameters follow a curve even while a note
        // sounds; with TrigHold, and for switches, start point and glide
        // in any mode, each note takes the value of its step.
        Raw knobs{};
        for(int i=0;i<partParameterCount;++i) knobs[std::size_t(i)]=patternPartHasParameter(row,PartParameter(i))?doc.patternPartParameter(index,row,PartParameter(i)):-1;
        const int status=knobs[std::size_t(PartParameter::MotionStatus)];
        std::vector<std::pair<PartParameter,std::array<int,patternStepCount>>> held;
        bool smoothFilter=false;
        if(status==1 || status==2) for(const auto& motion:doc.patternMotions(index)) {
            const auto parameter=patternMotionParameter(motion.operation);
            if(patternMotionRow(motion.operation)!=row || !parameter) continue;
            const auto values=motionValues(*parameter,motion.values,out.bars,out.lastStep);
            if(!values) continue;
            if(status==1 && smoothParameter(*parameter)) {
                PatternPlayback::Curve curve{row,*parameter,{}};
                for(int i=0;i<patternStepCount;++i) curve.values[std::size_t(i)]=float(std::clamp((*values)[std::size_t(i)],0,127));
                out.curves.push_back(curve);
                smoothFilter|=*parameter==PartParameter::Cutoff || *parameter==PartParameter::EgIntensity || *parameter==PartParameter::Resonance;
            } else held.push_back({*parameter,*values});
        }
        const auto shell=part;
        const bool lr=doc.patternPartFlag(index,PatternPartFlag::OutputLR,row);
        part=makePart(shell,knobs,keyboard,smoothFilter,lr,outputRate,out.stepFrames);
        std::map<Raw,int> variants;
        const int accentStatus=doc.patternPartParameter(index,15,PartParameter::MotionStatus);
        std::optional<std::array<int,patternStepCount>> accentMotion;
        if(accentStatus!=0) for(const auto& motion:doc.patternMotions(index))
            if(motion.operation==0x1e0) {accentMotion=motionValues(PartParameter::Level,motion.values,out.bars,out.lastStep);break;}
        const double swing=pattern.beat<2 && doc.patternPartFlag(index,PatternPartFlag::Swing,row)?std::clamp(pattern.swing,0,25)/50.*out.stepFrames:0.;
        for(int bar=0;bar<out.bars;++bar) for(int step=0;step<out.lastStep;++step) {
            const int position=bar*16+step;
            const auto s=doc.patternStep(index,row,position);
            if(!s.on) continue;
            Raw raw=knobs;
            for(const auto& [parameter,values]:held) raw[std::size_t(parameter)]=values[std::size_t(position)];
            PatternPlayback::Event event{0,row};
            if(raw!=knobs) {
                auto found=variants.find(raw);
                if(found==variants.end()) {
                    found=variants.emplace(raw,int(out.sounds.size())).first;
                    out.sounds.push_back(makePart(shell,raw,keyboard,smoothFilter,lr,outputRate,out.stepFrames));
                }
                event.sound=found->second;
            }
            if(slicePart) {
                const int chosen=sliceAt[std::size_t((bar*out.lastStep+step)%int(sliceAt.size()))];
                if(chosen<0) continue;
                const auto& slice=slices[std::size_t(chosen)];
                if(std::uint64_t(slice.start)+slice.length>part.audio->frames()) continue;
                const double start=std::clamp(raw[std::size_t(PartParameter::StartPoint)],0,127)/127.;
                event.region=true;event.end=slice.start+slice.length-1;
                event.start=slice.start+static_cast<std::uint32_t>(start*(event.end-slice.start));
            }
            // Roll: Roll Type 2/3/4 notes per step (manual p.42), spread over
            // the step as swing actually lengthens or shortens it.
            const int rolls=raw[std::size_t(PartParameter::Roll)]>0?std::clamp(pattern.rollType,0,2)+2:1;
            const double time=(bar*out.lastStep+step)*out.stepFrames+(step%2?swing:0.);
            const double length=out.stepFrames+(step%2?-swing:(step+1<out.lastStep?swing:0.));
            event.pitch=keyboard?std::exp2((s.note-60)/12.):1.;
            event.gate=keyboard?patternGateSteps(s.gate)*out.stepFrames:std::numeric_limits<double>::infinity();
            if(rolls>1) event.gate=std::min(event.gate,length/rolls);
            // Accent (measured): with Accent on, an Accent step is a little
            // louder and the other steps softer than with Accent off. The
            // Accent motion sequence (always TrigHold) sets the level per step.
            const int level=accentMotion?std::clamp((*accentMotion)[std::size_t(position)],0,127):accentLevel;
            event.gain=doc.patternPartFlag(index,PatternPartFlag::Accent,row)?accentGain(level,accentSteps[position]):1.;
            event.retrigger=rolls>1;
            for(int k=0;k<rolls;++k) {event.frame=time+k*length/rolls;out.events.push_back(event);}
        }
    }
    std::stable_sort(out.events.begin(),out.events.end(),[](const auto& a,const auto& b){return a.frame<b.frame;});
    // Effects: settings, motion of Edit 1/2 (operation 0x1e4 + 4 * fx + edit)
    // and which ones receive sound, directly or through the chain.
    out.wholeFrames=4*outputRate*60./pattern.tempo;
    out.chain=std::clamp(doc.patternParameter(index,PatternParameter::FxChain),0,3);
    const auto motions=doc.patternMotions(index);
    for(int fx=0;fx<3;++fx) {
        auto& effect=out.effects[std::size_t(fx)];
        effect.type=doc.patternEffectParameter(index,fx,EffectParameter::Type);
        effect.edit1=std::clamp(doc.patternEffectParameter(index,fx,EffectParameter::Edit1),0,127);
        effect.edit2=std::clamp(doc.patternEffectParameter(index,fx,EffectParameter::Edit2),0,127);
        if(doc.patternEffectParameter(index,fx,EffectParameter::Motion)) for(const auto& motion:motions)
            for(int edit=0;edit<2;++edit) if(motion.operation==0x1e4+4*fx+1+edit)
                if(const auto values=motionValues(PartParameter::Level,motion.values,out.bars,out.lastStep)) {
                    effect.motion[std::size_t(edit)]=true;
                    for(int i=0;i<patternStepCount;++i) effect.curves[std::size_t(edit)][std::size_t(i)]=float(std::clamp((*values)[std::size_t(i)],0,127));
                }
        const auto sends=[&](const PatternPlayback::Part& p){return p.audio && p.fxSend==fx;};
        effect.active=std::any_of(out.parts.begin(),out.parts.end(),sends) || std::any_of(out.sounds.begin(),out.sounds.end(),sends) ||
            (fx>0 && out.effects[std::size_t(fx-1)].active && (out.chain==3 || out.chain==fx));
        if(effect.type<0 || effect.type>15) effect.active=false;
    }
    return out;
}
int PatternPlayback::stepAt(std::uint64_t frame,bool loop) const noexcept {
    if(cycleFrames<=0 || (!loop && frame>=std::ceil(cycleFrames))) return -1;
    const double local=loop?std::fmod(double(frame),cycleFrames):double(frame);
    const int n=std::min(bars*lastStep-1,int(local/stepFrames));
    return (n/lastStep)*16+n%lastStep;
}
namespace {
// The part a voice or event plays: a TrigHold variant or the part itself.
const PatternPlayback::Part& soundOf(const PatternPlayback& d,std::size_t part,int sound) noexcept {
    return sound>=0 && std::size_t(sound)<d.sounds.size()?d.sounds[std::size_t(sound)]:d.parts[part];
}
}
void PatternRenderer::validate(const PatternPlayback& data) {
    if(data.rate<8000 || data.rate>192000 || !std::isfinite(data.cycleFrames) || data.cycleFrames<1 || !std::isfinite(data.stepFrames) || data.stepFrames<=0 ||
        data.bars<1 || data.bars>8 || data.lastStep<1 || data.lastStep>16)
        throw std::runtime_error("Durata del playback non valida.");
    double previous=-1;
    for(const auto& e:data.events) {
        if(e.part<0 || e.part>=patternPlaybackParts || !std::isfinite(e.frame) || e.frame<previous || e.frame<0 || e.frame>=data.cycleFrames || !std::isfinite(e.pitch) || e.pitch<=0 || !(e.gate>0) || !std::isfinite(e.gain))
            throw std::runtime_error("Evento del playback non valido.");
        if(e.sound<-1 || (e.sound>=0 && (std::size_t(e.sound)>=data.sounds.size() || !data.sounds[std::size_t(e.sound)].audio)))
            throw std::runtime_error("Evento del playback non valido.");
        if(e.region) {
            const auto& p=soundOf(data,std::size_t(e.part),e.sound);
            if(!p.audio || e.start>e.end || e.end>=p.audio->frames()) throw std::runtime_error("Slice del playback non valida.");
        }
        previous=e.frame;
    }
    const auto check=[](const PatternPlayback::Part& p) {
        if(!p.audio) return;
        p.audio->validate();
        if(p.sample.start>p.sample.end || p.sample.end>=p.audio->frames() || !std::isfinite(p.gain) || !std::isfinite(p.pan) || !(p.egFrames>0) || !(p.holdFrames>0) || (p.stereo && p.audio->channels!=2) ||
            (p.sample.loop && (*p.sample.loop<p.sample.start || *p.sample.loop>=p.sample.end)))
            throw std::runtime_error("Campione del playback non valido.");
        if(p.filter<-1 || p.filter>3 || !(p.cutoff>=0 && p.cutoff<=127) || !(p.resonance>=0 && p.resonance<=127) || !(p.filterEg>=-63 && p.filterEg<=63) || !(p.filterEgFrames>0))
            throw std::runtime_error("Filtro del playback non valido.");
        if(p.modType<0 || p.modType>4 || p.modDest<0 || p.modDest>3 || !(p.modDepth>=-63 && p.modDepth<=63) || !(p.modFrames>=1) || !std::isfinite(p.modFrames) ||
            !(p.glideFrames>=0) || !std::isfinite(p.glideFrames))
            throw std::runtime_error("Modulazione del playback non valida.");
        if(!(p.levelScale>=0) || !std::isfinite(p.levelScale) || !(p.wholeFrames>0) || !std::isfinite(p.wholeFrames) || p.fxSend<-1 || p.fxSend>2 || !(p.stretch>=0) || !std::isfinite(p.stretch) || !(p.tuning>0) || !std::isfinite(p.tuning))
            throw std::runtime_error("Campione del playback non valido.");
    };
    for(const auto& p:data.parts) check(p);
    for(const auto& p:data.sounds) check(p);
    for(const auto& c:data.curves)
        if(c.part<0 || c.part>=patternPlaybackParts || !smoothParameter(c.parameter) || std::any_of(c.values.begin(),c.values.end(),[](float v){return !(v>=0 && v<=127);}))
            throw std::runtime_error("Motion sequence del playback non valida.");
    if(data.chain<0 || data.chain>3 || !(data.wholeFrames>0) || !std::isfinite(data.wholeFrames)) throw std::runtime_error("Effetti del playback non validi.");
    if(!(data.tubeGain>=0 && data.tubeGain<=1)) throw std::runtime_error("Tube gain del playback non valido.");
    const auto inRange=[](double v){return v>=0 && v<=127;};
    for(const auto& e:data.effects)
        if(e.active && (e.type<0 || e.type>15 || !inRange(e.edit1) || !inRange(e.edit2) ||
            std::any_of(e.curves.begin(),e.curves.end(),[&](const auto& c){return std::any_of(c.begin(),c.end(),[&](float v){return !inRange(v);});})))
            throw std::runtime_error("Effetti del playback non validi.");
}
PatternRenderer::PatternRenderer(PatternPlayback data,bool loop):loop_(loop) {
    validate(data);
    slots_[0]=std::move(data);
    declickFrames_=std::max(1,int(std::lround(current().rate*0.002)));
    grainFrames_=std::round(current().rate*0.04);
    for(auto& e:effects_) e.prepare(current().rate);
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
        if(sameSound(soundOf(slots_[previous],i,v.sound),soundOf(now,i,v.sound))) v.slot=current_;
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
    auto& v=voices_[std::size_t(e.part)];const auto& p=soundOf(d,std::size_t(e.part),e.sound);
    if(!p.audio) return;
    // Shared amplifiers for Drum 6A/B and 7A/B.
    if(e.part==5 || e.part==6) release(std::size_t(e.part==5?6:5));
    if(e.part==7 || e.part==8) release(std::size_t(e.part==7?8:7));
    const bool legato=(e.part==9 || e.part==10) && !e.retrigger && v.active && v.slot==current_ && double(frame_)<=v.gate;
    const double increment=e.pitch*p.audio->rate*p.tuning/d.rate*(p.reverse?-1.:1.);
    // Glide (manual p.48): a legato note slides from the sounding pitch
    // over the glide time; Glide Off changes pitch at once. Rolls always
    // retrigger, which disables it as on the ESX-1.
    if(legato && p.glideFrames>0 && (v.increment<0)==(increment<0)) {
        v.glide+=12.*std::log2(v.increment/increment);
        v.glideStep=v.glide/p.glideFrames;
    } else if(!legato) v.glide=v.glideStep=0;
    if(!legato) {
        release(std::size_t(e.part));
        v.start=e.region?e.start:p.sample.start;v.end=e.region?e.end:p.sample.end;
        v.looping=!e.region && p.sample.loop;v.loop=v.looping?*p.sample.loop:0;
        v.position=p.reverse?v.end:v.start;v.age=0;v.fade=-1;
        v.anchor=v.grains[0]=v.grains[1]=v.position;v.grain=0.5;
        for(int c=0;c<2;++c) v.s1[c]=v.s2[c]=0;
        // Modulation restarts with the note, not with legato ones (p.48).
        v.phase=0;v.random=0x9e3779b9u*(++triggers_)^std::uint32_t(e.part+1);v.held=-2;
    }
    v.increment=increment;
    v.gate=double(frame_)+e.gate;v.gain=e.gain;v.slot=current_;v.sound=e.sound;v.active=true;
}
namespace {
// A motion curve at a position in the pattern: each step moves linearly
// toward the next step's value, the last one toward the first.
double curveAt(const std::array<float,patternStepCount>& values,const PatternPlayback& data,double local) noexcept {
    const int count=data.bars*data.lastStep;
    const double at=std::clamp(std::fmod(std::max(0.,local),data.cycleFrames)/data.stepFrames,0.,double(count));
    const int n=std::min(count-1,int(at));
    const auto index=[&](int k){k%=count;return std::size_t((k/data.lastStep)*16+k%data.lastStep);};
    return values[index(n)]+(values[index(n+1)]-values[index(n)])*(at-n);
}
}
PatternRenderer::Live PatternRenderer::live(const PatternPlayback& data,const PatternPlayback::Part& p,std::size_t part,double local) const noexcept {
    Live live{p.gain,p.pan,p.pitch,p.cutoff,p.resonance,p.filterEg,p.filterEgFrames,p.egFrames,p.modDepth,p.modFrames,p.holdFrames};
    using P=PartParameter;
    for(const auto& c:data.curves) {
        if(std::size_t(c.part)!=part) continue;
        const double value=curveAt(c.values,data,local);
        switch(c.parameter) {
            case P::Level: live.gain=partLevelGain(value)*p.levelScale;break;
            case P::Pan: live.pan=value<64?(value-64)/64.:(value-64)/63.;break;
            case P::Pitch: if(part!=9 && part!=10) live.pitch=drumPitch(value);break;
            case P::Cutoff: live.cutoff=value;break;
            case P::Resonance: live.resonance=value;break;
            case P::EgIntensity: live.filterEg=std::max(1.,value)-64.;break;
            case P::EgTime:
                live.egFrames=ampEgSeconds(int(std::lround(value)))*data.rate;
                live.filterEgFrames=filterEgSeconds(int(std::lround(value)))*data.rate;
                if(part!=9 && part!=10) live.holdFrames=gateEgSeconds(int(std::lround(value)))*data.rate;
                break;
            case P::ModSpeed: {
                const int speed=int(std::lround(value));
                live.modFrames=p.bpmSync?modulationSyncNotes(speed)*p.wholeFrames:data.rate/modulationHz(speed);
                break;
            }
            case P::ModDepth: if(p.modEnabled) live.modDepth=std::max(1.,value)-64.;break;
            default: break;
        }
    }
    return live;
}
void PatternRenderer::play(Voice& v,double (&bus)[5][2],std::size_t part,double local) noexcept {
    const auto& data=slots_[std::size_t(v.slot)];
    const auto& p=soundOf(data,part,v.sound);
    // The gate ends a note only on Amp EG Gate: on EG the ESX-1 lets it
    // decay past its gate (with EG Time 127 it never stops).
    const double gateEnd=p.decay?std::numeric_limits<double>::infinity():v.gate;
    if(!p.audio || double(frame_)>=gateEnd+64.) {v.active=false;return;}
    // The end marker is inclusive: fractional positions in the
    // last frame interpolate toward the loop head, not past PCM.
    const double head=p.stretch>0?v.anchor:v.position;
    if(head<v.start || head>=double(v.end)+1.) {v.active=false;return;}
    const bool loop=v.looping && !p.reverse;
    double envelope=std::min(1.,double(v.age+1)/32.);
    if(v.fade>=0) {
        if(v.fade==0) {v.active=false;return;}
        envelope*=double(v.fade--)/declickFrames_;
    }
    // Smooth motion, modulation and glide, evaluated per frame.
    const Live L=live(data,p,part,local);
    double semitones=0,amp=1,pan=L.pan,cutoff=0;
    if(L.modDepth!=0) {
        // Depth ±63 moves pitch by ±12 semitones, cutoff by ±63, pan
        // across the field and the level by ±100% (0 to twice). The EG is
        // strongest at the note start (manual p.49): with Amp it accents
        // the attack, or softens it with negative depth. All estimates.
        const double m=L.modDepth/63.*modulation(v,p,L.modFrames);
        switch(p.modDest) {
            case 0: semitones=m*12.;break;
            case 1: cutoff=m*63.;break;
            case 2: amp=std::max(0.,1.+m);break;
            default: pan=std::clamp(pan+m,-1.,1.);break;
        }
    }
    if(v.glide!=0) {semitones+=v.glide;v.glide=std::abs(v.glide)<=std::abs(v.glideStep)?0.:v.glide-v.glideStep;}
    const double step=(semitones!=0?v.increment*std::exp2(semitones/12.):v.increment)*L.pitch;
    const auto a=std::size_t(v.position);auto b=std::min<std::size_t>(a+1,v.end);
    if(a==v.end && loop) b=v.loop;
    const double fraction=v.position-a;
    auto value=[&](int ch) {const auto channels=std::size_t(p.audio->channels);return (p.audio->pcm[a*channels+ch]*(1.-fraction)+p.audio->pcm[b*channels+ch]*fraction)/32768.;};
    if(std::isfinite(gateEnd)) envelope*=std::clamp((gateEnd+64.-double(frame_))/64.,0.,1.);
    // Amp EG from the trigger (legato notes don't restart it): Gate holds
    // full level, then closes with the declick fade after the hold time
    // (parts without a gate); EG decays exponentially to -60 dB at EG Time
    // on Keyboards and linearly on the other parts.
    const double t=double(v.age);
    if(p.decay && (part==9 || part==10)) {
        if(std::isfinite(L.egFrames)) {
            if(t>=L.egFrames) {v.active=false;return;}
            envelope*=std::exp(-6.907755*t/L.egFrames);
        }
    } else if(p.decay) {
        // Parts without a gate on EG (measured on Drums at EG Time 48 and
        // 80): full level for a quarter of the Gate time, then a straight
        // fall of the amplitude to zero at the Gate time.
        if(std::isfinite(L.holdFrames)) {
            if(t>=L.holdFrames) {v.active=false;return;}
            envelope*=std::min(1.,(1.-t/L.holdFrames)*4./3.);
        }
    } else if(std::isfinite(L.holdFrames)) {
        if(t>=L.holdFrames+declickFrames_) {v.active=false;return;}
        envelope*=std::clamp((L.holdFrames+declickFrames_-t)/declickFrames_,0.,1.);
    }
    if(!loop) {
        const double remaining=p.reverse?(head-v.start+1):(v.end-head+1);
        envelope*=std::clamp(remaining/(p.stretch>0?p.stretch:std::abs(step))/32.,0.,1.);
    }
    const double gain=L.gain*v.gain*envelope*amp*0.5;
    double vl,vr;
    if(p.stretch>0) stretch(v,p,step,vl,vr);
    else {vl=value(0);vr=p.stereo?value(1):vl;}
    if(p.filter>=0) filter(v,p,L,vl,vr,cutoff);
    auto& out=bus[p.individual?4:std::size_t(p.fxSend+1)];
    double panLeft,panRight;
    panGains(pan,panLeft,panRight);
    out[0]+=vl*gain*panLeft;out[1]+=vr*gain*panRight;
    if(p.stretch<=0) v.position+=step;
    ++v.age;
    if(loop && v.position>=double(v.end)+1.) v.position=v.loop+std::fmod(v.position-v.loop,double(v.end-v.loop+1));
}
namespace {
// A frame of the voice's sample, linearly interpolated; silent outside its
// markers.
double frameAt(const PatternPlayback::Part& p,std::uint32_t start,std::uint32_t end,double position,int ch) noexcept {
    if(!(position>=start && position<=double(end))) return 0.;
    const auto channels=std::size_t(p.audio->channels);
    const auto a=std::size_t(position);const auto b=std::min<std::size_t>(a+1,end);
    const double fraction=position-double(a);
    return (p.audio->pcm[a*channels+std::size_t(ch)]*(1.-fraction)+p.audio->pcm[b*channels+std::size_t(ch)]*fraction)/32768.;
}
}
double PatternRenderer::align(const Voice& v,const PatternPlayback::Part& p,double nominal,double other,double step) noexcept {
    // WSOLA: within 10 ms of the nominal start, the grain starts where the
    // half grain it fades in over matches best (normalised correlation,
    // every 4th frame) what the other grain plays while fading out, so the
    // two don't cancel or beat. A coarse search, then a fine one; on equal
    // matches the nearest start wins, so equal speeds keep the nominal one.
    const auto mono=[&](double at){return p.stereo?frameAt(p,v.start,v.end,at,0)+frameAt(p,v.start,v.end,at,1):frameAt(p,v.start,v.end,at,0);};
    const int points=std::clamp(int(grainFrames_/8.),1,int(reference_.size()));
    const double stride=4.*step;
    double energy=0;
    for(int n=0;n<points;++n) {reference_[std::size_t(n)]=mono(other+n*stride);energy+=reference_[std::size_t(n)]*reference_[std::size_t(n)];}
    if(energy<1e-12) return nominal;
    const auto score=[&](double at) {
        double dot=0,power=0;
        for(int n=0;n<points;++n) {const double x=mono(at+n*stride);dot+=reference_[std::size_t(n)]*x;power+=x*x;}
        return power>0?dot/std::sqrt(power):0.;
    };
    double best=nominal,bestScore=score(nominal);
    const double margin=1e-9*std::sqrt(energy);
    const auto consider=[&](double at) {
        if(at<v.start || at>double(v.end)) return;
        const double s=score(at);
        if(s>bestScore+margin) {bestScore=s;best=at;}
    };
    const int reach=std::max(1,int(0.01*p.audio->rate)),coarse=std::max(1,int(p.audio->rate/6000));
    for(int d=coarse;d<=reach;d+=coarse) {consider(nominal+d);consider(nominal-d);}
    const double centre=best;
    for(int d=1;d<coarse;++d) {consider(centre+d);consider(centre-d);}
    return best;
}
void PatternRenderer::stretch(Voice& v,const PatternPlayback::Part& p,double step,double& l,double& r) noexcept {
    // Time stretching by overlap-add (estimate; Korg doesn't document its
    // method): two grains of 40 ms with Hann windows half a grain apart,
    // which add up to a constant level. Each grain reads at the pitch speed
    // (step); the anchor moves at the stretch speed. A grain whose window
    // ends starts again near where its centre lands on the anchor, aligned
    // by align(): at equal speeds both read the same frames and the sample
    // plays unchanged. At the trigger the first grain plays the attack at
    // full level while the second one starts.
    const double move=p.stretch*(p.reverse?-1.:1.);
    const auto restart=[&](int k) {
        const double nominal=std::clamp(v.anchor+grainFrames_*0.5*(move-step),double(v.start),double(v.end));
        v.grains[k]=align(v,p,nominal,v.grains[1-k],step);
    };
    if(v.age==0) restart(1);
    const double s=std::sin(3.14159265358979323846*v.grain),w[2]={s*s,1.-s*s};
    l=r=0;
    for(int k=0;k<2;++k) {
        const double x=frameAt(p,v.start,v.end,v.grains[k],0);
        l+=w[k]*x;r+=w[k]*(p.stereo?frameAt(p,v.start,v.end,v.grains[k],1):x);
        v.grains[k]+=step;
    }
    v.anchor+=move;
    const double before=v.grain;
    v.grain+=1./grainFrames_;
    if(before<0.5 && v.grain>=0.5) restart(1);
    if(v.grain>=1.) {v.grain-=1.;restart(0);}
}
double PatternRenderer::modulation(Voice& v,const PatternPlayback::Part& p,double cycle) noexcept {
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
            if(v.held<-1 || std::floor(v.phase)!=std::floor(v.phase-1./cycle)) v.held=next();
            w=v.held;break;
        default: w=std::max(0.,1.-v.phase);break;
    }
    v.phase+=1./cycle;
    return w;
}
void PatternRenderer::filter(Voice& v,const PatternPlayback::Part& p,const Live& L,double& l,double& r,double offset) const noexcept {
    // Filter EG (filterEgOffset()): from the trigger (legato notes don't
    // restart it, manual p.49) the cutoff moves by the EG Int offset, which
    // holds for 6 ms, then falls exponentially to 1/1000 over
    // filterEgSeconds(EG Time).
    double knob=L.cutoff+offset;
    if(L.filterEg!=0) knob+=filterEgOffset(L.filterEg)*std::exp(-6.907755*std::max(0.,double(v.age)-0.006*current().rate)/L.filterEgFrames);
    // Chamberlin state variable filter, as on the ESX-1 (at 44.1 kHz); at
    // other rates f is moved to the same frequency. s1 = band, s2 = low.
    const auto k=filterCoefficients(knob,L.resonance);
    const double rate=current().rate,pi=3.14159265358979323846;
    double f=k.f,q=k.q;
    if(rate!=44100) {
        // A frequency the rate can't reach (above 0.45 x rate) is played at
        // that limit without its resonant peak, which would fall in the
        // audible band instead of above it.
        const double hz=44100./pi*std::asin(std::min(f,1.99)/2.),top=0.45*rate;
        if(hz>top) q=std::max(q,1.);
        f=2.*std::sin(pi*std::min(hz,top)/rate);
    }
    // Stable at any rate: the frequency gives way, not the damping.
    f=std::min(f,0.95*(std::sqrt(q*q+4.)-q));
    auto run=[&](double x,int c) {
        x*=k.gain;
        v.s2[c]+=f*v.s1[c];
        const double high=x-v.s2[c]-q*v.s1[c];
        v.s1[c]+=f*high;
        switch(p.filter) {
            case 0: return v.s2[c];
            case 1: return high;
            case 2: return v.s1[c];
            default: return x+v.s1[c]; // BPF+: the band added to the dry sound
        }
    };
    l=run(l,0);r=p.stereo?run(r,1):l;
}
void PatternRenderer::valveForce(double& l,double& r) noexcept {
    // The knob moves in about 20 ms instead of jumping; at 0 the sound and
    // the DC blocker state stay untouched.
    const double target=current().tubeGain;
    if(tube_==target && target==0) return;
    tube_+=(target-tube_)*std::min(1.,1./(0.02*current().rate));
    if(std::abs(tube_-target)<1e-6) tube_=target;
    valveForceCurve(tube_,l,r);
    // A 10 Hz DC blocker removes the offset the asymmetric curve adds.
    const double pole=1.-2.*3.14159265358979323846*10./current().rate;
    for(int c=0;c<2;++c) {
        double& x=c==0?l:r;
        tubeOut_[c]=x-tubeIn_[c]+pole*tubeOut_[c];tubeIn_[c]=x;x=tubeOut_[c];
    }
}
void PatternRenderer::render(float* left,float* right,std::size_t count) noexcept {
    for(std::size_t f=0;f<count;++f) {
        double l=0,r=0;
        if(!finished()) {
            const auto& d=current();
            while(event_<d.events.size() && double(frame_)>=cycleStart()+d.events[event_].frame) trigger(d.events[event_++]);
            const double local=double(frame_)-cycleStart();
            double bus[5][2]={};
            for(std::size_t i=0;i<voices_.size();++i) {
                if(tails_[i].active) play(tails_[i],bus,i,local);
                if(voices_[i].active) play(voices_[i],bus,i,local);
            }
            // FX1..FX3 in order: with the chain an effect's output feeds the
            // next one, otherwise it joins the L/R output (manual p.51).
            for(std::size_t fx=0;fx<3;++fx) {
                const auto& e=d.effects[fx];
                if(!e.active) continue;
                if(effectTypes_[fx]!=e.type) {effects_[fx].reset();effectTypes_[fx]=e.type;}
                const double edit1=e.motion[0]?curveAt(e.curves[0],d,local):e.edit1,edit2=e.motion[1]?curveAt(e.curves[1],d,local):e.edit2;
                double el=bus[fx+1][0],er=bus[fx+1][1];
                effects_[fx].process(e.type,edit1,edit2,d.wholeFrames,d.stepFrames,el,er);
                const bool next=(fx==0 && (d.chain==1 || d.chain==3)) || (fx==1 && (d.chain==2 || d.chain==3));
                auto& out=bus[next?fx+2:0];
                out[0]+=el;out[1]+=er;
            }
            l=bus[0][0];r=bus[0][1];
            valveForce(l,r);
            l+=bus[4][0];r+=bus[4][1];
            // A short final fade for finite playback, without truncating loops.
            const double fade=loop_?1.:std::clamp((d.cycleFrames-(double(frame_)-cycleStart()))/64.,0.,1.);
            l*=fade;r*=fade;
        }
        left[f]=float(std::clamp(l,-1.,1.));right[f]=float(std::clamp(r,-1.,1.));++frame_;
        if(loop_ && double(frame_)>=cycleStart()+current().cycleFrames) {++cycle_;event_=0;}
    }
}
}
