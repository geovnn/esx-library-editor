#include "song_playback.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <new>
#include <stdexcept>

namespace {bool countMemory=false;std::size_t allocations=0,deallocations=0;}
void* operator new(std::size_t size) {if(countMemory) ++allocations;if(auto* p=std::malloc(size?size:1)) return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept {if(countMemory && p) ++deallocations;std::free(p);}
void* operator new[](std::size_t size) {return ::operator new(size);}
void operator delete[](void* p) noexcept {::operator delete(p);}
namespace {
int checks=0;
void check(bool value,const char* why) {++checks;if(!value) throw std::runtime_error(why);}
template<class F> void reject(F action,const char* why) {bool failed=false;try {action();}catch(const std::runtime_error&){failed=true;}check(failed,why);}
void be16(std::vector<std::uint8_t>& b,std::size_t at,unsigned value) {b.at(at)=value>>8;b.at(at+1)=value&255;}
using Event=std::array<std::uint8_t,8>;
Event control(int pos,int step,int op,int value,int word=0) {return {std::uint8_t(pos),std::uint8_t(step),std::uint8_t(op>>8),std::uint8_t(op),0,std::uint8_t(value),std::uint8_t(word>>8),std::uint8_t(word)};}
esx::Document recorded(esx::Document doc,const std::vector<Event>& events) {
    auto bytes=doc.serialize();be16(bytes,0x13000e,unsigned(events.size()));
    for(std::size_t i=0;i<events.size();++i) std::copy(events[i].begin(),events[i].end(),bytes.begin()+0x138400+i*8);
    return esx::Document::parse(std::move(bytes));
}
esx::Document document() {
    static const auto baseline=[] {
    auto doc=esx::Document::blank(esx::LibraryFormat::Esx1);
    doc.importWav({8000,1,std::vector<std::int16_t>(32000,12000)},"TONE",0);
    doc.setPatternSample(0,0,0);doc.setPatternSample(0,9,0);
    doc.setPatternPartParameter(0,9,esx::PartParameter::Level,127);doc.setPatternPartParameter(0,9,esx::PartParameter::EgTime,127);
    doc.editPatternSteps(0,0,{{0,true},{1,true},{15,true}});doc.editPatternSteps(0,9,{{0,true,60,3},{3,true,67,3}});
    doc.pastePattern(1,doc.copyPattern(0));doc.setPatternTempo(1,2400);
    doc.setPatternParameter(1,esx::PatternParameter::Length,2);doc.setPatternParameter(1,esx::PatternParameter::LastStep,8);
    doc.insertSongPosition(0,1,{0,12});doc.insertSongPosition(0,2,{1,-12});doc.setSongTempo(0,1000);
    doc.markSaved();return doc;
    }();
    return baseline;
}
std::vector<float> render(esx::SongPlayback data,bool loop,std::size_t frames,std::size_t block) {
    esx::SongRenderer renderer(std::move(data),loop);std::vector<float> result(frames*2),left(block),right(block);
    for(std::size_t at=0;at<frames;at+=block) {
        const auto size=std::min(block,frames-at);renderer.render(left.data(),right.data(),size);
        for(std::size_t i=0;i<size;++i) {result[(at+i)*2]=left[i];result[(at+i)*2+1]=right[i];}
    }
    return result;
}
void preparation() {
    auto doc=document();const auto bytes=doc.serialize();const auto depth=doc.undoDepth();auto data=esx::SongPlayback::prepare(doc,0,8000);
    check(data.positions.size()==3 && data.positions[0].next==1 && data.positions.back().next==-1,"Song positions and terminal link");
    check(data.frames==40000 && data.positions[0].frames==16000 && data.positions[2].frames==8000,"Unlocked tempo follows each pattern with Length and Last step");
    const auto& a=*data.positions[0].segments[0].audio;const auto& b=*data.positions[1].segments[0].audio;const auto& c=*data.positions[2].segments[0].audio;
    check(a.parts[9].pitch==1 && b.parts[9].pitch==2 && c.parts[9].pitch==0.5,"Note Offset transposes Keyboard by semitones");
    check(a.parts[0].pitch==b.parts[0].pitch && b.parts[0].pitch==c.parts[0].pitch,"Drum pitch unaffected by Note Offset");
    check(a.parts[0].audio==b.parts[0].audio && a.parts[0].audio==c.parts[9].audio,"Snapshots share decoded PCM across parts, tempos and positions");
    check(doc.serialize()==bytes && !doc.isModified() && doc.undoDepth()==depth,"Preparation never edits source bytes, history or save point");
    doc.setSongPosition(0,1,{0,0});data=esx::SongPlayback::prepare(doc,0,8000);
    check(data.positions[0].segments[0].audio==data.positions[1].segments[0].audio,"Identical repeated patterns share their prepared snapshot");
    doc.setSongParameter(0,esx::SongParameter::TempoLock,1);data=esx::SongPlayback::prepare(doc,0,8000);
    check(data.frames==57600 && data.positions[2].frames==19200,"Tempo lock uses song BPM across different pattern tempos");
    doc.setPatternParameter(1,esx::PatternParameter::Beat,2);data=esx::SongPlayback::prepare(doc,0,8000);
    check(data.positions[2].segments[0].audio->lastStep==12 && std::abs(data.positions[2].segments[0].audio->stepFrames-1600)<1e-8,"Triplet beat participates in Song timing");
    reject([&]{esx::SongPlayback::prepare(doc,-1);},"Negative Song rejected");reject([&]{esx::SongPlayback::prepare(doc,64);},"Missing Song rejected");
    reject([&]{esx::SongPlayback::prepare(doc,0,1);},"Invalid device rate rejected");reject([&]{esx::SongPlayback::prepare(doc,0,8000,2);},"Invalid Tube gain rejected");
}
void tempoAndMute() {
    auto doc=recorded(document(),{control(0,4,0x203,0,240*128),control(0,8,0x1f7,0,1)});
    auto data=esx::SongPlayback::prepare(doc,0,8000);
    check(data.positions[0].segments.size()==3 && data.positions[0].frames==10000,"Tempo events split positions and integrate their new timing");
    check(data.positions[1].frames==8000 && data.positions[1].segments[0].audio->parts[0].audio==nullptr,"Same-pattern position retains recorded tempo and mute");
    check(data.positions[2].segments[0].audio->parts[0].audio!=nullptr,"Different pattern restores its mute status with Mute hold off");
    doc.setSongParameter(0,esx::SongParameter::MuteHold,1);data=esx::SongPlayback::prepare(doc,0,8000);
    check(!data.positions[2].segments[0].audio->parts[0].audio,"Mute hold retains event mute across different patterns");
    doc.setSongParameter(0,esx::SongParameter::TempoLock,1);data=esx::SongPlayback::prepare(doc,0,8000);
    check(data.positions[0].frames==10800 && data.positions[2].frames==8000,"Tempo events update locked Song tempo and persist across patterns");
    doc=recorded(document(),{control(0,0,0x1f7,0,0xfdff)});data=esx::SongPlayback::prepare(doc,0,8000);
    check(!data.positions[0].segments[0].audio->parts[0].audio && data.positions[0].segments[0].audio->parts[9].audio,"Recorded Solo uses inverted status bits");
    doc=document();doc.setPatternPartFlag(1,esx::PatternPartFlag::Mute,0,true);doc.setSongParameter(0,esx::SongParameter::MuteHold,1);data=esx::SongPlayback::prepare(doc,0,8000);
    check(data.positions[2].segments[0].audio->parts[0].audio!=nullptr,"Mute hold starts with first pattern's mute state");
}
void controlsAndNotes() {
    auto doc=recorded(document(),{control(0,8,0x00a,0),control(0,8,0x1e4,8),control(0,8,0x1e5,53),control(0,8,0x017,127),control(0,8,0x1f5,96)});
    auto data=esx::SongPlayback::prepare(doc,0,8000);
    const auto& changed=*data.positions[0].segments[1].audio;
    check(changed.parts[0].gain==0 && changed.effects[0].type==1 && changed.effects[0].edit1==53 && changed.chain==3,"Recorded part controls, effect type/edits and FX Chain applied together");
    check(data.positions[1].segments[0].audio->parts[0].gain==0 && data.positions[2].segments[0].audio->parts[0].gain>0,"Controls persist on repeated pattern and reset on pattern change");
    auto base=document();base.setPatternSample(0,10,0);base.setSampleStretch(0,16);base.setPatternSample(0,12,0);
    auto key=control(1,2,0x4000,72,2);key[4]=11;
    auto drum=control(1,3,0x4000,0);drum[4]=13;
    doc=recorded(base,{key,drum});data=esx::SongPlayback::prepare(doc,0,8000);
    const auto& audio=*data.positions[1].segments[0].audio;
    const auto note=std::find_if(audio.events.begin(),audio.events.end(),[](const auto& e){return e.part==10;});
    check(note!=audio.events.end() && note->frame==2*audio.stepFrames && note->pitch==2 && note->gate==0.75*audio.stepFrames,"Recorded Keyboard note has quantized time, note number and 16-bit gate");
    check(audio.parts[10].pitch==2,"Recorded Keyboard notes also receive position transpose");
    check(std::any_of(audio.events.begin(),audio.events.end(),[](const auto& e){return e.part==12;}) && audio.parts[12].stretch>0,"Recorded drum-style notes map to Stretch rows in renderer order");
    auto accent=control(0,0,0x4000,0);accent[4]=9;doc=recorded(document(),{accent});doc.setPatternPartFlag(0,esx::PatternPartFlag::Accent,0,true);
    data=esx::SongPlayback::prepare(doc,0,8000);check(data.positions[0].segments[0].audio->events[0].gain==1,"Recorded Accent affects other notes at the same step");
    for(const auto [raw,steps]:std::vector<std::pair<int,double>>{{32767,8192},{32768,8192.5},{49151,16384},{49152,16385},{65535,32768}}) {
        auto held=control(0,0,0x4000,60,raw);held[4]=10;
        const auto longGate=esx::SongPlayback::prepare(recorded(document(),{held}),0,8000).positions[0].segments[0].audio;
        const auto event=std::find_if(longGate->events.begin(),longGate->events.end(),[](const auto& e){return e.part==9 && e.frame==0;});
        check(event!=longGate->events.end() && event->gate==steps*longGate->stepFrames,"Extended recorded gates remain continuous across quarter/half/whole-step ranges");
    }
    auto fractional=esx::SongPlayback::prepare(recorded(document(),{control(0,0,0x203,0,120*128+64)}),0,8000);
    check(std::abs(fractional.positions[0].segments[0].audio->stepFrames-8000*15./120.5)<1e-8,"Fractional recorded BPM use the seven-bit event tempo field");
    // Song changes do not consume or rewrite events.
    const auto before=doc.serialize();const auto count=doc.songEvents(0).size();doc.moveSongPosition(0,0,1);data=esx::SongPlayback::prepare(doc,0,8000);
    check(doc.songEvents(0).size()==count && data.positions[1].segments[0].audio->events[0].gain==1,"Playback follows events moved with their Song position");
    doc.undo();check(doc.serialize()==before,"Playback preserves undo of Song layout edits");
}
void eventPriority() {
    auto base=document();base.setPatternPartParameter(0,0,esx::PartParameter::MotionStatus,1);
    const int slot=base.addPatternMotion(0,0x00a);std::vector<esx::PatternMotionEdit> values;
    for(int i=0;i<16;++i) values.push_back({i,64});base.editPatternMotion(0,slot,values);
    auto doc=recorded(base,{control(0,0,0x00a,127),control(0,8,0x00a,0),control(0,0,0x1e5,100),control(0,8,0x1e5,0)});
    auto data=esx::SongPlayback::prepare(doc,0,8000);const auto& audio=*data.positions[0].segments[0].audio;
    const auto curve=std::find_if(audio.curves.begin(),audio.curves.end(),[](const auto& c){return c.part==0 && c.parameter==esx::PartParameter::Level;});
    check(curve!=audio.curves.end() && curve->values[4]==63.5f && !curve->wrap,"Song controls interpolate smoothly between recorded values without wrapping");
    check(std::count_if(audio.curves.begin(),audio.curves.end(),[](const auto& c){return c.part==0 && c.parameter==esx::PartParameter::Level;})==1,"Song event replaces conflicting pattern motion");
    check(audio.effects[0].motion[0] && !audio.effects[0].wrap[0] && audio.effects[0].curves[0][4]==50,"Recorded effect edits interpolate independently of pattern Motion switch");
    const auto sound=render(data,false,16000,511);
    check(std::all_of(sound.begin()+30000,sound.end(),[](float v){return std::abs(v)<1e-8;}),"Last recorded zero level stays zero through final step without a wrap ramp");
    auto note=control(0,0,0x4000,72,3);note[4]=10;doc=recorded(document(),{note});data=esx::SongPlayback::prepare(doc,0,8000);
    const auto& events=data.positions[0].segments[0].audio->events;
    check(std::count_if(events.begin(),events.end(),[](const auto& e){return e.part==9 && e.frame==0;})==1,"Recorded note takes priority over conflicting pattern note at same step");
    base=document();base.setPatternPartParameter(0,0,esx::PartParameter::Roll,1);base.setPatternParameter(0,esx::PatternParameter::Swing,75);base.setPatternPartFlag(0,esx::PatternPartFlag::Swing,0,true);
    auto drum=control(0,1,0x4000,0);drum[4]=0;data=esx::SongPlayback::prepare(recorded(base,{drum}),0,8000);
    const auto& performed=data.positions[0].segments[0].audio->events;
    check(std::count_if(performed.begin(),performed.end(),[](const auto& e){return e.part==0 && e.frame>=1000 && e.frame<2000;})==1 && std::any_of(performed.begin(),performed.end(),[](const auto& e){return e.part==0 && e.frame==1000;}),"Recorded performance notes are not swung or rolled a second time");
    base=document();base.setPatternPartFlag(0,esx::PatternPartFlag::Mute,0,true);base.editPatternSteps(0,9,{{0,true,60,31},{3,false}});
    data=esx::SongPlayback::prepare(recorded(base,{control(0,4,0x203,0,240*128)}),0,8000);
    const auto held=render(data,false,7000,511);
    check(std::abs(held[5000*2])>0.01 && std::abs(held[6500*2])<1e-8,"Tempo event rescales remaining Keyboard gate in musical steps");
}
void chains() {
    auto doc=document();doc.setSongParameter(0,esx::SongParameter::NextSong,2);doc.setSongPosition(1,0,{1,0});
    auto data=esx::SongPlayback::prepare(doc,0,8000);
    check(data.positions.size()==4 && data.positions[3].song==1 && data.positions[3].position==0 && data.frames==48000,"Next Song appends positions with a continuous global timeline");
    auto cursor=data.at(40000);check(cursor.song==1 && cursor.position==0 && cursor.pattern==1 && cursor.step==0,"Clock crosses Song link at exact boundary");
    check(data.at(48000).song==-1 && data.at(48000,true).song==0,"Finite end and user Loop differ correctly");
    doc.setSongParameter(1,esx::SongParameter::NextSong,2);data=esx::SongPlayback::prepare(doc,0,8000);
    check(data.cycle==3 && data.positions[3].next==3 && data.at(48000).song==1 && data.at(56000).song==1,"Self-linked Song repeats after a finite prefix without infinite preparation");
    doc.setSongParameter(1,esx::SongParameter::NextSong,1);data=esx::SongPlayback::prepare(doc,0,8000);
    check(data.cycle==0 && data.at(48000).song==0 && data.at(48000*3+16000).position==1,"Multi-song cycles return to correct origin");
    // Full hardware limits are inexpensive when snapshots are shared.
    auto bytes=esx::Document::blank(esx::LibraryFormat::Esx1).serialize();
    for(int song=0;song<64;++song) {const auto at=0x130000+song*528;bytes[at+11]=255;bytes[at+13]=song==63?0:std::uint8_t(song+2);}
    const auto maximum=esx::SongPlayback::prepare(esx::Document::parse(std::move(bytes)),0,8000);
    check(maximum.positions.size()==16384 && maximum.at(std::uint64_t(maximum.frames)-1).position==255 && maximum.at(std::uint64_t(maximum.frames)-1).song==63,"All 64 Songs and 256 positions per Song supported");
    check(maximum.positions.front().segments[0].audio==maximum.positions.back().segments[0].audio,"Largest chain shares identical prepared patterns");
}
void rendering() {
    auto doc=document();auto data=esx::SongPlayback::prepare(doc,0,8000);
    const auto one=render(data,false,40500,1),block=render(data,false,40500,511);
    check(one==block,"Song rendering invariant to device callback sizes through tempo, transpose and pattern changes");
    check(std::any_of(one.begin(),one.end(),[](float v){return std::abs(v)>0.01;}),"Song preview contains audio");
    check(std::all_of(one.begin()+80000,one.end(),[](float v){return v==0;}),"Finite Song stops exactly and leaves silence");
    check(std::all_of(one.begin(),one.end(),[](float v){return std::isfinite(v) && std::abs(v)<=1;}),"Song output stays finite and bounded");
    esx::SongRenderer renderer(data,true);float left[1024],right[1024];
    allocations=deallocations=0;countMemory=true;
    for(int i=0;i<100;++i) renderer.render(left,right,1024);
    countMemory=false;check(allocations==0 && deallocations==0,"Song transitions and loops allocate and free nothing on the audio thread");
    const auto cursor=renderer.cursor(),expected=data.at(102400,true);
    check(cursor.song==expected.song && cursor.position==expected.position && cursor.step==expected.step && !renderer.finished(),"Render clock and analytical clock agree after repeated loops");
    // Repeated same-pattern positions should equal normal continuous pattern
    // playback, including notes across the boundary and effects tails.
    doc.setSongPosition(0,1,{0,0});doc.removeSongPosition(0,2);doc.setPatternEffectParameter(0,0,esx::EffectParameter::Type,0);
    doc.setPatternPartParameter(0,0,esx::PartParameter::FxSend,1);data=esx::SongPlayback::prepare(doc,0,8000);
    esx::SongRenderer song(data,true);esx::PatternRenderer pattern(*data.positions[0].segments[0].audio,true);
    bool equal=true;float a[257],b[257],c[257],d[257];
    for(int i=0;i<300;++i) {song.render(a,b,257);pattern.render(c,d,257);equal=equal && std::equal(a,a+257,c) && std::equal(b,b+257,d);}
    check(equal,"Same-pattern Song positions preserve voices and effect tails exactly like a pattern loop");
    auto tail=esx::SongPlayback::prepare(document(),0,8000);
    auto impulse=std::make_shared<esx::PatternPlayback>(*tail.positions[0].segments[0].audio);
    impulse->events={{0,0,1,INFINITY,1}};impulse->parts[9].audio.reset();impulse->parts[0].sample.end=15;impulse->parts[0].fxSend=0;impulse->effects[0].active=true;impulse->effects[0].type=esx::EffectReverb;impulse->effects[0].edit1=100;impulse->effects[0].edit2=127;
    auto silent=std::make_shared<esx::PatternPlayback>(*impulse);silent->events.clear();silent->effects[0].active=false;silent->chain=1;
    tail.positions.resize(2);tail.positions[0].frames=impulse->cycleFrames;tail.positions[0].segments={{impulse,0,impulse->cycleFrames,0}};
    tail.positions[1].start=impulse->cycleFrames;tail.positions[1].frames=silent->cycleFrames;tail.positions[1].segments={{silent,0,silent->cycleFrames,0}};tail.positions[1].next=-1;tail.frames=impulse->cycleFrames+silent->cycleFrames;
    const auto ringing=render(tail,false,std::size_t(tail.frames),511);
    check(std::any_of(ringing.begin()+std::size_t(impulse->cycleFrames)*2,ringing.end(),[](float v){return std::abs(v)>1e-8;}),"Effect tails continue when the next position stops feeding the same effect");
    doc.setPatternTempo(0,1234);data=esx::SongPlayback::prepare(doc,0,8000);esx::SongRenderer fractional(data,true);
    bool clocks=true;
    for(int i=0;i<700;++i) {fractional.render(left,right,1024);const auto a=fractional.cursor(),b=data.at(fractional.frame(),true);clocks=clocks && a.position==b.position && a.step==b.step;}
    check(clocks,"Fractional frame timing has no per-position rounding drift");
}
void invalid() {
    auto base=document();const auto before=base.serialize();
    reject([&]{esx::SongPlayback::prepare(recorded(base,{control(0,0,0x222,0)}),0,8000);},"Unknown event rejected explicitly");
    reject([&]{esx::SongPlayback::prepare(recorded(base,{control(0,0,0x203,0,10*128)}),0,8000);},"Invalid recorded tempo rejected");
    auto note=control(0,0,0x4000,60);note[4]=16;
    reject([&]{esx::SongPlayback::prepare(recorded(base,{note}),0,8000);},"Invalid recorded part rejected");
    auto bytes=before;bytes[0x13000d]=65;reject([&]{esx::SongPlayback::prepare(esx::Document::parse(bytes),0,8000);},"Invalid Next Song rejected");
    bytes=before;bytes[0x130110]=127;reject([&]{esx::SongPlayback::prepare(esx::Document::parse(bytes),0,8000);},"Invalid stored transposition rejected");
    auto data=esx::SongPlayback::prepare(base,0,8000);data.positions[0].next=99;reject([&]{esx::SongRenderer renderer(data);},"Malformed render graph rejected before callback");
    data=esx::SongPlayback::prepare(base,0,8000);data.positions[0].segments[0].firstStep=-1;reject([&]{esx::SongRenderer renderer(data);},"Negative segment offset rejected before callback");
    data=esx::SongPlayback::prepare(base,0,8000);data.frames=1;reject([&]{esx::SongRenderer renderer(data);},"Inconsistent Song timeline rejected before callback");
    check(base.serialize()==before,"Rejected preparations leave source unchanged");
    base.setPatternParameter(0,esx::PatternParameter::LastStep,8);auto masked=recorded(base,{control(0,15,0x00a,0)});data=esx::SongPlayback::prepare(masked,0,8000);
    check(data.positions[0].segments.size()==1 && data.positions[0].segments[0].audio->parts[0].gain>0,"Masked recorded steps are preserved but do not sound");
}
void factory(const std::filesystem::path& path,int rate) {
    auto doc=esx::Document::load(path);const auto bytes=doc.serialize();std::size_t segments=0;auto data=esx::SongPlayback::prepare(doc,0,rate);
    for(const auto& position:data.positions) segments+=position.segments.size();
    std::cout<<"Factory chain: "<<data.positions.size()<<" positions, "<<segments<<" segments, "<<data.frames/data.rate<<" seconds\n";
    esx::SongRenderer renderer(data,false);float l[1024],r[1024];double peak=0;bool finite=true;
    const auto end=std::uint64_t(std::ceil(data.frames));
    for(std::uint64_t at=0;at<end;at+=1024) {renderer.render(l,r,std::min<std::uint64_t>(1024,end-at));for(std::size_t i=0;i<std::min<std::uint64_t>(1024,end-at);++i) {finite=finite && std::isfinite(l[i]) && std::isfinite(r[i]);peak=std::max({peak,double(std::abs(l[i])),double(std::abs(r[i]))});}}
    std::cout<<"Rendered peak="<<peak<<" finite="<<finite<<"\n";check(finite && peak>0 && peak<=1,"Complete factory Song chain renders finite non-silent audio");
    for(int song=0;song<64;++song) check(!esx::SongPlayback::prepare(doc,song,rate).positions.empty(),"Every factory Song prepares");
    check(doc.serialize()==bytes && !doc.isModified(),"Factory source and save state unchanged");
    std::cout<<"Factory peak: "<<peak<<"; all 64 Songs prepared; original never written\n";
}
}
int main(int argc,char** argv) {try {preparation();tempoAndMute();controlsAndNotes();eventPriority();chains();rendering();invalid();if(argc>1) factory(std::filesystem::u8path(argv[1]),argc>2?std::stoi(argv[2]):8000);std::cout<<checks<<" Song playback checks passed\n";return 0;}catch(const std::exception& e){countMemory=false;std::cerr<<e.what()<<'\n';return 1;}}
