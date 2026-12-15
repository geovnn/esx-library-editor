#include "pattern_playback.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace {
int checks=0;
void check(bool v,const char* why) {++checks;if(!v) throw std::runtime_error(why);}
void be16(std::vector<std::uint8_t>& b,std::size_t p,unsigned v) {b.at(p)=v>>8;b.at(p+1)=v&255;}
void be32(std::vector<std::uint8_t>& b,std::size_t p,unsigned v) {for(int i=3;i>=0;--i) {b.at(p+i)=v&255;v>>=8;}}
esx::Document document() {
    std::vector<std::uint8_t> b(esx::audioBase+16,0);
    const std::uint8_t magic[]={'K','O','R','G',0,0,0,0x71,'E','S','X',0};
    std::copy(magic,magic+12,b.begin());std::copy(magic,magic+8,b.begin()+0x1b0000);
    std::fill(b.begin()+0x1b0100,b.begin()+0x1b3f00,255);
    for(int p=0;p<256;++p) {
        const auto base=0x200+p*4280;be16(b,base+8,120<<7);
        for(int part=0;part<14;++part) be16(b,base+esx::patternPartOffset(part),65535);
    }
    be32(b,esx::audioBase,0x80007fff);be32(b,esx::audioBase+8,0x017ffffe);be32(b,esx::audioBase+12,0x00ffffff);
    auto d=esx::Document::parse(std::move(b));d.resetPattern(0);
    d.importWav({48000,1,std::vector<std::int16_t>(48000,16000)},"MONO",0);
    d.importWav({24000,2,std::vector<std::int16_t>(48000,8000)},"STEREO",256);
    d.setPatternSample(0,0,0);d.editPatternSteps(0,0,{{0,true},{1,true},{16,true}});
    return d;
}
std::vector<float> render(esx::PatternPlayback data,bool loop,std::size_t frames,std::size_t block=511) {
    esx::PatternRenderer r(std::move(data),loop);std::vector<float> result(frames*2),l(block),h(block);
    for(std::size_t pos=0;pos<frames;pos+=block) {
        const auto n=std::min(block,frames-pos);r.render(l.data(),h.data(),n);
        for(std::size_t i=0;i<n;++i) {result[(pos+i)*2]=l[i];result[(pos+i)*2+1]=h[i];}
    }
    return result;
}
// Sample tuning (header bytes 32-33 of a mono sample), measured on the
// ESX-1: the reading rate is 44100 Hz x 2^(tune/1200); a tuning that only
// restates the rate plays the sample at its rate.
void tuning() {
    auto d=document();
    std::vector<std::int16_t> sine(3125);
    for(std::size_t i=0;i<sine.size();++i) sine[i]=std::int16_t(std::lround(16000*std::sin(2*M_PI*double(i)/100)));
    check(d.importWav({31250,1,sine},"TUNED",7)==7,"Import the tuned sample");
    const auto imported=*std::find_if(d.samples().begin(),d.samples().end(),[](const auto& s){return s.number==7;});
    check(imported.tune==esx::tuneForRate(31250) && imported.tune==-596 && imported.playbackRate()==31250,"An imported sample plays at its own rate");
    auto bytes=d.serialize();
    const std::size_t header=0x1b0100+7*40;
    check(bytes[header+32]==0x85 && bytes[header+33]==0x60,"Import writes the tuning of its rate (-5.96 semitones)");
    be16(bytes,header+32,0x0604);   // +6.04 semitones: twice 31250 Hz
    auto tuned=esx::Document::parse(bytes);
    const auto s=*std::find_if(tuned.samples().begin(),tuned.samples().end(),[](const auto& x){return x.number==7;});
    check(s.tune==604 && std::fabs(s.playbackRate()/62500-1)<1e-3,"The stored tuning is read");
    check(tuned.serialize()==bytes,"The tuning is kept when saving");
    be16(bytes,header+32,0x8537);
    {
        const auto negative=esx::Document::parse(bytes);
        check(std::find_if(negative.samples().begin(),negative.samples().end(),[](const auto& x){return x.number==7;})->tune==-555,"A negative tuning is read");
    }
    // Keyboard 1 at C4: the 312.5 Hz loop sounds an octave higher.
    tuned.resetPattern(1);tuned.setPatternSample(1,9,7);tuned.setSampleLoop(std::size_t(std::find_if(tuned.samples().begin(),tuned.samples().end(),[](const auto& x){return x.number==7;})-tuned.samples().begin()),0);
    tuned.editPatternSteps(1,9,{{0,true,60,15}});
    auto p=esx::PatternPlayback::prepare(tuned,1);
    check(std::fabs(p.parts[9].tuning-2)<1e-3,"Keyboard part reads at the tuned rate");
    auto a=render(p,false,24000);
    int crossings=0;
    for(std::size_t i=960;i<9600;++i) crossings+=a[(i-1)*2]<0 && a[i*2]>=0;   // 0.02-0.2 s, inside the note
    check(std::abs(crossings-112)<=2,"A tuned loop sounds at 625 Hz (112.5 cycles in 0.18 s)");
    // Drum 1 one shot: 0.1 s of audio lasts 0.05 s.
    tuned.resetPattern(2);tuned.setPatternSample(2,0,7);tuned.editPatternSteps(2,0,{{0,true}});
    p=esx::PatternPlayback::prepare(tuned,2);
    check(std::fabs(p.parts[0].tuning-2)<1e-3,"Drum part reads at the tuned rate");
    a=render(p,false,9600);
    std::size_t last=0;
    for(std::size_t i=0;i<9600;++i) if(a[i*2]!=0) last=i;
    check(last>2300 && last<2420,"A tuned one shot lasts half as long");
    // The imported sample, untouched, plays at its rate.
    d.resetPattern(1);d.setPatternSample(1,0,7);d.editPatternSteps(1,0,{{0,true}});
    check(esx::PatternPlayback::prepare(d,1).parts[0].tuning==1,"Untuned import reads at its rate");
}
esx::PatternPlayback simple(int channels=1) {
    esx::PatternPlayback p;p.rate=48000;p.stepFrames=100;p.cycleFrames=400;p.lastStep=4;
    p.parts[0].audio=std::make_shared<esx::WavAudio>(esx::WavAudio{48000,channels,std::vector<std::int16_t>(100*channels,16000)});
    p.parts[0].sample.frames=100;p.parts[0].sample.end=99;p.parts[0].sample.channels=channels;p.parts[0].gain=1.;
    // Fully left: the left channel at unity gain (the centre is -3 dB).
    p.parts[0].pan=-1;
    p.events.push_back({0,0,1,INFINITY,1});return p;
}
void preparation() {
    auto d=document();const auto before=d.serialize();auto p=esx::PatternPlayback::prepare(d,0);
    check(p.stepFrames==6000 && p.cycleFrames==96000,"120 BPM sixteenths must be 6000 frames at 48 kHz");
    check(p.events.size()==2 && p.events[1].frame==6000,"Length must mask the second bar");
    d.setPatternParameter(0,esx::PatternParameter::Length,2);d.setPatternParameter(0,esx::PatternParameter::LastStep,3);
    p=esx::PatternPlayback::prepare(d,0);
    check(p.cycleFrames==36000 && p.events.size()==3 && p.events[2].frame==18000,"LastStep must compact bars without changing stored offsets");
    check(p.stepAt(18000,true)==16 && p.stepAt(36000,true)==0 && p.stepAt(36000,false)==-1,"Cursor must follow shortened bars and loop boundaries");
    for(int beat=0;beat<4;++beat) {
        d.setPatternParameter(0,esx::PatternParameter::Beat,beat);p=esx::PatternPlayback::prepare(d,0);
        const double durations[]={6000,3000,8000,4000};check(p.stepFrames==durations[beat],"Beat divisions are incorrect");
    }
    d.setPatternParameter(0,esx::PatternParameter::Beat,0);d.setPatternParameter(0,esx::PatternParameter::Swing,75);
    d.setPatternPartFlag(0,esx::PatternPartFlag::Swing,0,true);p=esx::PatternPlayback::prepare(d,0);
    check(p.events[1].frame==9000,"75% swing must move odd steps to 1.5 step intervals");
    d.setPatternParameter(0,esx::PatternParameter::Beat,2);p=esx::PatternPlayback::prepare(d,0);
    check(p.events[1].frame==8000,"Triplets must not receive straight-beat swing");
    d.setPatternPartFlag(0,esx::PatternPartFlag::Mute,0,true);
    check(esx::PatternPlayback::prepare(d,0).events.empty(),"Muted part must not trigger");
    d.setPatternPartFlag(0,esx::PatternPartFlag::Mute,0,false);
    d.setPatternSample(0,0,256);d.setPatternSample(0,1,0);d.editPatternSteps(0,1,{{0,true}});
    p=esx::PatternPlayback::prepare(d,0);
    check(p.parts[0].stereo && !p.parts[1].audio,"Stereo Drum 1 must suppress paired Drum 2");
    d.setPatternSample(0,4,256);d.editPatternSteps(0,4,{{0,true}});p=esx::PatternPlayback::prepare(d,0);
    check(p.parts[4].audio && !p.parts[4].stereo,"Unpaired stereo assignments must use the left channel");
    d.setPatternSample(0,9,0);d.editPatternSteps(0,9,{{0,true,72,3}});p=esx::PatternPlayback::prepare(d,0);
    const auto e=std::find_if(p.events.begin(),p.events.end(),[](auto& event){return event.part==9;});
    check(e!=p.events.end() && e->pitch==2 && e->gate==p.stepFrames,"C5 must play at twice the C4 rate with one-step gate");
    for(const auto anchor:std::vector<std::pair<int,double>>{{64,1},{70,std::exp2(1./12.)},{103,2},{127,4},{25,0.5}}) {
        d.setPatternPartParameter(0,0,esx::PartParameter::Pitch,anchor.first);
        check(std::abs(esx::PatternPlayback::prepare(d,0).parts[0].pitch-anchor.second)<1e-10,"Drum pitch must match the semitone anchors in the Korg manual");
    }
    const auto old=p.parts[9].audio->pcm;d.replaceWav(0,{48000,1,std::vector<std::int16_t>(480,0)});
    check(p.parts[9].audio->pcm==old,"Playback snapshot must own its audio across document edits");
    auto untouched=esx::Document::parse(before);untouched.markSaved();const auto bytes=untouched.serialize();esx::PatternPlayback::prepare(untouched,0);
    check(untouched.serialize()==bytes && !untouched.isModified(),"Preparing playback must leave document bytes and saved state unchanged");
    bool rejected=false;try {esx::PatternPlayback::prepare(d,256);}catch(const std::runtime_error&) {rejected=true;}check(rejected,"Invalid pattern must be rejected");
    rejected=false;try {esx::PatternPlayback::prepare(d,0,0);}catch(const std::runtime_error&) {rejected=true;}check(rejected,"Invalid sample rate must be rejected");
}
// Level, accent and pan as measured on the ESX-1 (clicks on Drum parts).
void measuredMixer() {
    using esx::PartParameter;
    const auto dB=[](double x) {return 20*std::log10(x);};
    check(esx::partLevelGain(127)==1 && esx::partLevelGain(0)==0 && std::abs(dB(esx::partLevelGain(100))+4.15)<0.01 && std::abs(dB(esx::partLevelGain(64))+11.9)<0.05,
          "Level is squared: -4.15 dB at 100, -11.9 dB at 64 (measured -4.1 and -12.0)");
    check(esx::accentGain(0,true)==1 && esx::accentGain(0,false)==1 && std::abs(dB(esx::accentGain(64,true))-1.9)<1e-9 && std::abs(dB(esx::accentGain(64,false))+3.1)<1e-9 &&
          std::abs(dB(esx::accentGain(127,false))+8.6)<1e-9 && std::abs(dB(esx::accentGain(48,false))+2.525)<1e-9,
          "Accent as measured: +1.9/-3.1 dB at 64, -8.6 dB unaccented at 127, linear in dB between points");
    double l,r;
    esx::panGains(0,l,r);check(std::abs(l-r)<1e-12 && std::abs(dB(l)+3.01)<0.01,"Pan centre: both sides -3 dB");
    esx::panGains(-1,l,r);check(l==1 && r==0,"Pan fully left: left only, at unity gain");
    esx::panGains(1,l,r);check(l==0 && r==1,"Pan fully right: right only, at unity gain");
    esx::panGains(-0.5,l,r);check(std::abs(dB(r)+9.7)<0.3 && std::abs(dB(l)+0.5)<0.2,"Pan 32: far side -9.7 dB, near side -0.5 dB (measured -9.85 and -0.5)");
    esx::panGains(-0.875,l,r);check(std::abs(dB(r)+22.5)<0.5,"Pan 8: far side -22.5 dB as measured");
    bool constant=true;for(int k=-64;k<=63;++k) {esx::panGains(k<0?k/64.:k/63.,l,r);constant&=std::abs(l*l+r*r-1)<1e-12;}
    check(constant,"Pan keeps constant power");
    // Reading a pattern: Accent on only changes parts with the flag.
    const auto partEvents=[](const esx::PatternPlayback& p,int part) {std::vector<esx::PatternPlayback::Event> r;for(const auto& e:p.events) if(e.part==part) r.push_back(e);return r;};
    auto d=document();d.editPatternSteps(0,0,{{0,true},{1,true}});d.setPatternPartParameter(0,0,PartParameter::Level,100);
    d.setPatternPartParameter(0,15,PartParameter::Level,64);d.editPatternSteps(0,15,{{0,true},{1,false}});
    d.setPatternPartFlag(0,esx::PatternPartFlag::Accent,0,true);
    auto p=esx::PatternPlayback::prepare(d,0);auto hits=partEvents(p,0);
    check(std::abs(p.parts[0].gain-std::pow(100/127.,2)*p.parts[0].levelScale)<1e-12,"A part's level is read squared");
    check(hits.size()>=2 && hits[0].gain==esx::accentGain(64,true) && hits[1].gain==esx::accentGain(64,false),"Accent on: Accent steps louder, the others softer");
    d.setPatternPartFlag(0,esx::PatternPartFlag::Accent,0,false);hits=partEvents(esx::PatternPlayback::prepare(d,0),0);
    check(hits[0].gain==1 && hits[1].gain==1,"Accent off leaves the level alone");
}
void mixing() {
    auto p=simple();auto a=render(p,true,2500,1),b=render(p,true,2500,513);
    check(a==b,"Rendering must be independent of callback block size");
    check(a[0]>0 && a[200]==0 && a[800]>0,"One shot must end and retrigger exactly at the loop boundary");
    auto finite=render(p,false,800);check(finite[798]==0 && finite[800]==0,"Finite playback must become silent at its end");
    p.parts[0].pan=-1;auto left=render(p,false,100);check(left[80]>0 && left[81]==0,"Hard-left pan leaked into right channel");
    p.parts[0].pan=1;auto right=render(p,false,100);check(right[80]==0 && right[81]>0,"Hard-right pan leaked into left channel");
    p=simple(2);p.parts[0].pan=0;auto stereo=std::make_shared<esx::WavAudio>(*p.parts[0].audio);
    for(std::size_t i=1;i<stereo->pcm.size();i+=2) stereo->pcm[i]=-8000;
    p.parts[0].audio=stereo;p.parts[0].stereo=true;auto mix=render(p,false,100);
    check(mix[80]>0 && mix[81]<0,"Stereo channel identity must be preserved");
    p.parts[0].stereo=false;mix=render(p,false,100);check(mix[80]==mix[81],"Left-only assignments must duplicate left to both outputs");
    p=simple();p.parts[0].sample.start=20;p.parts[0].sample.end=79;p.parts[0].sample.loop=40;
    mix=render(p,true,350);check(mix[600]>0,"A mono loop must sustain past the end marker");
    p.events[0].pitch=0.7;mix=render(p,true,350);check(mix[600]>0,"Fractional sample positions must interpolate across the inclusive loop end");
    p.events[0].pitch=1;
    p.parts[0].reverse=true;mix=render(p,true,350);check(mix[200]==0,"Reverse preview must finish instead of looping indefinitely");
    p=simple();p.events[0].pitch=2;mix=render(p,false,100);check(mix[100]==0,"Double pitch must halve one-shot duration");
    p=simple();p.parts[0].audio=std::make_shared<esx::WavAudio>(esx::WavAudio{24000,1,std::vector<std::int16_t>(100,16000)});
    mix=render(p,false,220);check(mix[250]>0 && mix[400]==0,"Source sample rate must be converted to output clock");
    p=simple();p.parts[0].gain=100;mix=render(p,true,1000);
    check(std::all_of(mix.begin(),mix.end(),[](float v){return std::isfinite(v) && std::abs(v)<=1;}),"Mixer must produce bounded finite samples");
    p=simple();p.events[0].frame=100.25;mix=render(p,false,200);
    check(mix[200]==0 && mix[202]>0,"Fractional event offsets must round to the next sample");
    p=simple();p.stepFrames=100.1;p.cycleFrames=400.4;
    esx::PatternRenderer longRun(p,true);std::vector<float> l(400401),r(400401);longRun.render(l.data(),r.data(),l.size());
    check(l[399999]==0 && l[400000]>0 && l[400400]>0,"Loop duration must preserve fractions rather than accumulating rounded cycles");
    // Gate and legato: a second Keyboard note extends the original sample
    // without restarting its phase when gates overlap.
    p=simple();p.parts[9]=p.parts[0];p.parts[0].audio.reset();p.parts[9].sample.loop=0;
    p.events={{0,9,1,160,1},{100,9,2,100,1}};mix=render(p,false,300);
    check(mix[250]>0 && mix[528]==0,"Keyboard note-off must finish its short release after the gate");
    p=simple();p.parts[9]=p.parts[0];p.parts[0].audio.reset();
    auto ramp=std::make_shared<esx::WavAudio>(*p.parts[9].audio);for(int i=0;i<100;++i) ramp->pcm[i]=std::int16_t(i*100);
    p.parts[9].audio=ramp;p.parts[9].sample.loop=0;p.events={{0,9,1,200,1},{50,9,1,150,1}};
    mix=render(p,false,150);
    check(mix[120]>0.08 && mix[120]<0.10,"Overlapping Keyboard gates must preserve sample phase (legato)");
    p.events={{0,9,1,50,1},{50,9,1,150,1}};mix=render(p,false,150);
    check(mix[120]>0.08 && mix[120]<0.10,"Gates that exactly touch must also play legato");
    // Choke: 6A fades out over 2 ms (96 frames at 48 kHz) once 6B starts.
    p=simple();p.parts[5]=p.parts[0];p.parts[6]=p.parts[0];p.parts[0].audio.reset();p.parts[5].sample.loop=0;
    p.parts[6].gain=0;p.events={{0,5,1,INFINITY,1},{50,6,1,INFINITY,1}};mix=render(p,false,200);
    check(mix[80]>0 && mix[100]>0 && mix[2*120]<mix[100] && mix[2*146]==0 && mix[2*180]==0,"Drum 6B must choke Drum 6A after a short fade");
    // Retrigger of a sounding part: no step in the output (before: 0.24 in one frame).
    p=simple();p.parts[0].sample.loop=0;p.events={{0,0,1,INFINITY,1},{100,0,1,INFINITY,1}};mix=render(p,false,300);
    double jump=0;for(std::size_t f=1;f<300;++f) jump=std::max(jump,double(std::abs(mix[f*2]-mix[(f-1)*2])));
    check(mix[2*99]>0.2 && mix[2*250]>0.2 && jump<0.02,"Retriggering a sounding part must fade the old voice out instead of cutting it");
    p=simple();p.parts[5]=p.parts[0];p.parts[6]=p.parts[0];p.parts[0].audio.reset();p.parts[5].sample.loop=0;p.parts[6].sample.loop=0;
    p.events={{0,5,1,INFINITY,1},{100,6,1,INFINITY,1}};mix=render(p,false,300);
    jump=0;for(std::size_t f=1;f<300;++f) jump=std::max(jump,double(std::abs(mix[f*2]-mix[(f-1)*2])));
    check(jump<0.02 && mix[2*250]>0.2,"Choke between 6A and 6B must not click");
}
void slices() {
    // Sample 000 becomes a slice sample with three slices; the third one
    // points past the audio and must stay silent.
    auto raw=document().serialize();
    raw[0x1b0100+37]=3;
    const auto slice=[&](int i,unsigned start,unsigned length) {be32(raw,0x1b4200+i*16,start);be32(raw,0x1b4200+i*16+4,length/2);be32(raw,0x1b4200+i*16+8,length);be32(raw,0x1b4200+i*16+12,0x10000);};
    slice(0,0,1000);slice(1,2000,500);slice(2,40000,9000);
    auto d=esx::Document::parse(raw);
    check(d.sampleSlices(d.samples()[0]).size()==3 && d.sampleSlices(d.samples()[0])[1].start==2000 && d.sampleSlices(d.samples()[0])[1].length==500,"Slice table entries: start at bytes 0-3, length at bytes 8-11");
    auto p=esx::PatternPlayback::prepare(d,0);
    check(p.parts[0].audio && p.parts[0].sample.start==0 && p.parts[0].sample.end==47999,"All must play the whole sample");
    d.setPatternPartSlice(0,0,1);p=esx::PatternPlayback::prepare(d,0);
    check(p.parts[0].audio && p.parts[0].sample.start==2000 && p.parts[0].sample.end==2499 && !p.parts[0].sample.loop && p.events.size()==2,"A single slice must play its region as a one shot");
    auto mix=render(p,false,1200,256);
    check(mix[2*400]>0 && mix[2*520]==0,"A slice must stop at the end of its region");
    d.setPatternPartParameter(0,0,esx::PartParameter::StartPoint,127);
    check(esx::PatternPlayback::prepare(d,0).parts[0].sample.start==2499,"Start point must move within the slice");
    d.setPatternPartParameter(0,0,esx::PartParameter::StartPoint,0);
    d.setPatternPartSlice(0,0,2);p=esx::PatternPlayback::prepare(d,0);
    check(!p.parts[0].audio && p.events.empty(),"A slice outside the audio must stay silent instead of playing the whole sample");
    // A copy carries the table to its new slot; replaced audio has none.
    d.setPatternPartSlice(0,0,1);
    check(d.transferSample(0,5,false) && d.setPatternSample(0,0,5),"Copy the slice sample");
    p=esx::PatternPlayback::prepare(d,0);
    check(d.sampleSlices(d.samples()[1]).size()==3 && p.parts[0].sample.start==2000 && p.parts[0].sample.end==2499,"A copied sample must keep its slice table");
    check(d.replaceWav(5,{48000,1,std::vector<std::int16_t>(4800,9000)}),"Replace the copied sample");
    check(d.sampleSlices(*std::find_if(d.samples().begin(),d.samples().end(),[](auto& s){return s.number==5;})).empty(),"Replaced audio must not reuse the old slice table");
    p=esx::PatternPlayback::prepare(d,0);
    check(!p.parts[0].audio || p.parts[0].sample.start==0,"A replaced sample must not play a stale slice region");
}
void slicePart() {
    // Slice sample over 8 steps (header byte 39) of 6000 frames each.
    auto raw=document().serialize();
    raw[0x1b0100+37]=4;raw[0x1b0100+39]=8;
    const auto slice=[&](int i,unsigned start,unsigned length) {be32(raw,0x1b4200+i*16,start);be32(raw,0x1b4200+i*16+8,length);};
    slice(0,0,1000);slice(1,12000,500);slice(2,12100,300);slice(3,45000,3000);
    auto d=esx::Document::parse(raw);
    const auto table=d.sampleSlices(d.samples()[0]);
    check(d.sampleSliceSteps(d.samples()[0])==8 && table.size()==4 && table[0].step==0 && table[1].step==2 && table[2].step==2 && table[3].step==7,
        "Slice steps: nearest step to the slice start, clamped to the last one");
    d.editPatternSteps(0,0,{{0,false},{1,false},{16,false}});
    check(d.setPatternSample(0,13,0),"Assign the slice sample to the Slice part");
    d.editPatternSteps(0,13,{{0,true},{1,true},{2,true},{8,true},{10,true},{15,true}});
    auto p=esx::PatternPlayback::prepare(d,0);
    std::vector<esx::PatternPlayback::Event> hits;for(const auto& e:p.events) if(e.part==13) hits.push_back(e);
    const auto at=[&](std::size_t i,int step,unsigned start,unsigned end) {return hits[i].region && hits[i].frame==step*6000. && hits[i].start==start && hits[i].end==end;};
    check(hits.size()==5 && at(0,0,0,999) && at(1,2,12000,12499) && at(2,8,0,999) && at(3,10,12000,12499) && at(4,15,45000,47999),
        "Each step must play its slice, the first one on shared steps, repeating every slice-step count, and stay silent without one");
    check(p.parts[13].audio && !p.parts[13].sample.loop && std::isinf(hits[0].gate),"The Slice part plays one shot like a drum");
    auto mix=render(p,false,16000,256);
    check(mix[2*400]>0 && mix[2*1100]==0 && mix[2*12400]>0 && mix[2*12520]==0,"A Slice part step must stop at the end of its slice");
    d.setPatternPartParameter(0,13,esx::PartParameter::StartPoint,127);p=esx::PatternPlayback::prepare(d,0);
    check(std::any_of(p.events.begin(),p.events.end(),[](const auto& e){return e.part==13 && e.start==12499 && e.end==12499;}),"Start point must move within each slice");
    d.setPatternPartParameter(0,13,esx::PartParameter::StartPoint,0);
    d.setPatternPartParameter(0,13,esx::PartParameter::Roll,1);p=esx::PatternPlayback::prepare(d,0);
    check(std::count_if(p.events.begin(),p.events.end(),[](const auto& e){return e.part==13 && e.retrigger && e.region;})==10,"Rolls repeat the step's slice");
    d.setPatternPartParameter(0,13,esx::PartParameter::Roll,0);
    // Copies keep the slice steps; a sample without them stays silent.
    check(d.transferSample(0,5,false) && d.setPatternSample(0,13,5),"Copy the slice sample");
    p=esx::PatternPlayback::prepare(d,0);
    check(std::count_if(p.events.begin(),p.events.end(),[](const auto& e){return e.part==13;})==5,"A copied slice sample must keep its slice steps");
    raw[0x1b0100+39]=0;auto none=esx::Document::parse(raw);none.editPatternSteps(0,0,{{0,false},{1,false},{16,false}});
    none.setPatternSample(0,13,0);none.editPatternSteps(0,13,{{0,true}});
    p=esx::PatternPlayback::prepare(none,0);
    check(!p.parts[13].audio && p.events.empty(),"Without slice steps the Slice part must stay silent");
    // The renderer plays an event's region instead of the part's markers.
    auto direct=simple();direct.events={{0,0,1,INFINITY,1,false,true,40,59}};
    mix=render(direct,false,100);
    check(mix[2*15]>0 && mix[2*21]==0,"A region event must play only its frames");
    direct.events[0].end=100;bool rejected=false;try {esx::PatternRenderer r(direct);}catch(const std::runtime_error&) {rejected=true;}
    check(rejected,"A region past the audio must be rejected");
}
// Renders frames, calling replace(next) once when the stream reaches `at`.
std::vector<float> renderSwap(esx::PatternPlayback first,esx::PatternPlayback next,bool loop,std::size_t at,std::size_t frames,esx::PatternPlayback* retired=nullptr) {
    esx::PatternRenderer r(std::move(first),loop);std::vector<float> l(frames),h(frames),out(frames*2);
    r.render(l.data(),h.data(),at);r.replace(next);r.render(l.data()+at,h.data()+at,frames-at);
    for(std::size_t i=0;i<frames;++i) {out[i*2]=l[i];out[i*2+1]=h[i];}
    if(retired) *retired=std::move(next);
    return out;
}
double largestJump(const std::vector<float>& mix,std::size_t from,std::size_t to) {
    double jump=0;for(std::size_t f=from+1;f<to;++f) jump=std::max(jump,double(std::abs(mix[f*2]-mix[(f-1)*2])));return jump;
}
void liveUpdates() {
    // Same data swapped in anywhere (also exactly on an event or a loop
    // boundary): the stream must not change at all.
    auto p=simple();p.parts[0].sample.loop=0;p.events={{0,0,1,INFINITY,1},{100,0,1,INFINITY,1},{250.5,0,1,INFINITY,1}};
    const auto plain=render(p,true,1300,1300);
    for(std::size_t at:{1u,50u,100u,101u,250u,251u,399u,400u,401u,777u}) {
        esx::PatternPlayback retired;
        check(renderSwap(p,p,true,at,1300,&retired)==plain,"Swapping in identical data must not alter the stream (no lost or repeated hits)");
        check(retired.events.empty(),"The first replace() hands back the empty spare generation");
    }
    esx::PatternRenderer r(p,true);std::vector<float> l(300),h(300);r.render(l.data(),h.data(),260);
    auto copy=p;r.replace(copy);check(r.step()==2,"The step position must survive replace()");
    auto second=simple();r.replace(second);
    check(second.events.size()==3 && r.data().events.size()==1,"The second replace() hands back the data it retires, for freeing outside the audio thread");
    // Slower tempo: the same step, mapped to the new timing.
    auto slow=p;slow.stepFrames=200;slow.cycleFrames=800;for(auto& e:slow.events) e.frame*=2;
    esx::PatternRenderer t(p,true);t.render(l.data(),h.data(),150);t.replace(slow);
    check(t.step()==1,"Tempo change must keep the step under the playhead");
    t.render(l.data(),h.data(),99);check(t.step()==1,"Half-way through step 2 at the old tempo is half-way at the new one");
    t.render(l.data(),h.data(),2);check(t.step()==2,"The next step must arrive at the new tempo");
    // A hit added on a step already passed waits for the next cycle; one
    // added ahead plays in this cycle.
    auto base=simple();base.events={{0,0,1,INFINITY,1}};
    auto behind=base;behind.events.push_back({100,0,1,INFINITY,1});
    auto mix=renderSwap(base,behind,true,150,600);
    check(mix[2*120]==0 && mix[2*350]==0 && mix[2*500]>0 && mix[2*520]>0,"A step added behind the playhead must play from the next cycle");
    auto ahead=base;ahead.events.push_back({300,0,1,INFINITY,1});
    mix=renderSwap(base,ahead,true,150,400);
    check(mix[2*299]==0 && mix[2*320]>0,"A step added ahead of the playhead must play in the current cycle");
    // Unchanged sound keeps sounding across the swap; a changed one fades.
    auto held=simple();held.parts[0].sample.loop=0;held.events={{0,0,1,INFINITY,1}};
    auto louder=held;louder.parts[0].gain=0.5;
    mix=renderSwap(held,louder,true,50,120);
    check(mix[2*49]>0.2 && mix[2*60]>0.1 && mix[2*60]<0.15,"A part with the same sound must keep its voice and take the new level");
    auto other=held;other.parts[0].audio=std::make_shared<esx::WavAudio>(esx::WavAudio{48000,1,std::vector<std::int16_t>(100,-16000)});
    mix=renderSwap(held,other,true,50,300);
    check(largestJump(mix,40,300)<0.02 && mix[2*49]>0.2 && mix[2*200]==0,"A part whose sound changed must fade out its old voice, not jump");
    // Finite playback: a shorter pattern that already ended stops.
    auto shorter=simple();shorter.cycleFrames=100;shorter.lastStep=1;shorter.events={{0,0,1,INFINITY,1}};
    esx::PatternRenderer f(simple(),false);f.render(l.data(),h.data(),250);f.replace(shorter);
    check(f.finished() && f.step()==-1,"Finite playback past the end of the new pattern must finish");
    // prepare() with the playing data shares unchanged audio, so voices can carry on.
    auto d=document();const auto first=esx::PatternPlayback::prepare(d,0);
    auto again=esx::PatternPlayback::prepare(d,0,48000,&first);
    check(again.parts[0].audio==first.parts[0].audio,"Unchanged audio must be shared with the playing data");
    check(esx::PatternPlayback::prepare(d,0).parts[0].audio!=first.parts[0].audio,"Without reuse each preparation decodes its own audio");
    d.replaceWav(0,{48000,1,std::vector<std::int16_t>(4800,-3000)});
    again=esx::PatternPlayback::prepare(d,0,48000,&first);
    check(again.parts[0].audio!=first.parts[0].audio && again.parts[0].audio->pcm.size()==4800,"Replaced audio must not be taken from the playing data");
    bool refused=false;auto bad=simple();bad.events[0].part=-1;try {esx::PatternRenderer::validate(bad);}catch(const std::runtime_error&) {refused=true;}
    check(refused,"validate() must refuse data before it reaches replace()");
}
void rollAndEnvelope() {
    using esx::PartParameter;
    auto d=document();d.setPatternPartParameter(0,0,PartParameter::EgTime,127);d.setPatternPartParameter(0,0,PartParameter::AmpEg,0);
    auto p=esx::PatternPlayback::prepare(d,0);
    check(std::isinf(p.parts[0].egFrames) && !p.parts[0].decay,"Gate with EG Time 127 must let the sample play out");
    // Roll Type 2/3/4: that many evenly spaced hits per step.
    d.setPatternPartParameter(0,0,PartParameter::Roll,1);
    for(int type=0;type<3;++type) {
        d.setPatternParameter(0,esx::PatternParameter::RollType,type);p=esx::PatternPlayback::prepare(d,0);
        const int n=type+2;
        check(int(p.events.size())==2*n && p.events[1].frame==6000./n && p.events[std::size_t(n)].frame==6000 && p.events[1].retrigger,"Roll must play Roll Type hits per step");
    }
    // Swing lengthens the even step and shortens the odd one: rolls follow.
    d.setPatternParameter(0,esx::PatternParameter::RollType,0);d.setPatternParameter(0,esx::PatternParameter::Swing,75);
    d.setPatternPartFlag(0,esx::PatternPartFlag::Swing,0,true);p=esx::PatternPlayback::prepare(d,0);
    check(p.events[1].frame==4500 && p.events[2].frame==9000 && p.events[3].frame==10500,"Roll spacing must follow the swung step lengths");
    d.setPatternPartFlag(0,esx::PatternPartFlag::Swing,0,false);d.setPatternParameter(0,esx::PatternParameter::Swing,50);
    // Keyboard rolls retrigger even with long gates.
    d.setPatternSample(0,9,0);d.editPatternSteps(0,9,{{0,true,60,127}});d.setPatternPartParameter(0,9,PartParameter::Roll,1);
    p=esx::PatternPlayback::prepare(d,0);
    std::vector<esx::PatternPlayback::Event> keys;for(const auto& e:p.events) if(e.part==9) keys.push_back(e);
    check(keys.size()==2 && keys[0].gate==3000 && keys[1].retrigger,"Keyboard roll notes must be cut to the roll interval");
    d.setPatternPartParameter(0,0,PartParameter::Roll,0);
    // Drum parts ignore the loop point (manual p.41); keyboard parts keep it.
    auto raw=d.serialize();be32(raw,0x1b0100+24,24000);auto looped=esx::Document::parse(raw);
    p=esx::PatternPlayback::prepare(looped,0);
    check(!p.parts[0].sample.loop && p.parts[9].sample.loop && *p.parts[9].sample.loop==24000,"Drum parts must play one shot, keyboard parts loop");
    // EG Time mapping and types.
    // Decay rates measured on the ESX-1: 76.3 dB/s at 64, 22 at 96, 1.7 at 126.
    bool rising=true;for(int v=1;v<127;++v) rising&=esx::ampEgSeconds(v)>esx::ampEgSeconds(v-1);
    check(rising && std::abs(esx::ampEgSeconds(0)-0.04)<1e-12 && std::abs(esx::ampEgSeconds(64)-60/76.3)<1e-12 && std::abs(esx::ampEgSeconds(96)-60/22.)<1e-12 &&
          std::abs(esx::ampEgSeconds(126)-60/1.7)<1e-9 && std::abs(esx::ampEgSeconds(60)-60/std::sqrt(103*76.3))<1e-9 && std::isinf(esx::ampEgSeconds(127)),"EG Time curve");
    d.setPatternPartParameter(0,0,PartParameter::EgTime,40);p=esx::PatternPlayback::prepare(d,0);
    check(std::abs(p.parts[0].egFrames-esx::ampEgSeconds(40)*48000)<1e-6 && std::abs(p.parts[0].holdFrames-0.656*48000)<1e-6 && !p.parts[0].decay,"EG Time must set the Gate length of a Drum");
    check(std::isinf(p.parts[9].holdFrames),"A Keyboard on Gate follows its gate, not EG Time");
    // Gate lengths measured on the ESX-1: 16 ms x (EG Time + 1), 127 = no cut.
    check(std::abs(esx::gateEgSeconds(0)-0.016)<1e-12 && std::abs(esx::gateEgSeconds(32)-0.528)<1e-12 && std::abs(esx::gateEgSeconds(64)-1.04)<1e-12 &&
          std::abs(esx::gateEgSeconds(96)-1.552)<1e-12 && std::isinf(esx::gateEgSeconds(127)),"Gate EG Time curve");
    d.setPatternPartParameter(0,0,PartParameter::AmpEg,1);check(esx::PatternPlayback::prepare(d,0).parts[0].decay,"Amp EG 1 is the decay type");
    // Rendering: Gate holds full level, then closes in 2 ms; EG decays to -60 dB.
    auto gate=simple();gate.parts[0].sample.loop=0;gate.parts[0].egFrames=gate.parts[0].holdFrames=200;gate.events={{0,0,1,INFINITY,1}};
    auto mix=render(gate,false,400);
    check(mix[2*100]==mix[2*190] && mix[2*190]>0.2 && mix[2*250]>0 && mix[2*250]<mix[2*190] && mix[2*300]==0 && largestJump(mix,0,400)<0.02,"Gate must hold, then close without a click");
    // EG on a Keyboard: exponential (measured on the ESX-1).
    auto decay=gate;decay.parts[9]=decay.parts[0];decay.parts[0].audio.reset();decay.parts[9].decay=true;decay.events={{0,9,1,INFINITY,1}};mix=render(decay,false,400);
    check(mix[2*50]>mix[2*100] && mix[2*100]>mix[2*150] && std::abs(mix[2*100]/mix[2*50]-std::exp(-6.907755*50/200))<1e-3 && mix[2*199]<0.001 && mix[2*201]==0,"EG must decay exponentially to -60 dB at EG Time");
    // Keyboard on Gate: the gate decides, not EG Time; on EG the note
    // decays past its gate (both measured on the ESX-1).
    auto held=simple();held.parts[9]=held.parts[0];held.parts[0].audio.reset();held.parts[9].sample.loop=0;held.parts[9].egFrames=100;
    held.events={{0,9,1,300,1}};mix=render(held,false,400);
    check(mix[2*250]>0.2 && mix[2*390]==0,"A Keyboard note on Gate lasts its gate");
    held.parts[9].decay=true;held.parts[9].egFrames=2000;mix=render(held,false,400);
    check(mix[2*330]>0.05 && std::abs(mix[2*330]/mix[2*100]-std::exp(-6.907755*230/2000))<1e-3,"A Keyboard note on EG decays past its gate");
    // A Drum on EG: full for a quarter of the Gate time, then a straight
    // fall to zero at it.
    auto drumEg=simple();drumEg.parts[0].sample.loop=0;drumEg.parts[0].decay=true;drumEg.parts[0].holdFrames=400;drumEg.parts[0].egFrames=50;
    drumEg.cycleFrames=1000;drumEg.events={{0,0,1,INFINITY,1}};auto dmix=render(drumEg,false,600);
    check(std::abs(dmix[2*50]-dmix[2*90])<1e-6 && std::abs(dmix[2*200]/dmix[2*50]-2./3.)<1e-3 && std::abs(dmix[2*300]/dmix[2*50]-1./3.)<1e-3 && dmix[2*401]==0,
          "A Drum on EG holds, then falls linearly to zero at the Gate time");
    // Legato keyboard notes don't restart the EG; a new note does.
    auto keys2=simple();keys2.parts[9]=keys2.parts[0];keys2.parts[0].audio.reset();keys2.parts[9].sample.loop=0;keys2.parts[9].decay=true;keys2.parts[9].egFrames=300;
    keys2.events={{0,9,1,200,1},{150,9,1,200,1}};mix=render(keys2,false,400);
    check(mix[2*299]>0 && mix[2*301]==0,"A legato note must not retrigger the EG");
    keys2.events={{0,9,1,100,1},{150,9,1,200,1}};mix=render(keys2,false,400);
    check(mix[2*350]>0,"A separate note restarts the EG");
}
// A one shot of `frames` frames: a sine of `period` frames on the left,
// a constant on the right (stereo only).
esx::PatternPlayback tone(double period,std::size_t frames=4800,int channels=1) {
    esx::PatternPlayback p;p.rate=48000;p.stepFrames=double(frames);p.cycleFrames=double(frames);p.lastStep=1;
    std::vector<std::int16_t> pcm;
    for(std::size_t i=0;i<frames;++i) {pcm.push_back(std::int16_t(std::lround(16000*std::sin(2*M_PI*double(i)/period))));if(channels==2) pcm.push_back(16000);}
    auto& part=p.parts[0];part.audio=std::make_shared<esx::WavAudio>(esx::WavAudio{48000,channels,pcm});
    part.sample.frames=std::uint32_t(frames);part.sample.end=std::uint32_t(frames-1);part.sample.channels=channels;part.gain=1.;part.stereo=channels==2;
    p.events.push_back({0,0,1,INFINITY,1});return p;
}
double rms(const std::vector<float>& mix,std::size_t from,std::size_t to,int channel=0) {
    double sum=0;for(std::size_t i=from;i<to;++i) sum+=double(mix[2*i+channel])*mix[2*i+channel];
    return std::sqrt(sum/double(to-from));
}
void filters() {
    using esx::PartParameter;
    // Coefficients against the ESX-1's measured filter (Chamberlin at 44.1 kHz).
    const auto hz=[](double f) {return 44100/M_PI*std::asin(f/2);};
    check(esx::filterCoefficients(0,0).f==0 && esx::filterCoefficients(64,0).f>esx::filterCoefficients(63,0).f,"Cutoff 0 closes the filter; the frequency rises with Cutoff");
    check(std::abs(hz(esx::filterCoefficients(64,0).f)/2231-1)<0.03 && std::abs(hz(esx::filterCoefficients(32,0).f)/537-1)<0.03,"Cutoff 32 and 64 as measured (537 and 2231 Hz)");
    check(esx::filterCoefficients(116,0).f==esx::filterCoefficients(127,0).f && std::abs(hz(esx::filterCoefficients(127,0).f)/7383-1)<0.03,"From about 115 the frequency stops at 7.4 kHz, as measured");
    check(std::abs(esx::filterCoefficients(16,0).q-1.8)<0.1 && std::abs(esx::filterCoefficients(116,0).q-1.0)<0.05,"Damping at Resonance 0 as measured (1.8 low, 1.0 high)");
    const auto res=esx::filterCoefficients(32,110);
    check(std::abs(res.f/0.131-1)<0.05 && res.q<0.03 && std::abs(20*std::log10(res.gain)+9.7)<0.5,"Resonance 110 raises the frequency, narrows the filter and lowers the input by 9.7 dB, as measured");
    // Reading the part: an open LPF or HPF without EG is skipped.
    auto d=document();auto p=esx::PatternPlayback::prepare(d,0);
    check(p.parts[0].filter==-1,"The default open LPF must leave the sound untouched");
    d.setPatternPartParameter(0,0,PartParameter::Cutoff,60);d.setPatternPartParameter(0,0,PartParameter::Resonance,127);p=esx::PatternPlayback::prepare(d,0);
    check(p.parts[0].filter==0 && p.parts[0].cutoff==60 && p.parts[0].resonance==127,"A closed LPF must be read with its cutoff and resonance");
    d.setPatternPartParameter(0,0,PartParameter::FilterType,1);d.setPatternPartParameter(0,0,PartParameter::Cutoff,0);
    check(esx::PatternPlayback::prepare(d,0).parts[0].filter==1,"Resonance acts on an HPF at 0 (it lowers the input, as measured at 127)");
    d.setPatternPartParameter(0,0,PartParameter::Resonance,0);
    check(esx::PatternPlayback::prepare(d,0).parts[0].filter==-1,"An HPF at 0 without resonance or EG is open");
    d.setPatternPartParameter(0,0,PartParameter::EgIntensity,70);p=esx::PatternPlayback::prepare(d,0);
    check(p.parts[0].filter==1 && p.parts[0].filterEg==6,"EG Int moves an open HPF");
    d.setPatternPartParameter(0,0,PartParameter::EgIntensity,0);d.setPatternPartParameter(0,0,PartParameter::FilterType,3);
    check(esx::PatternPlayback::prepare(d,0).parts[0].filterEg==-63,"EG Int 0 and 1 are both -63 (TABLE6)");
    // Rendering: a 6 kHz sine (8 frames per cycle).
    const double dry=rms(render(tone(8),false,4800),1000,2000);
    auto low=tone(8);low.parts[0].filter=0;low.parts[0].cutoff=20;
    check(rms(render(low,false,4800),1000,2000)<dry*0.01,"A low LPF must remove a 6 kHz tone");
    auto high=low;high.parts[0].filter=1;
    // (A Chamberlin HPF rises slightly toward the top, as on the ESX-1.)
    check(std::abs(rms(render(high,false,4800),1000,2000)/dry-1)<0.05,"A low HPF must pass a 6 kHz tone");
    // The band peaks at its frequency at about 1/q (-1.2 dB here).
    const double at6k=std::sqrt(2*std::sin(M_PI*6000/44100)/7.667e-5);
    auto band=low;band.parts[0].filter=2;band.parts[0].cutoff=at6k;
    check(std::abs(rms(render(band,false,4800),1000,2000)/dry*esx::filterCoefficients(at6k,0).q-1)<0.05,"A BPF must pass its centre frequency at about 1/q");
    band.parts[0].cutoff=20;check(rms(render(band,false,4800),1000,2000)<dry*0.05,"A BPF must remove frequencies far from the centre");
    band.parts[0].filter=3;check(std::abs(rms(render(band,false,4800),1000,2000)/dry-1)<0.02,"BPF+ must keep the dry sound");
    // A stereo part filters each channel: an HPF removes the constant right side.
    auto stereo=tone(8,4800,2);stereo.parts[0].filter=1;stereo.parts[0].cutoff=30;
    auto mix=render(stereo,false,4800);
    check(rms(mix,1000,2000,0)>dry*0.98 && rms(mix,1000,2000,1)<1e-3,"Each stereo channel must be filtered on its own");
    // Filter EG: a closed LPF opened by EG Int +63 closes over EG Time.
    auto eg=low;eg.parts[0].cutoff=0;eg.parts[0].filterEg=63;eg.parts[0].filterEgFrames=4000;
    mix=render(eg,false,4800);
    check(rms(mix,0,150)>dry*0.5 && rms(mix,400,800)<rms(mix,0,400) && rms(mix,3000,3500)<dry*0.01,"The filter EG must open the filter at the trigger and close over EG Time");
    eg.parts[0].filterEg=-63;eg.parts[0].cutoff=127;eg.parts[0].filterEgFrames=esx::filterEgSeconds(127)*48000;
    check(rms(render(eg,false,4800),1000,2000)<dry*0.01,"EG Time 127 must keep the EG offset for a long time");
    // Measured filter EG: a cubic EG Int offset in Cutoff units, falling at
    // the Amp EG's rate; EG Time 127 still falls slowly.
    check(std::abs(esx::filterEgOffset(48)-47.6)<0.5 && std::abs(esx::filterEgOffset(-32)+14.1)<0.3 && std::abs(esx::filterEgOffset(63)-107.8)<1e-9 &&
          esx::filterEgOffset(99)==esx::filterEgOffset(63),"EG Int moves the cutoff by about 107.8 x (EG Int/63)^3");
    check(esx::filterEgSeconds(64)==esx::ampEgSeconds(64) && std::abs(esx::filterEgSeconds(127)-49.34)<0.01,"The filter EG falls at the Amp EG's rate, and slowly at EG Time 127");
    check(std::abs(esx::filterEgSeconds(8)-60./673)<1e-9 && std::abs(esx::filterEgSeconds(31)-esx::ampEgSeconds(32))<0.01 && esx::filterEgSeconds(0)==esx::ampEgSeconds(0) &&
          esx::filterEgSeconds(16)>esx::filterEgSeconds(8),"Below EG Time 32 the filter EG uses its own measured rates");
    {
        auto d=document();
        d.setPatternPartParameter(0,0,esx::PartParameter::EgIntensity,112);
        d.setPatternPartParameter(0,0,esx::PartParameter::EgTime,127);
        const auto p=esx::PatternPlayback::prepare(d,0);
        check(p.parts[0].filterEg==48 && std::abs(p.parts[0].filterEgFrames-esx::filterEgSeconds(127)*48000)<1e-6,"EG Int and EG Time set the part's filter EG");
    }
    // Legato keyboard notes don't restart the filter EG (manual p.49).
    auto keys=tone(8,9600);keys.parts[9]=keys.parts[0];keys.parts[0].audio.reset();
    keys.parts[9].filter=0;keys.parts[9].cutoff=0;keys.parts[9].filterEg=63;keys.parts[9].filterEgFrames=4000;
    // EG Time is shared with the Amp EG (Gate here), so the notes fall within it.
    keys.events={{0,9,1,3000,1},{2000,9,1,1000,1}};
    check(rms(render(keys,false,9600),2000,2150)<dry*0.05,"A legato note must not restart the filter EG");
    keys.events={{0,9,1,1500,1},{2000,9,1,1000,1}};
    check(rms(render(keys,false,9600),2000,2150)>dry*0.5,"A new note restarts the filter EG");
    // A cutoff change while playing reaches the sounding voice without a restart.
    auto open=tone(8);open.parts[0].filter=0;open.parts[0].cutoff=126;
    auto closed=open;closed.parts[0].cutoff=20;closed.parts[0].audio=open.parts[0].audio;
    mix=renderSwap(open,closed,false,2000,4800);
    check(rms(mix,1000,2000)>dry*0.9 && rms(mix,2500,3500)<dry*0.01,"A new cutoff must apply to the sounding voice");
    bool rejected=false;auto bad=tone(8);bad.parts[0].filter=4;try {esx::PatternRenderer::validate(bad);}catch(const std::runtime_error&) {rejected=true;}
    check(rejected,"An unknown filter type must be rejected");
    rejected=false;bad.parts[0].filter=0;bad.parts[0].resonance=-1;try {esx::PatternRenderer::validate(bad);}catch(const std::runtime_error&) {rejected=true;}
    check(rejected,"A resonance outside 0..127 must be rejected");
}
}
int crossings(const std::vector<float>& mix,std::size_t from,std::size_t to) {
    int n=0;for(std::size_t i=from+1;i<to;++i) n+=(mix[2*i-2]<0)!=(mix[2*i]<0);
    return n;
}
void modulationAndGlide() {
    using esx::PartParameter;
    check(std::abs(esx::modulationHz(0)-0.1)<1e-12 && std::abs(esx::modulationHz(127)-30)<1e-9 && esx::modulationSyncNotes(0)==8 && esx::modulationSyncNotes(127)==1./64 &&
        esx::modulationSyncNotes(64)==1./3 && esx::glideSteps(0)==0 && esx::glideSteps(127)==4,"Modulation speed, sync and glide curves");
    auto d=document();
    d.setPatternPartParameter(0,0,PartParameter::ModDepth,100);d.setPatternPartParameter(0,0,PartParameter::ModDest,1);
    d.setPatternPartParameter(0,0,PartParameter::BpmSync,1);d.setPatternPartParameter(0,0,PartParameter::ModSpeed,0);
    auto p=esx::PatternPlayback::prepare(d,0);
    check(p.parts[0].modDepth==36 && p.parts[0].modDest==1 && p.parts[0].filter==0 && std::abs(p.parts[0].modFrames-8*4*24000)<1e-6,
        "Depth, cutoff destination (which needs the filter) and an 8/1 cycle at 120 BPM");
    d.setPatternPartParameter(0,0,PartParameter::BpmSync,0);d.setPatternPartParameter(0,0,PartParameter::ModSpeed,127);
    check(std::abs(esx::PatternPlayback::prepare(d,0).parts[0].modFrames-1600)<1e-6,"Free speed 127 must be 30 Hz");
    d.setPatternSample(0,9,0);d.editPatternSteps(0,9,{{0,true,60,127}});d.setPatternPartParameter(0,9,PartParameter::Glide,127);
    p=esx::PatternPlayback::prepare(d,0);
    check(p.parts[9].glideFrames==24000 && p.parts[0].glideFrames==0,"Glide 127 must last 4 steps, on Keyboard parts only");
    // A constant one shot shows the level; tone() the pitch.
    auto flat=tone(8,4800);flat.parts[0].audio=std::make_shared<esx::WavAudio>(esx::WavAudio{48000,1,std::vector<std::int16_t>(4800,16000)});
    const float full=render(flat,false,4800)[2*1000];
    auto amp=flat;amp.parts[0].modDest=2;amp.parts[0].modType=1;amp.parts[0].modDepth=63;amp.parts[0].modFrames=200;
    auto mix=render(amp,false,4800);
    check(std::abs(mix[2*1050]/full-2)<1e-6 && mix[2*1150]==0 && std::abs(mix[2*1250]/full-2)<1e-6,"A full square LFO on Amp must move the level between twice and silence");
    amp.parts[0].modDepth=-63;mix=render(amp,false,4800);
    check(mix[2*1050]==0 && std::abs(mix[2*1150]/full-2)<1e-6,"Negative depth must invert the LFO");
    amp.parts[0].modType=4;amp.parts[0].modDepth=63;amp.parts[0].modFrames=1000;mix=render(amp,false,4800);
    check(std::abs(mix[2*100]/full-1.9)<0.01 && std::abs(mix[2*500]/full-1.5)<0.01 && mix[2*1200]==full,"The EG on Amp must accent the attack and return to the level");
    amp.parts[0].modDepth=-63;mix=render(amp,false,4800);
    check(std::abs(mix[2*100]/full-0.1)<0.01 && mix[2*1200]==full,"A negative EG on Amp must soften the attack");
    auto pan=amp;pan.parts[0].modDest=3;pan.parts[0].modType=1;pan.parts[0].modDepth=63;pan.parts[0].modFrames=200;mix=render(pan,false,4800);
    check(mix[2*1050]==0 && mix[2*1050+1]>0 && mix[2*1150]>0 && mix[2*1150+1]==0,"A square LFO on Pan must move the sound right, then left");
    auto pitch=flat;pitch.parts[0].modDest=0;pitch.parts[0].modType=4;pitch.parts[0].modDepth=63;pitch.parts[0].modFrames=1000;
    check(render(flat,false,4800)[2*4500]>0 && render(pitch,false,4800)[2*4500]==0,"The EG on Pitch must start an octave up, ending the one shot sooner");
    const double dry=rms(render(tone(8),false,4800),1000,2000);
    auto cut=tone(8);cut.parts[0].filter=0;cut.parts[0].cutoff=64;cut.parts[0].modDest=1;cut.parts[0].modType=1;cut.parts[0].modDepth=63;cut.parts[0].modFrames=2000;
    // The 6 kHz content (frame-to-frame changes), ignoring the slow
    // discharge of the filter state when it closes, as in an analog filter.
    mix=render(cut,false,4800);std::vector<float> change(mix.size(),0);
    for(std::size_t i=2;i<mix.size();++i) change[i]=mix[i]-mix[i-2];
    const double open=rms(change,300,900);
    check(open>dry*0.6 && rms(change,1300,1900)<open*0.01,"A square LFO on Cutoff must open and close the filter");
    // S&H holds a value for each cycle; the stream doesn't depend on the block size.
    auto held=amp;held.parts[0].modType=3;held.parts[0].modDepth=63;held.parts[0].modFrames=200;
    mix=render(held,false,4800);
    bool flatCycles=true,changes=false;
    for(std::size_t c=0;c<20;++c) {for(std::size_t i=c*200+40;i<c*200+190;++i) flatCycles&=mix[2*i]==mix[2*(c*200+40)];changes|=mix[2*(c*200+40)]!=mix[2*40];}
    check(flatCycles && changes,"S&H must hold a random value for each cycle");
    check(mix==render(held,false,4800,64),"S&H must not depend on the block size");
    // Legato notes keep the modulation phase (manual p.48); new notes restart it.
    auto keys=amp;keys.parts[9]=keys.parts[0];keys.parts[0].audio.reset();keys.parts[9].modType=1;keys.parts[9].modDepth=63;keys.parts[9].modFrames=400;
    keys.events={{0,9,1,1000,1},{500,9,1,500,1}};
    check(render(keys,false,4800)[2*650]==0,"A legato note must keep the modulation phase");
    keys.events={{0,9,1,400,1},{500,9,1,500,1}};
    check(render(keys,false,4800)[2*650]>0,"A new note must restart the modulation");
    // Glide: a legato note an octave up slides there over the glide time.
    auto glide=tone(8,9600);glide.parts[9]=glide.parts[0];glide.parts[0].audio.reset();glide.parts[9].glideFrames=1000;
    glide.events={{0,9,1,3000,1},{1000,9,2,2000,1}};
    mix=render(glide,false,3000);
    const int start=crossings(mix,1000,1100),late=crossings(mix,2200,2300);
    check(start<=28 && late>=48,"Glide must slide from the old pitch to the new one");
    glide.parts[9].glideFrames=0;mix=render(glide,false,3000);
    check(crossings(mix,1000,1100)>=48,"Glide Off must change pitch at once on legato notes");
    glide.parts[9].glideFrames=1000;glide.events={{0,9,1,800,1},{1000,9,2,2000,1}};mix=render(glide,false,3000);
    check(crossings(mix,1000,1100)>=48,"A note that isn't legato must not glide");
    bool rejected=false;auto bad=tone(8);bad.parts[0].modType=5;try {esx::PatternRenderer::validate(bad);}catch(const std::runtime_error&) {rejected=true;}
    check(rejected,"An unknown modulation type must be rejected");
    rejected=false;bad.parts[0].modType=0;bad.parts[0].modFrames=0;try {esx::PatternRenderer::validate(bad);}catch(const std::runtime_error&) {rejected=true;}
    check(rejected,"A modulation without a cycle length must be rejected");
}
void motionSequences() {
    using esx::PartParameter;
    const auto op=[](int row,int low){return row*0x20+low;};
    const auto record=[](esx::Document& d,int operation,const std::vector<esx::PatternMotionEdit>& edits) {
        const int slot=d.addPatternMotion(0,operation);check(slot>=0 && d.editPatternMotion(0,slot,edits),"Record a motion sequence");
    };
    const auto partEvents=[](const esx::PatternPlayback& p,int part) {std::vector<esx::PatternPlayback::Event> r;for(const auto& e:p.events) if(e.part==part) r.push_back(e);return r;};
    const auto soundOf=[](const esx::PatternPlayback& p,const esx::PatternPlayback::Event& e)->const esx::PatternPlayback::Part& {return e.sound>=0?p.sounds[std::size_t(e.sound)]:p.parts[std::size_t(e.part)];};
    // TrigHold: each note takes its step's value; steps without a value keep
    // the last recorded one, wrapping around the pattern.
    auto d=document();d.editPatternSteps(0,0,{{2,true},{5,true}});
    record(d,op(0,0x0a),{{1,32},{5,127}});
    d.setPatternPartParameter(0,0,PartParameter::MotionStatus,2);
    auto p=esx::PatternPlayback::prepare(d,0);auto hits=partEvents(p,0);
    const double scale=p.parts[0].levelScale;
    check(hits.size()==4 && std::abs(soundOf(p,hits[0]).gain-scale)<1e-12 && std::abs(soundOf(p,hits[1]).gain-std::pow(32/127.,2)*scale)<1e-12 &&
        std::abs(soundOf(p,hits[2]).gain-std::pow(32/127.,2)*scale)<1e-12 && std::abs(soundOf(p,hits[3]).gain-scale)<1e-12,
        "TrigHold must give each note its step's level, holding the last value and wrapping");
    check(p.sounds.size()<=2 && hits[1].sound==hits[2].sound && p.curves.empty(),"Notes with the same values must share one variant");
    d.setPatternPartParameter(0,0,PartParameter::MotionStatus,0);
    check(esx::PatternPlayback::prepare(d,0).sounds.empty(),"Motion Off must play the knob values");
    // Smooth: continuous parameters become a curve, switches stay per note.
    d.setPatternPartParameter(0,0,PartParameter::MotionStatus,1);p=esx::PatternPlayback::prepare(d,0);
    check(p.curves.size()==1 && p.curves[0].part==0 && p.curves[0].parameter==PartParameter::Level && p.curves[0].values[0]==127 && p.curves[0].values[1]==32 && p.sounds.empty(),
        "Smooth must turn a level motion into a curve");
    record(d,op(0,0x0f),{{0,0},{1,127}});p=esx::PatternPlayback::prepare(d,0);hits=partEvents(p,0);
    check(!soundOf(p,hits[0]).reverse && soundOf(p,hits[1]).reverse,"Switches like Reverse must stay per note even with Smooth (manual p.69)");
    // Smooth level heard inside a note: from 127 at step 0 down to 32 at step 1.
    auto smooth=document();smooth.editPatternSteps(0,0,{{1,false},{16,false}});smooth.setPatternPartParameter(0,0,PartParameter::Level,127);
    const auto plain=render(esx::PatternPlayback::prepare(smooth,0),false,12000);
    record(smooth,op(0,0x0a),{{0,127},{1,32},{2,32}});
    auto moving=render(esx::PatternPlayback::prepare(smooth,0),false,12000);
    check(std::abs(moving[2*3000]/plain[2*3000]-std::pow((127+32)/2./127,2))<0.01 && std::abs(moving[2*8000]/plain[2*8000]-std::pow(32./127,2))<0.01,
        "Smooth must move the level while the note sounds");
    // Cutoff curves need the filter even when the knob leaves it open.
    record(smooth,op(0,0x06),{{0,0}});
    check(esx::PatternPlayback::prepare(smooth,0).parts[0].filter==0,"A Smooth cutoff motion must keep the filter running");
    // Roll and start point per note.
    auto rolls=document();record(rolls,op(0,0x0e),{{0,127},{1,0}});record(rolls,op(0,0x09),{{0,0},{1,127}});
    rolls.setPatternPartParameter(0,0,PartParameter::MotionStatus,2);
    p=esx::PatternPlayback::prepare(rolls,0);hits=partEvents(p,0);
    check(hits.size()==3 && hits[0].retrigger && hits[1].retrigger && !hits[2].retrigger,"Roll must follow the motion per step");
    check(soundOf(p,hits[2]).sample.start==47999 && soundOf(p,hits[0]).sample.start==0,"Start point must follow the motion per step");
    // Pitch curve on a drum: two octaves up ends the one shot sooner.
    auto pitch=document();pitch.editPatternSteps(0,0,{{1,false},{16,false}});
    check(render(esx::PatternPlayback::prepare(pitch,0),false,30000)[2*20000]>0,"Without motion the one shot lasts a second");
    record(pitch,op(0,0x04),{{0,127}});
    p=esx::PatternPlayback::prepare(pitch,0);
    check(p.curves.size()==1 && render(p,false,30000)[2*20000]==0,"A Smooth pitch motion must change the playback rate");
    // Accent level motion (always TrigHold).
    auto accent=document();accent.setPatternPartFlag(0,esx::PatternPartFlag::Accent,0,true);accent.setPatternPartParameter(0,15,PartParameter::Level,0);accent.editPatternSteps(0,15,{{0,false},{1,false}});
    record(accent,0x1e0,{{0,0},{1,127}});accent.setPatternPartParameter(0,15,PartParameter::MotionStatus,2);
    hits=partEvents(esx::PatternPlayback::prepare(accent,0),0);
    check(hits[0].gain==1 && hits[1].gain==esx::accentGain(127,false),"The Accent level motion must set the accent per step");
    // Effect motions wait for the effects.
    auto fx=document();record(fx,0x1e5,{{0,10}});p=esx::PatternPlayback::prepare(fx,0);
    check(p.sounds.empty() && p.curves.empty(),"Effect motions must not change the parts");
    // Live replacement with variants and curves keeps the stream identical.
    p=esx::PatternPlayback::prepare(d,0);const auto still=render(p,true,30000);
    check(renderSwap(p,p,true,9000,30000)==still,"Replacing motion data with the same data must not alter the stream");
    bool rejected=false;auto bad=p;bad.curves[0].values[3]=200;try {esx::PatternRenderer::validate(bad);}catch(const std::runtime_error&) {rejected=true;}
    check(rejected,"A curve value out of range must be rejected");
    rejected=false;bad=p;bad.events[0].sound=int(bad.sounds.size());try {esx::PatternRenderer::validate(bad);}catch(const std::runtime_error&) {rejected=true;}
    check(rejected,"An event naming a missing variant must be rejected");
}
void effects() {
    using esx::PartParameter;using esx::EffectParameter;
    check(esx::effectDelayNotes(0)==1./64 && esx::effectDelayNotes(127)==1 && esx::effectDelayNotes(28)==1./16,"Delay divisions 1/64..1/1");
    // Reading: sends, the 3/4 output, the chain and effect motion.
    auto d=document();auto p=esx::PatternPlayback::prepare(d,0);
    check(p.parts[0].fxSend==-1 && std::none_of(p.effects.begin(),p.effects.end(),[](const auto& e){return e.active;}),"Without sends no effect runs");
    d.setPatternPartParameter(0,0,PartParameter::FxSend,1);d.setPatternPartParameter(0,0,PartParameter::FxSelect,1);
    d.setPatternEffectParameter(0,1,EffectParameter::Type,esx::EffectBpmDelay);
    p=esx::PatternPlayback::prepare(d,0);
    check(p.parts[0].fxSend==1 && !p.effects[0].active && p.effects[1].active && !p.effects[2].active && p.effects[1].type==esx::EffectBpmDelay,"FX Send and FX Select choose the effect");
    d.setPatternParameter(0,esx::PatternParameter::FxChain,2);
    check(esx::PatternPlayback::prepare(d,0).effects[2].active,"The chain 2>3 feeds FX3");
    d.setPatternPartFlag(0,esx::PatternPartFlag::OutputLR,0,false);
    check(esx::PatternPlayback::prepare(d,0).parts[0].fxSend==-1,"Parts on the 3/4 output skip the effects (manual p.48)");
    d.setPatternPartFlag(0,esx::PatternPartFlag::OutputLR,0,true);
    const int slot=d.addPatternMotion(0,0x1e4+4*1+2);check(slot>=0 && d.editPatternMotion(0,slot,{{0,10},{1,90}}),"Record FX2 Edit 2");
    p=esx::PatternPlayback::prepare(d,0);
    check(p.effects[1].motion[1] && !p.effects[1].motion[0] && p.effects[1].curves[1][0]==10 && p.effects[1].curves[1][1]==90,"FX motion becomes a curve");
    // Rendering: a 100-frame hit, hard left, into FX1; delays of 200 frames.
    auto base=simple();base.lastStep=16;base.stepFrames=250;base.cycleFrames=4000;base.wholeFrames=3200;base.parts[0].pan=-1;base.parts[0].fxSend=0;
    auto& fx=base.effects[0];fx.active=true;fx.type=esx::EffectBpmDelay;fx.edit1=28;fx.edit2=127;
    auto mix=render(base,false,1000);
    check(mix[2*50]>0 && mix[2*50+1]==0 && mix[2*250]==0 && mix[2*250+1]>0 && mix[2*450]>0 && mix[2*450+1]==0 && std::abs(mix[2*450]/mix[2*250+1]-0.75)<1e-3,
        "BPM Sync Delay echoes cross between the sides with feedback");
    check(mix==render(base,false,1000,64),"Effects must not depend on the block size");
    auto off=base;off.effects[0].edit2=0;
    check(render(off,false,1000)==render([&]{auto dry=base;dry.parts[0].fxSend=-1;return dry;}(),false,1000),"Depth 0 leaves only the direct sound");
    auto mod=base;mod.effects[0].type=esx::EffectModDelay;mix=render(mod,false,1000);
    check(mix[2*250]>0 && mix[2*250+1]>0 && mix[2*350]==0,"Mod Delay echoes the mono mix after the delay time");
    auto verb=base;verb.effects[0].type=esx::EffectReverb;verb.effects[0].edit1=100;verb.effects[0].edit2=127;mix=render(verb,false,4000);
    check(rms(mix,2000,3000)>1e-4 && rms(mix,2000,3000,1)>1e-4,"Reverb leaves a tail on both sides");
    verb.effects[0].edit2=0;mix=render(verb,false,4000);
    check(rms(mix,2000,3000)==0,"Reverb Level 0 adds nothing");
    // Compressor: a long hit at -12 dB comes down with Sens 127; Sens 0 is neutral.
    auto comp=tone(8,4800);comp.parts[0].audio=std::make_shared<esx::WavAudio>(esx::WavAudio{48000,1,std::vector<std::int16_t>(4800,16000)});comp.parts[0].fxSend=0;
    auto& c=comp.effects[0];c.active=true;c.type=esx::EffectCompressor;c.edit1=0;c.edit2=0;
    const auto dry=render([&]{auto x=comp;x.parts[0].fxSend=-1;return x;}(),false,4800);
    check(render(comp,false,4800)==dry,"Compressor Sens 0 leaves the sound unchanged");
    c.edit1=127;mix=render(comp,false,4800);
    check(mix[2*3000]<dry[2*3000]*0.5 && mix[2*3000]>dry[2*3000]*0.1,"Compressor Sens 127 reduces a loud sound");
    // Phaser: Depth 0 is neutral, Depth 127 changes a 6 kHz tone.
    auto phase=tone(8);phase.parts[0].fxSend=0;phase.effects[0]={esx::EffectPhaser,64,0,{},{},true};
    const auto plain=render([&]{auto x=phase;x.parts[0].fxSend=-1;return x;}(),false,4800);
    check(render(phase,false,4800)==plain,"Phaser Depth 0 leaves the sound unchanged");
    phase.effects[0].edit2=127;check(std::abs(rms(render(phase,false,4800),1000,2000)-rms(plain,1000,2000))>rms(plain,1000,2000)*0.05,"Phaser Depth 127 changes the sound");
    // Chain: FX1 (a neutral Reverb) feeds the FX2 delay only with 1>2.
    auto chain=base;chain.effects[0]={esx::EffectReverb,0,0,{},{},true};chain.effects[1]={esx::EffectBpmDelay,28,127,{},{},true};
    check(render(chain,false,1000)[2*250+1]==0,"Without the chain FX2 gets nothing");
    chain.chain=1;check(render(chain,false,1000)[2*250+1]>0,"With 1>2 FX1's output goes through FX2");
    // Motion curve on Depth: 0 at the hit, 127 from step 2.
    auto moving=base;moving.effects[0].motion[1]=true;moving.effects[0].curves[1].fill(127);moving.effects[0].curves[1][0]=0;moving.effects[0].curves[1][1]=0;
    mix=render(moving,false,1000);
    check(mix[2*280+1]>0 && mix[2*280+1]<render(base,false,1000)[2*280+1]*0.3,"FX Edit motion must move the effect over time");
    // Live replacement keeps delay tails; invalid effects are rejected.
    check(renderSwap(base,base,true,230,1000)==render(base,true,1000),"Replacing with the same data must keep the effect state");
    bool rejected=false;auto bad=base;bad.effects[0].type=16;try {esx::PatternRenderer::validate(bad);}catch(const std::runtime_error&) {rejected=true;}
    check(rejected,"An unknown effect type must be rejected");
    rejected=false;bad=base;bad.chain=4;try {esx::PatternRenderer::validate(bad);}catch(const std::runtime_error&) {rejected=true;}
    check(rejected,"An unknown chain must be rejected");
}
void moreEffects() {
    // A part sent to FX1 with the given effect; the second hit shows the dry sound.
    const auto with=[](esx::PatternPlayback p,int type,double edit1,double edit2) {p.parts[0].fxSend=0;p.effects[0]={type,edit1,edit2,{},{},true};return p;};
    const auto dryOf=[](esx::PatternPlayback p) {p.parts[0].fxSend=-1;return p;};
    auto hit=simple();hit.lastStep=16;hit.stepFrames=250;hit.cycleFrames=4000;hit.wholeFrames=3200;hit.parts[0].pan=-1;
    auto mix=render(with(hit,esx::EffectShortDelay,29,127),false,1000);
    check(mix[2*150+1]==0 && mix[2*250+1]>0,"Short Delay: Time 29 echoes after about 200 frames on the other side");
    auto flat=tone(8,4800);flat.parts[0].audio=std::make_shared<esx::WavAudio>(esx::WavAudio{48000,1,std::vector<std::int16_t>(4800,16000)});
    flat.stepFrames=250;flat.cycleFrames=4800;
    const auto sine=tone(8);const auto sineDry=render(sine,false,4800),flatDry=render(flat,false,4800);
    // Grain Shifter: Speed 60 samples every step (250 frames) and repeats a 95-frame grain.
    auto ramp=tone(4800,4800);ramp.stepFrames=250;
    mix=render(with(ramp,esx::EffectGrainShifter,60,127),false,4800);
    check(std::abs(esx::grainShifterSteps(0)-128)<1e-12 && std::abs(esx::grainShifterSteps(60)-1)<1e-12 && std::abs(esx::grainShifterSteps(84)-0.9)<1e-12 && std::abs(esx::grainShifterSteps(127)-0.1)<1e-12,
        "Grain Shifter intervals from the manual's table");
    check(mix[2*1010]==mix[2*1105] && mix[2*1010]!=mix[2*1060],"Grain Shifter repeats its grain until the next sampling");
    check(render(with(ramp,esx::EffectGrainShifter,60,0),false,4800)==render(ramp,false,4800),"Grain Shifter Balance 0 is the direct sound");
    // Chorus/flanger changes a tone; Ring Mod with Balance 0 is neutral and at 127 flips a constant.
    check(rms(render(with(sine,esx::EffectChorusFlanger,40,100),false,4800),1000,2000)!=rms(sineDry,1000,2000),"Chorus/Flanger changes the sound");
    check(render(with(flat,esx::EffectRingMod,0,0),false,4800)==flatDry,"Ring Mod Balance 0 is the direct sound");
    mix=render(with(flat,esx::EffectRingMod,0,127),false,4800);
    check(mix[2*600]>0 && mix[2*1800]<0,"Ring Mod at 20 Hz turns a constant into a 20 Hz wave");
    // Talking Mod: a 1 kHz tone is near the second formant of [a], far from [i]'s.
    const auto khz=tone(48);
    check(rms(render(with(khz,esx::EffectTalkingMod,0,64),false,4800),2000,3000)>2*rms(render(with(khz,esx::EffectTalkingMod,64,64),false,4800),2000,3000),
        "Talking Mod formants follow the vowel");
    // Pitch Shifter: +1200 cents doubles the frequency of a 1 kHz tone.
    mix=render(with(khz,esx::EffectPitchShifter,95.5,127),false,4800);
    const double ratio=double(crossings(mix,2000,3000))/crossings(render(khz,false,4800),2000,3000);
    check(ratio>1.8 && ratio<2.2,"Pitch Shifter +1200 cents must double the frequency");
    check(render(with(khz,esx::EffectPitchShifter,64,0),false,4800)==render(khz,false,4800),"Pitch Shifter Balance 0 is the direct sound");
    // Distortion: bounded, mono, Level 0 silent.
    mix=render(with(sine,esx::EffectDistortion,127,127),false,4800);
    check(std::all_of(mix.begin(),mix.end(),[](float v){return std::abs(v)<=0.5f;}) && mix[2*1000]==mix[2*1000+1] && rms(mix,1000,2000)>0.3,"Distortion saturates within half scale, in mono");
    check(rms(render(with(sine,esx::EffectDistortion,127,0),false,4800),0,4800)==0,"Distortion Level 0 is silent");
    // Decimator: neutral settings within 16-bit rounding; 1 bit silences a quiet sound.
    mix=render(with(sine,esx::EffectDecimator,0,0),false,4800);
    bool close=true;for(std::size_t i=0;i<mix.size();++i) close&=std::abs(mix[i]-sineDry[i])<2e-5;
    check(close,"Decimator at 0/0 keeps the sound within 16-bit rounding");
    check(rms(render(with(flat,esx::EffectDecimator,0,127),false,4800),0,4800)==0,"Decimator at 1 bit silences a quiet sound (manual p.55)");
    // EQ: flat at 64/64; -63 low gain is -15 dB on a constant; +63 high gain boosts 6 kHz.
    mix=render(with(sine,esx::EffectEq,64,64),false,4800);
    close=true;for(std::size_t i=0;i<mix.size();++i) close&=std::abs(mix[i]-sineDry[i])<1e-9;
    check(close,"EQ at 64/64 is flat");
    mix=render(with(flat,esx::EffectEq,1,64),false,4800);
    check(std::abs(mix[2*4000]/flatDry[2*4000]-std::pow(10.,-15./20.))<0.01,"EQ low gain -63 must cut a constant by 15 dB");
    check(rms(render(with(sine,esx::EffectEq,64,127),false,4800),1000,2000)>2*rms(sineDry,1000,2000),"EQ high gain +63 must boost 6 kHz");
    // LPF and HPF effects.
    check(rms(render(with(sine,esx::EffectLpf,30,0),false,4800),1000,2000)<rms(sineDry,1000,2000)*0.01,"The LPF effect removes 6 kHz at a low cutoff");
    check(rms(render(with(flat,esx::EffectHpf,100,0),false,4800),3000,4000)<1e-4,"The HPF effect removes a constant");
}
void valveForce() {
    // The curve: 0 untouched, small sounds up to twice as loud, peaks bounded, monotonic.
    double l=0.3,r=-0.3;esx::valveForceCurve(0,l,r);check(l==0.3 && r==-0.3,"Tube gain 0 leaves the sound untouched");
    l=0.001;r=-0.001;esx::valveForceCurve(1,l,r);check(std::abs(l/0.001-2)<0.05 && std::abs(r/-0.001-2)<0.05,"Full tube gain doubles small sounds");
    bool bounded=true,rising=true;double previous=-10;
    for(double x=-1;x<=1;x+=0.01) {double a=x,b=x;esx::valveForceCurve(1,a,b);bounded&=std::abs(a)<0.5;rising&=a>previous;previous=a;}
    check(bounded && rising,"Full tube gain rounds off peaks and keeps the waveform's order");
    // Reading: the 3/4 output skips it.
    auto d=document();d.setPatternPartFlag(0,esx::PatternPartFlag::OutputLR,0,false);
    check(esx::PatternPlayback::prepare(d,0).parts[0].individual,"Parts on the 3/4 output are marked");
    // Rendering: a quiet 100 Hz tone gets louder; a 3/4 part doesn't change.
    auto quiet=tone(480,9600);quiet.parts[0].gain=0.1;
    const auto dry=render(quiet,false,9600);
    auto tube=quiet;tube.tubeGain=1;
    check(rms(render(tube,false,9600),4800,9600)>1.7*rms(dry,4800,9600),"Tube gain must make a quiet sound louder");
    auto individual=tube;individual.parts[0].individual=true;
    check(render(individual,false,9600)==dry,"The 3/4 output must skip Valve Force (manual p.42)");
    // Turning the knob while playing glides without a click.
    auto mix=renderSwap(quiet,tube,false,3000,9600);
    check(largestJump(mix,2990,3100)<0.01 && rms(mix,6000,9600)>1.7*rms(dry,6000,9600),"The tube gain must glide to its new value");
    bool rejected=false;auto bad=quiet;bad.tubeGain=2;try {esx::PatternRenderer::validate(bad);}catch(const std::runtime_error&) {rejected=true;}
    check(rejected,"A tube gain above 1 must be rejected");
}
void stretchParts() {
    // Preparation: Stretch Step sixteenths at the pattern tempo cover the
    // sample, whatever its own rate (1 s of audio over 4 sixteenths of 0.125 s).
    auto d=document();
    std::size_t mono=0,stereo=0;
    for(std::size_t i=0;i<d.samples().size();++i) (d.samples()[i].number==0?mono:stereo)=i;
    check(d.setSampleStretch(mono,4) && d.setPatternSample(0,11,0),"Assign a stretch sample to Stretch 1");
    d.editPatternSteps(0,11,{{0,true},{8,true}});
    auto p=esx::PatternPlayback::prepare(d,0);
    check(p.parts[11].audio && p.parts[11].stretch==2 && !p.parts[11].sample.loop && p.parts[0].stretch==0,"Stretch 1 must play its sample over 4 sixteenths at 120 BPM");
    check(std::count_if(p.events.begin(),p.events.end(),[](const auto& e){return e.part==11 && e.pitch==1 && std::isinf(e.gate);})==2,"Stretch steps play like drum steps");
    d.setPatternTempo(0,600);
    check(esx::PatternPlayback::prepare(d,0).parts[11].stretch==1,"At the sample's own tempo the stretch speed is 1");
    check(d.setSampleStretch(mono,0),"Turn the sample's Stretch Step off");
    check(!esx::PatternPlayback::prepare(d,0).parts[11].audio,"A sample without Stretch Step must not play on a Stretch part");
    // A stereo stretch sample plays on Stretch 1 and silences Stretch 2 (manual p.31).
    check(d.setSampleStretch(mono,4) && d.setSampleStretch(stereo,8) && d.setPatternSample(0,12,0) && d.setPatternSample(0,11,256),"Stereo stretch sample on Stretch 1");
    d.editPatternSteps(0,12,{{0,true}});
    p=esx::PatternPlayback::prepare(d,0);
    check(p.parts[11].stereo && !p.parts[12].audio && std::abs(p.parts[11].stretch-24000./(8*12000.))<1e-12,"A stereo stretch sample uses Stretch 1 and 2");
    // Rendering. Equal speeds: exactly the unstretched sound.
    auto plain=tone(100,48000);
    const auto dry=render(plain,false,48000);
    auto same=plain;same.parts[0].stretch=1;
    const auto unchanged=render(same,false,48000);
    double difference=0;for(std::size_t i=0;i<dry.size();++i) difference=std::max(difference,double(std::abs(dry[i]-unchanged[i])));
    check(difference<1e-6,"Stretch speed 1 at the original pitch must play the sample unchanged");
    const double level=rms(dry,2000,40000);
    // Faster tempo: half the length, same pitch, steady level.
    auto fast=plain;fast.parts[0].stretch=2;
    auto mix=render(fast,false,48000);
    check(rms(mix,22000,23000)>0.9*level && rms(mix,24100,26000)==0,"Stretch speed 2 must last half as long");
    check(std::abs(crossings(mix,2000,22000)-400)<=4,"Stretch speed 2 must keep the pitch");
    // Slower tempo: twice the length, same pitch, no beating between grains.
    auto slow=tone(100,48000);slow.stepFrames=slow.cycleFrames=100000;slow.parts[0].stretch=0.5;
    mix=render(slow,false,100000);
    check(rms(mix,94000,95000)>0.9*level && rms(mix,96100,98000)==0,"Stretch speed 0.5 must last twice as long");
    check(std::abs(crossings(mix,2000,92000)-1800)<=6,"Stretch speed 0.5 must keep the pitch");
    bool steady=true;for(std::size_t from=2000;from<92000;from+=1000) steady&=std::abs(rms(mix,from,from+1000)/level-1)<0.05;
    check(steady,"Aligned grains must keep a stretched tone at a steady level");
    auto odd=slow;odd.parts[0].stretch=0.7;mix=render(odd,false,100000);
    steady=true;for(std::size_t from=2000;from<66000;from+=1000) steady&=std::abs(rms(mix,from,from+1000)/level-1)<0.05;
    check(steady && std::abs(crossings(mix,2000,66000)-1280)<=6,"Any stretch speed keeps level and pitch");
    // Pitch changes the pitch, not the length.
    auto high=plain;high.parts[0].stretch=1;high.parts[0].pitch=2;
    mix=render(high,false,48000);
    check(rms(mix,46000,47000)>0.9*level && std::abs(crossings(mix,2000,46000)-1760)<=8,"Pitch on a Stretch part must not change its length");
    check(rms(render(high,false,48000),2000,46000)>0.95*level,"A pitched stretch keeps its level");
    // Reverse plays from the end for the same stretched length.
    auto back=fast;back.parts[0].reverse=true;
    mix=render(back,false,48000);
    check(rms(mix,22000,23000)>0.9*level && rms(mix,24100,26000)==0,"Reverse stretch must last the same time");
    // A stereo stretch keeps its channels apart.
    auto wide=tone(100,48000,2);wide.parts[0].stretch=0.8;wide.stepFrames=wide.cycleFrames=60000;
    mix=render(wide,false,60000);
    check(std::abs(rms(mix,2000,58000,1)-16000/32768.*0.5*std::sqrt(0.5))<0.01 && std::abs(rms(mix,2000,58000)/level-1)<0.05,"A stereo stretch must keep both channels");
    for(double bad:{-1.,std::nan("")}) {
        bool rejected=false;auto wrong=plain;wrong.parts[0].stretch=bad;
        try {esx::PatternRenderer::validate(wrong);}catch(const std::runtime_error&) {rejected=true;}
        check(rejected,"An invalid stretch speed must be rejected");
    }
}
int main(int argc,char** argv) {
    try {
        preparation();tuning();measuredMixer();mixing();slices();slicePart();liveUpdates();rollAndEnvelope();filters();modulationAndGlide();motionSequences();effects();moreEffects();valveForce();stretchParts();
        bool invalid=false;try {auto bad=simple();bad.events[0].part=esx::patternPlaybackParts;esx::PatternRenderer r(bad);}catch(const std::runtime_error&) {invalid=true;}
        check(invalid,"Invalid prepared events must be rejected before reaching the audio callback");
        if(argc==4) {
            auto d=esx::Document::load(std::filesystem::u8path(argv[1]));
            for(std::size_t i=0;i<d.patterns().size();++i) esx::PatternPlayback::prepare(d,i);
            auto p=esx::PatternPlayback::prepare(d,std::stoul(argv[2]));
            auto audio=render(p,true,std::size_t(std::ceil(p.cycleFrames*2)));
            esx::WavAudio wav;wav.rate=p.rate;wav.channels=2;for(float v:audio) wav.pcm.push_back(std::int16_t(std::lround(v*32767)));
            const auto bytes=wav.encode();std::ofstream out(std::filesystem::u8path(argv[3]),std::ios::binary);out.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
            if(!out) throw std::runtime_error("Failed to save rendered fixture preview");
            std::cout<<"Prepared all 256 factory patterns; rendered two cycles to "<<argv[3]<<'\n';
        }
        std::cout<<checks<<" playback checks passed\n";return 0;
    } catch(const std::exception& e) {std::cerr<<"After "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
}
