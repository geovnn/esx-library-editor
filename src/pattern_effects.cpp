#include "pattern_effects.hpp"
#include <algorithm>
#include <cmath>

namespace esx {
namespace {
constexpr double pi=3.14159265358979323846;
}
bool patternEffectPlayed(int type) {
    return type==EffectReverb || type==EffectBpmDelay || type==EffectModDelay || type==EffectPhaser || type==EffectCompressor;
}
double effectDelayNotes(int edit1) {
    static constexpr double notes[]={1./64,1./32,1./24,1./16,1./12,1./8,1./6,3./16,1./4,1./3,3./8,1./2,3./4,1.};
    return notes[std::clamp(edit1,0,127)*14/128];
}
double PatternEffect::Line::read(double delay) const noexcept {
    const auto whole=std::size_t(delay);
    const double fraction=delay-double(whole);
    return tap(whole)*(1.-fraction)+tap(whole+1)*fraction;
}
void PatternEffect::prepare(int rate) {
    rate_=rate;
    const auto line=std::size_t((maxDelaySeconds+0.01)*rate)+4; // room for the Mod Delay sweep
    delayL_.data.assign(line,0);delayR_.data.assign(line,0);
    // Freeverb tunings at 44.1 kHz, the right channel spread by 23 frames.
    static constexpr int combs[]={1116,1188,1277,1356,1422,1491,1557,1617},passes[]={556,441,341,225};
    const double scale=rate/44100.;
    for(std::size_t i=0;i<combL_.size();++i) {
        combL_[i].length=std::max<std::size_t>(1,std::size_t(std::lround(combs[i]*scale)));
        combR_[i].length=std::max<std::size_t>(1,std::size_t(std::lround((combs[i]+23)*scale)));
        combL_[i].line.data.assign(combL_[i].length,0);combR_[i].line.data.assign(combR_[i].length,0);
    }
    for(std::size_t i=0;i<passL_.size();++i) {
        passL_[i].length=std::max<std::size_t>(1,std::size_t(std::lround(passes[i]*scale)));
        passR_[i].length=std::max<std::size_t>(1,std::size_t(std::lround((passes[i]+23)*scale)));
        passL_[i].line.data.assign(passL_[i].length,0);passR_[i].line.data.assign(passR_[i].length,0);
    }
    reset();
}
void PatternEffect::reset() noexcept {
    for(auto* line:{&delayL_,&delayR_}) {std::fill(line->data.begin(),line->data.end(),0.f);line->at=0;}
    for(auto* bank:{&combL_,&combR_}) for(auto& c:*bank) {std::fill(c.line.data.begin(),c.line.data.end(),0.f);c.line.at=0;c.store=0;}
    for(auto* bank:{&passL_,&passR_}) for(auto& a:*bank) {std::fill(a.line.data.begin(),a.line.data.end(),0.f);a.line.at=0;}
    phaserState_.fill(0);
    phase_=feedbackL_=feedbackR_=envelope_=0;gain_=1;
}
void PatternEffect::process(int type,double edit1,double edit2,double wholeFrames,double& l,double& r) noexcept {
    edit1=std::clamp(edit1,0.,127.);edit2=std::clamp(edit2,0.,127.);
    switch(type) {
        case EffectReverb: reverb(edit1,edit2,l,r);break;
        case EffectBpmDelay: bpmDelay(edit1,edit2,wholeFrames,l,r);break;
        case EffectModDelay: modDelay(edit1,edit2,wholeFrames,l,r);break;
        case EffectPhaser: phaser(edit1,edit2,l,r);break;
        case EffectCompressor: compressor(edit1,edit2,l,r);break;
        default: break;
    }
}
double PatternEffect::delayTime(double edit1,double wholeFrames) const noexcept {
    // Times the delay line can't hold are halved, too short ones doubled
    // (manual p.53); the shortest kept is 4 ms, which leaves room for the
    // Mod Delay sweep.
    double frames=effectDelayNotes(int(std::lround(edit1)))*wholeFrames;
    const double longest=maxDelaySeconds*rate_,shortest=0.004*rate_;
    while(frames>longest) frames/=2;
    while(frames<shortest) frames*=2;
    return frames;
}
void PatternEffect::reverb(double edit1,double edit2,double& l,double& r) noexcept {
    // Mono mix (manual p.52): L+R feed a Freeverb-style network of eight
    // damped combs and four allpasses per side. Time sets the comb
    // feedback (room size), Level the reverberated sound over the direct one.
    const double feedback=0.7+0.28*edit1/127.,damp=0.2,input=(l+r)*0.015;
    double outL=0,outR=0;
    for(std::size_t i=0;i<combL_.size();++i) {
        for(auto* c:{&combL_[i],&combR_[i]}) {
            const double out=c->line.tap(c->length);
            c->store=out*(1.-damp)+c->store*damp;
            c->line.write(input+c->store*feedback);
            (c==&combL_[i]?outL:outR)+=out;
        }
    }
    for(std::size_t i=0;i<passL_.size();++i) {
        for(auto* a:{&passL_[i],&passR_[i]}) {
            double& x=a==&passL_[i]?outL:outR;
            const double stored=a->line.tap(a->length);
            a->line.write(x+stored*0.5);
            x=stored-x;
        }
    }
    const double wet=edit2/127.*3.;
    l+=outL*wet;r+=outR*wet;
}
void PatternEffect::bpmDelay(double edit1,double edit2,double wholeFrames,double& l,double& r) noexcept {
    // Stereo cross (p.52-53): each side's echo comes back on the other
    // side, so the repeats bounce between L and R. Depth raises both the
    // echo level and the feedback.
    const double delay=delayTime(edit1,wholeFrames),depth=edit2/127.,feedback=0.75*depth;
    const double dl=delayL_.read(delay),dr=delayR_.read(delay);
    delayL_.write(l+feedback*dr);delayR_.write(r+feedback*dl);
    l+=depth*dr;r+=depth*dl;
}
void PatternEffect::modDelay(double edit1,double edit2,double wholeFrames,double& l,double& r) noexcept {
    // Mono mix: one tempo delay whose time an LFO (0.5 Hz, ±2 ms) sweeps
    // in opposite directions for the two sides, for a chorused echo.
    const double delay=delayTime(edit1,wholeFrames),depth=edit2/127.,feedback=0.6*depth;
    const double sweep=0.002*rate_*std::sin(2*pi*phase_);
    phase_+=0.5/rate_;phase_-=std::floor(phase_);
    const double dl=delayL_.read(delay+sweep),dr=delayL_.read(delay-sweep);
    delayL_.write((l+r)*0.5+feedback*(dl+dr)*0.5);
    l+=depth*dl;r+=depth*dr;
}
void PatternEffect::phaser(double edit1,double edit2,double& l,double& r) noexcept {
    // Stereo: six allpass stages per side swept by an LFO (Speed 0 stops
    // it, p.54), 90 degrees apart between L and R, mixed with the direct
    // sound; Depth sets the mix and the feedback.
    const double hz=edit1<=0?0.:0.02*std::pow(500.,edit1/127.),depth=edit2/127.;
    const double feedback=0.6*depth;
    for(int side=0;side<2;++side) {
        double& x=side==0?l:r;
        double& last=side==0?feedbackL_:feedbackR_;
        const double sweep=0.5+0.5*std::sin(2*pi*(phase_+side*0.25));
        const double t=std::tan(pi*std::min(200.*std::exp2(4.*sweep),0.45*rate_)/rate_),a=(t-1.)/(t+1.);
        double y=x+feedback*last;
        for(int stage=0;stage<6;++stage) {
            double& s=phaserState_[std::size_t(side*6+stage)];
            const double out=a*y+s;
            s=y-a*out;
            y=out;
        }
        last=y;
        x=x*(1.-0.5*depth)+y*0.5*depth;
    }
    phase_+=hz/rate_;phase_-=std::floor(phase_);
}
void PatternEffect::compressor(double edit1,double edit2,double& l,double& r) noexcept {
    // Stereo, following the louder side (p.55). Sens lowers the threshold
    // (0 to -40 dB, ratio 4:1) and adds make-up gain (up to +7.5 dB), so
    // quiet sounds come up and loud ones down; Attack 0.2 to 100 ms,
    // release 150 ms.
    const double threshold=-40.*edit1/127.,makeup=-threshold*(1.-1./4.)*0.25;
    const double attack=std::exp(-1./(0.0002*std::pow(500.,edit2/127.)*rate_)),release=std::exp(-1./(0.15*rate_));
    const double peak=std::max(std::abs(l),std::abs(r));
    envelope_=peak+(peak>envelope_?attack:release)*(envelope_-peak);
    const double level=20.*std::log10(std::max(envelope_,1e-9));
    const double reduction=level>threshold?(threshold+(level-threshold)/4.)-level:0.;
    gain_=std::pow(10.,(reduction+makeup)/20.);
    l*=gain_;r*=gain_;
}
}
