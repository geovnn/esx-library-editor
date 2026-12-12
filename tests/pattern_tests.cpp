#include "esx.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <stdexcept>

namespace {
int checks=0;
void check(bool value,const char* why) {++checks;if(!value) throw std::runtime_error(why);}
void reject(std::function<void()> action,const char* why) {bool failed=false;try {action();}catch(const std::runtime_error&){failed=true;}check(failed,why);}
void be16(std::vector<std::uint8_t>& b,std::size_t p,std::uint16_t v) {b.at(p)=v>>8;b.at(p+1)=v&255;}
void be32(std::vector<std::uint8_t>& b,std::size_t p,std::uint32_t v) {for(int i=3;i>=0;--i){b.at(p+i)=v&255;v>>=8;}}
std::size_t offset(int pattern,int part) {return 0x200+pattern*4280+(part<9?24+part*34:part<11?330+(part-9)*274:878+(part-11)*32);}
std::vector<std::uint8_t> fixture() {
    std::vector<std::uint8_t> b(esx::audioBase+16,0);
    const std::uint8_t magic[]={'K','O','R','G',0,0,0,0x71,'E','S','X',0};
    std::copy(magic,magic+12,b.begin());std::copy(magic,magic+8,b.begin()+0x1b0000);
    std::fill(b.begin()+0x1b0100,b.begin()+0x1b3f00,255);
    for(int p=0;p<256;++p) {
        const auto h=0x200+p*4280;std::copy_n("INIT",4,b.begin()+h);be16(b,h+8,(120<<7)|0x70);b[h+11]=0xe3;
        for(int part=0;part<14;++part) be16(b,offset(p,part),65535);
    }
    be32(b,esx::audioBase,0x80007fff);be32(b,esx::audioBase+8,0x017ffffe);be32(b,esx::audioBase+12,0x00ffffff);
    auto d=esx::Document::parse(b);esx::WavAudio mono{44100,1,std::vector<std::int16_t>(32,1000)},stereo{32000,2,std::vector<std::int16_t>(64,-1000)};
    d.importWav(mono,"MONO",0);d.importWav(mono,"SLICE",1);d.importWav(mono,"PLAIN",2);d.importWav(stereo,"STEREO",256);
    d.setSampleStretch(0,16);d.setSampleStretch(3,32);b=d.serialize();b[0x1b0100+40+37]=1;
    return b;
}
void metadataTests() {
    const auto raw=fixture();auto d=esx::Document::parse(raw);
    check(d.patterns().size()==256 && d.patterns().front().slot()=="A.01" && d.patterns().back().slot()=="D.64","All pattern banks and endpoints must be mapped");
    check(!d.renamePattern(0,"INIT") && !d.setPatternTempo(0,1200) && !d.isModified() && !d.canUndo(),"Unchanged displayed metadata must preserve raw padding and reserved bits");
    check(d.renamePattern(0,"BEAT01"),"Pattern rename must be recorded");auto expected=raw;
    std::fill_n(expected.begin()+0x200,8,' ');std::copy_n("BEAT01",6,expected.begin()+0x200);
    check(d.serialize()==expected && d.originalBytes()==raw && d.isModified(),"Rename must patch only its eight bytes");
    check(d.undo() && d.serialize()==raw && !d.isModified(),"Rename undo must restore original NUL padding");
    check(d.redo() && d.patterns()[0].name=="BEAT01","Rename redo must rebuild displayed metadata");
    d.markSaved();check(!d.isModified() && d.canUndo(),"Save point must retain pattern history");
    check(d.undo() && d.isModified(),"Undo before pattern save point must be dirty");
    check(d.redo() && !d.isModified(),"Redo to pattern save point must be clean");
    check(d.setPatternTempo(0,1273) && std::abs(d.patterns()[0].tempo-127.3)<.00001,"Decimal tempo must encode exactly");
    be16(expected,0x208,(127<<7)|0x70|3);
    check(d.serialize()==expected && (d.serialize()[0x209]&0x70)==0x70,"Tempo edit must retain unrelated bits and all other bytes");
    auto reopened=esx::Document::parse(d.serialize());check(reopened.patterns()[0].name=="BEAT01" && reopened.patterns()[0].tempo==127.3 && reopened.patterns()[0].bars==4,"Name tempo and unchanged length must survive reopen");
    const auto before=d.serialize();
    for(const auto& bad:std::vector<std::string>{"","         ","TOOLONG99","   ","Caffè","A\nB"}) reject([&]{d.renamePattern(0,bad);},"Invalid name accepted");
    reject([&]{d.renamePattern(256,"TEST");},"Invalid pattern index accepted");
    reject([&]{d.setPatternTempo(0,199);},"Tempo below 20 accepted");reject([&]{d.setPatternTempo(0,3001);},"Tempo above 300 accepted");
    reject([&]{d.setPatternTempo(256,1200);},"Invalid tempo index accepted");check(d.serialize()==before,"Invalid metadata must be atomic");
    d=esx::Document::parse(raw);bool all=true;
    for(int bpm=200;bpm<=3000;++bpm) {d.setPatternTempo(255,bpm);all=all && std::abs(d.patterns()[255].tempo-bpm/10.)<.00001;}
    check(all,"All 2801 legal tempo values must round-trip without float truncation");
    auto final=d.serialize();check(final[0x200+255*4280+9]==0x70 && d.patterns()[255].tempo==300,"300 BPM and reserved bits must be preserved at final slot");
    d=esx::Document::parse(raw);d.renamePattern(0,"NEW");d.setPatternTempo(0,1401);d.renamePattern(0,"INIT");d.setPatternTempo(0,1200);
    // Displaying INIT originally had NUL padding; a user rename-back may use spaces.
    check(d.isModified(),"Rename-back with changed raw padding must not hide a byte change");
    while(d.canUndo()) d.undo();check(d.serialize()==raw && !d.isModified(),"Complete undo must recover all original bytes");
}
void assignmentTests() {
    const auto raw=fixture();auto d=esx::Document::parse(raw);auto expected=raw;
    check(!d.setPatternSample(0,0,-1) && !d.canUndo(),"Off-to-Off must be a no-op");
    bool mapped=true;
    for(int part=0;part<14;++part) {const int n=part==13?1:0;d.setPatternSample(0,part,n);be16(expected,offset(0,part),n);mapped=mapped && d.patterns()[0].assignments[part]==n;}
    check(mapped && d.serialize()==expected,"All fourteen part offsets must modify exactly their own pointer bytes");
    check(d.patterns()[0].samples==std::vector<int>({0,1}) && d.assignmentCount(0)==1,"Repeated assignments must deduplicate pattern usage");
    check(d.samples()[0].patterns==std::vector<int>{0},"Sample reverse references must update after assigning parts");
    d.setPatternSample(64,9,0);check(d.assignmentCount(0)==2 && d.samples()[0].patterns.size()==2,"Assignments across banks must update usage immediately");
    check(d.undo() && d.assignmentCount(0)==1 && d.redo() && d.assignmentCount(0)==2,"Assignment undo and redo must rebuild reverse references");
    d.markSaved();const auto saved=d.serialize();check(!d.isModified(),"Assignment save point must be clean");
    d.setPatternSample(0,0,256);check(d.patterns()[0].assignments[0]==256 && esx::patternStereoMaster(d.patterns()[0],1)==0,"Stereo Drum 1 must identify silent paired Drum 2");
    check(d.patterns()[0].assignments[1]==0,"Stereo pairing must retain the other part's assignment");
    d.setPatternSample(0,2,256);check(esx::patternStereoMaster(d.patterns()[0],3)==2,"Stereo Drum 3 must identify paired Drum 4");
    d.setPatternSample(0,11,256);check(esx::patternStereoMaster(d.patterns()[0],12)==11,"Stereo Stretch 1 must identify paired Stretch 2");
    check(d.setPatternSample(0,9,256) && d.setPatternSample(0,4,256),"Other parts must retain legal stereo assignments (hardware plays left channel)");
    const auto before=d.serialize();
    reject([&]{d.setPatternSample(0,11,2);},"Plain sample accepted by Stretch part");reject([&]{d.setPatternSample(0,13,256);},"Stereo sample accepted by Slice part");
    reject([&]{d.setPatternSample(0,13,2);},"Non-slice sample accepted by Slice part");reject([&]{d.setPatternSample(0,0,99);},"Missing sample accepted as new assignment");
    reject([&]{d.setPatternSample(0,-1,0);},"Negative part index accepted");reject([&]{d.setPatternSample(0,14,0);},"Non-sample part accepted");
    reject([&]{d.setPatternSample(256,0,0);},"Missing pattern accepted");reject([&]{d.setPatternSample(0,0,384);},"Out-of-range sample accepted");
    reject([&]{d.setPatternSample(0,0,-2);},"Unknown negative sample accepted");check(d.serialize()==before,"Invalid assignment must not modify bytes or history");
    for(int i=0;i<5;++i) d.undo();check(d.serialize()==saved && !d.isModified(),"Undo all five stereo assignments must return exactly to save point");
    d.setPatternSample(0,0,-1);check(!d.canRedo() && d.patterns()[0].assignments[0]==65535,"New edit after undo must discard redo and encode Off as FFFF");
    auto reopen=esx::Document::parse(d.serialize());check(reopen.patterns()[0].assignments==d.patterns()[0].assignments,"Assignment array must survive serialization and reopen");
    auto unknown=raw;be16(unknown,offset(0,0),500);auto legacy=esx::Document::parse(unknown);legacy.renamePattern(0,"KEEPRAW");
    check(legacy.patterns()[0].assignments[0]==500 && legacy.serialize()[offset(0,0)]==1,"Editing a name must preserve unknown existing assignments");
    be16(unknown,offset(1,1),90);legacy=esx::Document::parse(unknown);legacy.setPatternTempo(1,1500);
    check(legacy.patterns()[1].assignments[1]==90,"Missing legacy references must survive unrelated edits");
    check(legacy.setPatternSample(1,1,0) && legacy.undo() && legacy.patterns()[1].assignments[1]==90,"Changing a missing reference must be undoable to its exact legacy value");
    check(esx::patternPartName(5)=="Drum 6A" && esx::patternPartName(8)=="Drum 7B" && esx::patternPartName(13)=="Slice","Hardware part names must follow actual ordering");
}
void mixedTests() {
    const auto raw=fixture();auto d=esx::Document::parse(raw);const auto full=d.wav(d.samples()[0]);
    d.renamePattern(5,"MIXED");d.setPatternTempo(5,1337);d.setPatternSample(5,0,0);const auto pattern=d.serialize();
    d.renameSample(0,"RENAMED");d.setSampleRange(0,2,28);d.setSamplePlayLevel(0,12);d.setSampleStretch(0,32);const auto edited=d.serialize();
    d.transferSample(0,3,true);check(d.patterns()[5].assignments[0]==3 && d.patterns()[5].name=="MIXED" && d.patterns()[5].tempo==133.7,"Moving an assigned sample must preserve pattern metadata and remap current assignment");
    check(d.undo() && d.serialize()==edited,"Undo sample move must preserve earlier pattern edits");
    d.markSaved();check(d.undo() && d.isModified() && d.redo() && !d.isModified(),"Mixed history must preserve saved state across parameter undo");
    d.deleteSamples({0},true);check(d.patterns()[5].assignments[0]==0,"Deleting a sample must retain its editable missing reference");
    check(d.undo() && d.serialize()==edited,"Delete undo must restore sample and retain pattern changes");
    esx::WavAudio replacement{32000,1,std::vector<std::int16_t>(64,-333)};d.replaceWav(0,replacement);
    check(d.patterns()[5].name=="MIXED" && d.patterns()[5].assignments[0]==0,"Replacement must retain edited pattern data");
    check(d.undo() && d.serialize()==edited && d.wav(d.samples()[0])==full,"Replacement undo must restore PCM with pattern metadata unchanged");
    for(int i=0;i<4;++i)d.undo();check(d.serialize()==pattern,"Undo sample-only changes must leave pattern-only changes");
    for(int i=0;i<3;++i)d.undo();check(d.serialize()==raw,"Complete mixed undo must restore exact original ESX");
    for(int i=0;i<7;++i)d.redo();check(d.serialize()==edited && !d.isModified(),"Complete mixed redo must restore exact saved ESX");
}
}
int main() {try {metadataTests();assignmentTests();mixedTests();std::cout<<checks<<" pattern editing checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
