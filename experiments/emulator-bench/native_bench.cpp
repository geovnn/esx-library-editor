#include "esx.hpp"
#include "pattern_playback.hpp"
#include "song_playback.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <vector>
namespace {
using Clock=std::chrono::steady_clock;
double cpu() {return double(std::clock())/CLOCKS_PER_SEC;}
std::size_t sampleIndex(const esx::Document& d,int n) {for(std::size_t i=0;i<d.samples().size();++i) if(d.samples()[i].number==n) return i;throw std::runtime_error("Sample missing");}
void neutral(esx::Document& d,int row) {
    using P=esx::PartParameter;
    for(auto [p,v]:std::vector<std::pair<P,int>>{{P::Level,100},{P::Pan,64},{P::Pitch,64},{P::Glide,0},{P::StartPoint,0},{P::Reverse,0},{P::Roll,0},{P::FilterType,0},{P::Cutoff,127},{P::Resonance,0},{P::EgIntensity,64},{P::AmpEg,0},{P::EgTime,127},{P::ModType,0},{P::ModDest,0},{P::ModSpeed,0},{P::ModDepth,64},{P::BpmSync,0},{P::FxSend,0},{P::FxSelect,0},{P::MotionStatus,0}})
        if(esx::patternPartHasParameter(row,p)) d.setPatternPartParameter(0,row,p,v);
    for(auto flag:{esx::PatternPartFlag::Mute,esx::PatternPartFlag::Swing,esx::PatternPartFlag::Accent}) d.setPatternPartFlag(0,flag,row,false);
    d.setPatternPartFlag(0,esx::PatternPartFlag::OutputLR,row,true);
}
esx::WavAudio tone(bool pulse,bool loop=false) {
    esx::WavAudio a{44100,1,{}};const int n=pulse?4410:44100;a.pcm.reserve(n);
    for(int i=0;i<n;++i) {
        double t=double(i)/44100;
        double v=pulse?(std::sin(2*3.141592653589793*440*t)+0.4*std::sin(2*3.141592653589793*880*t))*std::exp(-t/0.025):std::sin(2*3.141592653589793*440*t);
        if(loop) {double at=std::fmod(t,0.25);v=(std::sin(2*3.141592653589793*440*at)+0.4*std::sin(2*3.141592653589793*880*at))*std::exp(-at/0.025);}
        a.pcm.push_back(std::int16_t(std::lround(7000*v)));
    }
    return a;
}
void make(const std::filesystem::path& fixture,const std::filesystem::path& out) {
    std::filesystem::create_directories(out);if(!std::filesystem::exists(out/"factory.esx") || !std::filesystem::equivalent(fixture,out/"factory.esx")) std::filesystem::copy_file(fixture,out/"factory.esx",std::filesystem::copy_options::overwrite_existing);
    auto base=esx::Document::load(fixture);base.resetPattern(0);base.setGlobalParameter(esx::GlobalParameter::MidiClock,0);
    base.setPatternTempo(0,1200);base.setPatternParameter(0,esx::PatternParameter::Length,1);base.setPatternParameter(0,esx::PatternParameter::LastStep,16);
    const int pulse=base.importWav(tone(true),"BPULSE");base.setSamplePlayLevel(sampleIndex(base,pulse),12);
    const int sine=base.importWav(tone(false),"BSINE");base.setSamplePlayLevel(sampleIndex(base,sine),12);base.setSampleLoop(sampleIndex(base,sine),0);
    const int loop=base.importWav(tone(false,true),"BLOOP");base.setSamplePlayLevel(sampleIndex(base,loop),12);base.setSampleStretch(sampleIndex(base,loop),16);
    auto write=[&](esx::Document d,const char* id){d.renamePattern(0,id);d.saveCopy(out/(std::string(id)+".esx"),true);};
    auto d=base;neutral(d,0);d.setPatternSample(0,0,pulse);for(int step:{0,4,8,12}) d.editPatternSteps(0,0,{{step,true}});write(d,"dry");
    auto delay=d;delay.setPatternPartParameter(0,0,esx::PartParameter::FxSend,1);delay.setPatternPartParameter(0,0,esx::PartParameter::FxSelect,0);delay.setPatternEffectParameter(0,0,esx::EffectParameter::Type,1);delay.setPatternEffectParameter(0,0,esx::EffectParameter::Edit1,64);delay.setPatternEffectParameter(0,0,esx::EffectParameter::Edit2,70);write(delay,"delay");
    d=base;neutral(d,9);d.setPatternSample(0,9,sine);int i=0;for(int note:{60,64,67,72}) d.editPatternSteps(0,9,{{(i++)*4,true,note,15}});write(d,"keyboard");
    auto song=d;song.pastePattern(1,song.copyPattern(0));song.setPatternTempo(1,900);
    // Remove factory events from this controlled Song, preserving every other section.
    auto raw=song.serialize();std::fill(raw.begin()+0x130000,raw.begin()+0x138400,0);std::fill(raw.begin()+0x138400,raw.begin()+0x138400+20000*8,0);
    for(int n=0;n<64;++n) {auto at=0x130000+n*528;std::fill_n(raw.begin()+at,8,' ');raw[at+8]=0x3c;}
    song=esx::Document::parse(std::move(raw));song.renameSong(0,"BENCH");song.setSongPosition(0,0,{0,0});song.insertSongPosition(0,1,{1,12});song.setSongParameter(0,esx::SongParameter::TempoLock,0);song.setSongParameter(0,esx::SongParameter::NextSong,0);write(song,"song");
    d=base;neutral(d,11);d.setPatternSample(0,11,loop);d.editPatternSteps(0,11,{{0,true}});write(d,"stretch");
    d=base;neutral(d,0);d.setSamplePlayLevel(sampleIndex(d,102),12);d.setPatternSample(0,0,102);d.setPatternPartSlice(0,0,0);for(int step:{0,4,8,12}) d.editPatternSteps(0,0,{{step,true}});write(d,"slice");
    std::cout<<"Cases generated from a copy of the factory library; synthetic slots "<<pulse<<','<<sine<<','<<loop<<'\n';
}
void wav(const std::filesystem::path& path,const std::vector<std::int16_t>& pcm) {esx::WavAudio audio{44100,2,pcm};auto b=audio.encode();std::ofstream f(path,std::ios::binary);f.write(reinterpret_cast<const char*>(b.data()),b.size());if(!f) throw std::runtime_error("WAV write failed");}
template<class Data,class Renderer> void bench(Data data,bool loop,const std::filesystem::path& audioPath,const std::filesystem::path& report,double seconds,int repeats,double prepWall,double prepCpu) {
    const auto frames=std::size_t(std::lround(seconds*44100));std::vector<std::int16_t> pcm(frames*2);float l[512],r[512];double totalCpu=0,totalWall=0,ctor=0;
    for(int iteration=0;iteration<repeats;++iteration) {
        auto a=Clock::now();Renderer renderer(data,loop);ctor+=std::chrono::duration<double>(Clock::now()-a).count();
        a=Clock::now();auto c=cpu();
        for(std::size_t at=0;at<frames;at+=512) {const auto count=std::min<std::size_t>(512,frames-at);renderer.render(l,r,count);if(iteration==0) for(std::size_t i=0;i<count;++i) {pcm[(at+i)*2]=std::int16_t(std::lround(std::clamp(l[i],-1.f,1.f)*32767));pcm[(at+i)*2+1]=std::int16_t(std::lround(std::clamp(r[i],-1.f,1.f)*32767));}}
        totalCpu+=cpu()-c;totalWall+=std::chrono::duration<double>(Clock::now()-a).count();
    }
    wav(audioPath,pcm);std::ofstream f(report);f<<std::setprecision(10)<<"{\"engine\":\"Open Electribe 5700e89\",\"rate\":44100,\"audio_s\":"<<seconds<<",\"repeats\":"<<repeats<<",\"prepare_wall_s\":"<<prepWall<<",\"prepare_cpu_s\":"<<prepCpu<<",\"constructor_wall_s\":"<<ctor/repeats<<",\"capture_wall_s\":"<<totalWall/repeats<<",\"capture_cpu_s\":"<<totalCpu/repeats<<",\"cpu_percent_one_core\":"<<totalCpu/repeats/seconds*100<<",\"speed_audio_per_wall\":"<<seconds/(totalWall/repeats)<<"}\n";
}
}
int main(int argc,char** argv) {try {
    if(argc==4 && std::string(argv[1])=="make") {make(argv[2],argv[3]);return 0;}
    if(argc!=7 && argc!=8) throw std::runtime_error("native-bench FILE pattern|song WAV JSON SECONDS REPEATS");
    const auto start=Clock::now();const auto c=cpu();auto d=esx::Document::load(argv[1]);const double seconds=std::stod(argv[5]);const int repeats=std::stoi(argv[6]);
    if(std::string(argv[2])=="song") {auto p=esx::SongPlayback::prepare(d,0,44100);bench<esx::SongPlayback,esx::SongRenderer>(std::move(p),false,argv[3],argv[4],seconds,repeats,std::chrono::duration<double>(Clock::now()-start).count(),cpu()-c);}
    else {auto p=esx::PatternPlayback::prepare(d,0,44100);bench<esx::PatternPlayback,esx::PatternRenderer>(std::move(p),true,argv[3],argv[4],seconds,repeats,std::chrono::duration<double>(Clock::now()-start).count(),cpu()-c);}
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
