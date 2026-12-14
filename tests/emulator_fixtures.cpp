// Controlled ESX copies for the persistent emulator/device smoke test.
#include "esx.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
int main(int argc,char** argv) {try {
    if(argc!=3) throw std::runtime_error("Usage: esx-emulator-fixtures fixture.esx output-directory");
    const auto out=std::filesystem::u8path(argv[2]);std::filesystem::create_directories(out);
    auto d=esx::Document::load(std::filesystem::u8path(argv[1]));d.resetPattern(0);d.setPatternTempo(0,1200);
    d.setPatternParameter(0,esx::PatternParameter::Length,1);d.setPatternParameter(0,esx::PatternParameter::LastStep,16);
    d.setGlobalParameter(esx::GlobalParameter::MidiClock,0);
    esx::WavAudio a{44100,1,{}};
    for(int i=0;i<4410;++i) {const auto t=i/44100.;a.pcm.push_back(std::int16_t(std::lround(7000*(std::sin(2*3.141592653589793*440*t)+0.4*std::sin(2*3.141592653589793*880*t))*std::exp(-t/0.025))));}
    const int number=d.importWav(a,"PULSE");
    for(std::size_t i=0;i<d.samples().size();++i) if(d.samples()[i].number==number) {d.setSamplePlayLevel(i,12);break;}
    using P=esx::PartParameter;
    for(auto [parameter,value]:std::vector<std::pair<P,int>>{{P::Level,100},{P::Pan,64},{P::Pitch,64},{P::StartPoint,0},{P::Reverse,0},{P::Roll,0},{P::FilterType,0},{P::Cutoff,127},{P::Resonance,0},{P::EgIntensity,64},{P::AmpEg,0},{P::EgTime,127},{P::ModDepth,64},{P::FxSend,0},{P::MotionStatus,0}}) d.setPatternPartParameter(0,0,parameter,value);
    for(auto flag:{esx::PatternPartFlag::Mute,esx::PatternPartFlag::Swing,esx::PatternPartFlag::Accent}) d.setPatternPartFlag(0,flag,0,false);
    d.setPatternPartFlag(0,esx::PatternPartFlag::OutputLR,0,true);d.setPatternSample(0,0,number);
    for(int step:{0,4,8,12}) d.setPatternStep(0,0,step,true);
    d.renamePattern(0,"dry");d.saveCopy(out/"dry.esx",true);
    auto imported=d;const int extra=imported.importWav(a,"SECOND");imported.setPatternSample(0,0,extra);imported.saveCopy(out/"imported.esx",true);
    imported.setPatternSample(0,0,number);imported.deleteSamples({extra});imported.saveCopy(out/"deleted.esx",true);
    auto keys=d;keys.resetPattern(0);keys.renamePattern(0,"KEYS");keys.setPatternSample(0,9,number);
    for(auto [parameter,value]:std::vector<std::pair<P,int>>{{P::Level,100},{P::Pan,64},{P::Pitch,64},{P::Glide,0},{P::StartPoint,0},{P::Reverse,0},{P::Roll,0},{P::FilterType,0},{P::Cutoff,127},{P::Resonance,0},{P::EgIntensity,64},{P::AmpEg,0},{P::EgTime,127},{P::ModDepth,64},{P::FxSend,0},{P::MotionStatus,0}}) if(esx::patternPartHasParameter(9,parameter)) keys.setPatternPartParameter(0,9,parameter,value);
    for(auto flag:{esx::PatternPartFlag::Mute,esx::PatternPartFlag::Swing,esx::PatternPartFlag::Accent}) keys.setPatternPartFlag(0,flag,9,false);
    keys.setPatternPartFlag(0,esx::PatternPartFlag::OutputLR,9,true);
    for(int step:{0,4,8,12}) keys.editPatternSteps(0,9,{{step,true,60,15}});
    keys.saveCopy(out/"keyboard.esx",true);

    d.pastePattern(1,d.copyPattern(0));d.setPatternTempo(1,900);
    // Remove factory performance events only from the owned synthetic copy.
    auto bytes=d.serialize();std::fill(bytes.begin()+0x130000,bytes.begin()+0x138400+20000*8,0);
    for(int n=0;n<64;++n) {const auto at=0x130000+n*528;std::fill_n(bytes.begin()+at,8,' ');bytes[at+8]=0x3c;}
    auto song=esx::Document::parse(std::move(bytes));song.renameSong(0,"SESSION");song.insertSongPosition(0,1,{1,0});song.saveCopy(out/"song.esx",true);
    std::cout<<"Controlled dry/song/keyboard/import/delete copies generated; source never written\n";return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}}
