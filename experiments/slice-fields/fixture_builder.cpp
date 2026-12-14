#include "esx.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace {
void neutral(esx::Document& d,int row) {
    using P=esx::PartParameter;
    for(auto [p,v]:std::vector<std::pair<P,int>>{{P::Level,100},{P::Pan,64},{P::Pitch,64},{P::Glide,0},{P::StartPoint,0},{P::Reverse,0},{P::Roll,0},{P::FilterType,0},{P::Cutoff,127},{P::Resonance,0},{P::EgIntensity,64},{P::AmpEg,0},{P::EgTime,127},{P::ModType,0},{P::ModDest,0},{P::ModSpeed,0},{P::ModDepth,64},{P::FxSend,0},{P::FxSelect,0},{P::MotionStatus,0}})
        if(esx::patternPartHasParameter(row,p)) d.setPatternPartParameter(0,row,p,v);
    for(auto f:{esx::PatternPartFlag::Mute,esx::PatternPartFlag::Swing,esx::PatternPartFlag::Accent})d.setPatternPartFlag(0,f,row,false);
    d.setPatternPartFlag(0,esx::PatternPartFlag::OutputLR,row,true);
}
}
int main(int argc,char** argv) {try {
    if(argc!=3)throw std::runtime_error("slice-fixtures FACTORY.esx OUTPUT-DIR");
    const auto out=std::filesystem::u8path(argv[2]);std::filesystem::create_directories(out);
    auto base=esx::Document::load(std::filesystem::u8path(argv[1]));base.resetPattern(0);base.renamePattern(0,"SLPROBE");base.setGlobalParameter(esx::GlobalParameter::MidiClock,0);base.setPatternTempo(0,600);
    for(std::size_t i=0;i<base.samples().size();++i) if(base.samples()[i].number==102)base.setSamplePlayLevel(i,12);
    for(const auto& mode:std::vector<std::pair<std::string,int>>{{"drum",0},{"slice",13},{"all",0},{"keyboard",9}}) {
        auto d=base;neutral(d,mode.second);d.setPatternSample(0,mode.second,102);
        if(mode.second<11)d.setPatternPartSlice(0,mode.second,mode.first=="all"?-1:0);
        if(mode.second==9)d.editPatternSteps(0,9,{{0,true,60,15}});else d.editPatternSteps(0,mode.second,{{0,true}});
        d.saveCopy(out/(mode.first+".esx"),true);
    }
    std::cout<<"Four controlled templates from a copy; no source file changed\n";return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
