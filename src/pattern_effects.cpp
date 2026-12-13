#include "pattern_effects.hpp"
#include <algorithm>
#include <cmath>

namespace esx {
namespace {
constexpr double pi=3.14159265358979323846;
}
double grainShifterSteps(int speed) {
    struct Range {int last;double steps;};
    static constexpr Range table[]={{1,128},{5,32},{9,16},{13,12},{21,8},{25,6},{33,4},{37,3},{41,8./3},{49,2},{53,4./3},{83,1}};
    speed=std::clamp(speed,0,127);
    for(const auto& range:table) if(speed<=range.last) return range.steps;
    // 84..127: 9/10 down to 1/10 in 21 values.
    return 0.9-0.04*std::min(20,(speed-84)*21/44);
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
    phaserState_.fill(0);state_.fill(0);eq_.fill(0);eqEdits_[0]=eqEdits_[1]=-1;
    phase_=feedbackL_=feedbackR_=envelope_=0;gain_=1;
    held_[0]=held_[1]=0;holdCount_=grainCount_=grainLength_=grainAt_=0;
}
void PatternEffect::process(int type,double edit1,double edit2,double wholeFrames,double stepFrames,double& l,double& r) noexcept {
    edit1=std::clamp(edit1,0.,127.);edit2=std::clamp(edit2,0.,127.);
    switch(type) {
        case EffectReverb: reverb(edit1,edit2,l,r);break;
        case EffectBpmDelay: bpmDelay(edit1,edit2,wholeFrames,l,r);break;
        case EffectShortDelay: shortDelay(edit1,edit2,l,r);break;
        case EffectModDelay: modDelay(edit1,edit2,wholeFrames,l,r);break;
        case EffectGrainShifter: grainShifter(edit1,edit2,stepFrames,l,r);break;
        case EffectChorusFlanger: chorusFlanger(edit1,edit2,l,r);break;
        case EffectPhaser: phaser(edit1,edit2,l,r);break;
        case EffectRingMod: ringMod(edit1,edit2,l,r);break;
        case EffectTalkingMod: talkingMod(edit1,edit2,l,r);break;
        case EffectPitchShifter: pitchShifter(edit1,edit2,l,r);break;
        case EffectCompressor: compressor(edit1,edit2,l,r);break;
        case EffectDistortion: distortion(edit1,edit2,l,r);break;
        case EffectDecimator: decimator(edit1,edit2,l,r);break;
        case EffectEq: eq(edit1,edit2,l,r);break;
        case EffectLpf: filter(false,edit1,edit2,l,r);break;
        case EffectHpf: filter(true,edit1,edit2,l,r);break;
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
    crossDelay(delayTime(edit1,wholeFrames),edit2/127.,l,r);
}
void PatternEffect::crossDelay(double delay,double depth,double& l,double& r) noexcept {
    const double feedback=0.75*depth;
    const double dl=delayL_.read(delay),dr=delayR_.read(delay);
    delayL_.write(l+feedback*dr);delayR_.write(r+feedback*dl);
    l+=depth*dr;r+=depth*dl;
}
void PatternEffect::shortDelay(double edit1,double edit2,double& l,double& r) noexcept {
    // The same cross delay, not synchronised: Time 1 ms to 500 ms on an
    // exponential scale; short times double the sound (p.53).
    crossDelay(std::max(1.,0.001*std::pow(500.,edit1/127.)*rate_),edit2/127.,l,r);
}
void PatternEffect::grainShifter(double edit1,double edit2,double stepFrames,double& l,double& r) noexcept {
    // Mono mix (p.53-54): every sampling interval (in steps, from the
    // manual's table) it copies the latest grain of the input and repeats
    // it until the next sampling. The grain is at most one step and half
    // the interval, and shorter for higher Speed. Balance mixes the grain
    // with the direct sound.
    delayL_.write((l+r)*0.5);
    if(grainCount_<=0) {
        const double interval=std::max(1.,grainShifterSteps(int(std::lround(edit1)))*stepFrames);
        grainLength_=std::clamp(std::floor(std::min(interval*0.5,stepFrames)*(1.-0.5*edit1/127.)),16.,double(delayR_.data.size()-2));
        for(std::size_t i=0;i<std::size_t(grainLength_);++i) delayR_.data[i]=float(delayL_.tap(std::size_t(grainLength_)-i));
        grainAt_=0;grainCount_+=interval;
    }
    grainCount_-=1;
    const double wet=delayR_.data[std::size_t(grainAt_)];
    grainAt_+=1;if(grainAt_>=grainLength_) grainAt_=0;
    const double balance=edit2/127.;
    l=l*(1.-balance)+wet*balance;r=r*(1.-balance)+wet*balance;
}
void PatternEffect::chorusFlanger(double edit1,double edit2,double& l,double& r) noexcept {
    // Stereo (p.54): a short delay swept by an LFO (Speed 0 stops it), 90
    // degrees apart between the sides. Depth goes from chorus (15 ms,
    // no feedback) to flanger (2 ms, strong feedback).
    const double hz=edit1<=0?0.:0.03*std::pow(300.,edit1/127.),depth=edit2/127.;
    const double base=(0.015-0.013*depth)*rate_,swing=(0.003-0.0015*depth)*rate_,feedback=0.7*depth*depth;
    for(int side=0;side<2;++side) {
        double& x=side==0?l:r;
        auto& line=side==0?delayL_:delayR_;
        const double wet=line.read(base+swing*std::sin(2*pi*(phase_+side*0.25)));
        line.write(x+feedback*wet);
        x=(x+wet)*0.7;
    }
    phase_+=hz/rate_;phase_-=std::floor(phase_);
}
void PatternEffect::ringMod(double edit1,double edit2,double& l,double& r) noexcept {
    // Stereo: the sound times a sine of 20 Hz to about 14 kHz (OSC Freq,
    // exponential); Balance mixes it with the direct sound.
    const double hz=20.*std::exp2(edit1/127.*9.5),balance=edit2/127.,carrier=std::sin(2*pi*phase_);
    phase_+=hz/rate_;phase_-=std::floor(phase_);
    l=l*(1.-balance)+l*carrier*balance;r=r*(1.-balance)+r*carrier*balance;
}
void PatternEffect::talkingMod(double edit1,double edit2,double& l,double& r) noexcept {
    // Mono mix (p.54): three band-pass filters on the formants of the
    // vowels a-e-i-o-u (Formant moves smoothly between them), all shifted
    // by Offset up to an octave up or down.
    static constexpr double vowels[5][3]={{730,1090,2440},{530,1840,2480},{270,2290,3010},{570,840,2410},{300,870,2240}};
    static constexpr double gains[3]={1.,0.7,0.4};
    const double position=edit1/127.*4.,shift=std::exp2((edit2-64.)/63.);
    const int a=std::min(3,int(position));
    const double t=position-a,input=(l+r)*0.5;
    double out=0;
    for(int band=0;band<3;++band) {
        const double hz=std::min((vowels[a][band]*(1.-t)+vowels[a+1][band]*t)*shift,0.45*rate_);
        const double g=std::tan(pi*hz/rate_),k=1./8.,a1=1./(1.+g*(g+k)),a2=g*a1,a3=g*a2;
        double& s1=state_[std::size_t(band*2)];double& s2=state_[std::size_t(band*2+1)];
        const double v3=input-s2,bandOut=a1*s1+a2*v3,low=s2+a2*s1+a3*v3;
        s1=2.*bandOut-s1;s2=2.*low-s2;
        out+=k*bandOut*gains[band];
    }
    l=r=out*2.;
}
void PatternEffect::pitchShifter(double edit1,double edit2,double& l,double& r) noexcept {
    // Mono mix (p.55): Pitch -2400..+2400 cents (64 = none) with two taps
    // gliding through a 50 ms window and crossfading; Balance mixes the
    // shifted sound with the direct one.
    const double cents=(edit1-64.)/63.*2400.,ratio=std::exp2(cents/1200.),window=0.05*rate_;
    const double input=(l+r)*0.5;
    delayL_.write(input);
    phase_+=(1.-ratio)/window;phase_-=std::floor(phase_);
    const double second=phase_+0.5-std::floor(phase_+0.5);
    const double wet=delayL_.read(1.+phase_*window)*std::sin(pi*phase_)+delayL_.read(1.+second*window)*std::sin(pi*second);
    const double balance=edit2/127.;
    l=l*(1.-balance)+wet*balance;r=r*(1.-balance)+wet*balance;
}
void PatternEffect::distortion(double edit1,double edit2,double& l,double& r) noexcept {
    // Mono mix (p.55): Gain drives a soft clipper from 1x to 100x; Level
    // sets the output, up to half of full scale.
    const double drive=std::pow(100.,edit1/127.);
    l=r=std::tanh(drive*(l+r)*0.5)*edit2/127.*0.5;
}
void PatternEffect::decimator(double edit1,double edit2,double& l,double& r) noexcept {
    // Stereo (p.55): Freq holds each sample for 1 to 64 frames (lower
    // sampling frequency), Bit reduces 16 bits down to 1.
    const double hold=std::exp2(edit1/127.*6.),bits=16.-edit2/127.*15.,quantum=2./std::exp2(bits);
    if(holdCount_<=0) {held_[0]=l;held_[1]=r;holdCount_+=hold;}
    holdCount_-=1;
    l=std::round(held_[0]/quantum)*quantum;r=std::round(held_[1]/quantum)*quantum;
}
void PatternEffect::eq(double edit1,double edit2,double& l,double& r) noexcept {
    // Stereo (p.55): low shelf at 200 Hz and high shelf at 5 kHz (RBJ
    // shelving biquads, slope 1), each ±15 dB for -63..+63 (64 = flat).
    if(edit1!=eqEdits_[0] || edit2!=eqEdits_[1]) {
        eqEdits_[0]=edit1;eqEdits_[1]=edit2;
        for(int band=0;band<2;++band) {
            const double gain=std::clamp(((band?edit2:edit1)-64.)/63.,-1.,1.)*15.,A=std::pow(10.,gain/40.);
            const double w=2*pi*std::min(band?5000.:200.,0.45*rate_)/rate_,cw=std::cos(w),alpha=std::sin(w)/2.*std::sqrt(2.),root=2.*std::sqrt(A)*alpha;
            const double sign=band?1.:-1.;
            // Low shelf (sign -1) and high shelf (sign +1) of the RBJ cookbook.
            const double b0=A*((A+1)+sign*(A-1)*cw+root),b1=-2*sign*A*((A-1)+sign*(A+1)*cw),b2=A*((A+1)+sign*(A-1)*cw-root);
            const double a0=(A+1)-sign*(A-1)*cw+root,a1=2*sign*((A-1)-sign*(A+1)*cw),a2=(A+1)-sign*(A-1)*cw-root;
            double* c=&eq_[std::size_t(band*5)];
            c[0]=b0/a0;c[1]=b1/a0;c[2]=b2/a0;c[3]=a1/a0;c[4]=a2/a0;
        }
    }
    for(int side=0;side<2;++side) {
        double& x=side==0?l:r;
        for(int band=0;band<2;++band) {
            const double* c=&eq_[std::size_t(band*5)];
            double& z1=state_[std::size_t(side*4+band*2)];double& z2=state_[std::size_t(side*4+band*2+1)];
            const double y=c[0]*x+z1;
            z1=c[1]*x-c[3]*y+z2;z2=c[2]*x-c[4]*y;
            x=y;
        }
    }
}
void PatternEffect::filter(bool high,double edit1,double edit2,double& l,double& r) noexcept {
    // Stereo (p.55): resonant LPF or HPF with the cutoff and resonance
    // curves of the part filter (20 Hz to 20 kHz, Q 0.5 to 15).
    const double hz=std::min(20.*std::exp2(edit1/127.*10.),0.45*rate_),k=2./std::pow(30.,edit2/127.);
    const double g=std::tan(pi*hz/rate_),a1=1./(1.+g*(g+k)),a2=g*a1,a3=g*a2;
    for(int side=0;side<2;++side) {
        double& x=side==0?l:r;
        double& s1=state_[std::size_t(8+side*2)];double& s2=state_[std::size_t(9+side*2)];
        const double v3=x-s2,band=a1*s1+a2*v3,low=s2+a2*s1+a3*v3;
        s1=2.*band-s1;s2=2.*low-s2;
        x=high?x-k*band-low:low;
    }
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
