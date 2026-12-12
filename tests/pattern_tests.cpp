#include "esx.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <set>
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
    // Song 0: active song referencing patterns 0, 1, 0, 2. Song 1: factory-blank unused song.
    std::copy_n("SongOne ",8,b.begin()+0x130000);be16(b,0x130008,120<<7);b[0x13000b]=3;
    b[0x130010]=0;b[0x130011]=1;b[0x130012]=0;b[0x130013]=2;
    std::fill_n(b.begin()+0x130000+528,8,' ');be16(b,0x130000+528+8,120<<7);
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
void clipboardAndTransferTests() {
    auto raw=fixture();
    // Custom sequence & bar bytes on pattern 0 and 1, plus reserved bits on tempo.
    raw[0x200+11]=0xe1; // 2 bars
    raw[0x200+24+10]=0x55; // Drum 1 param byte
    raw[0x200+24+20]=0xaa; // Drum 1 sequence byte
    raw[0x200+330+50]=0x48; // Keyboard 1 note byte
    raw[0x200+330+200]=0x14; // Keyboard 1 gate byte
    raw[0x200+878+10]=0x33; // Stretch 1 param byte
    raw[0x200+942+20]=0x77; // Slice sequence byte
    raw[0x200+1500]=0x2a; // Motion/FX area byte
    raw[0x200+4280+11]=0xe7; // Pattern 1: 8 bars
    raw[0x200+4280+24+22]=0x3c; // Pattern 1 Drum 1 sequence byte

    auto d=esx::Document::parse(raw);
    d.renamePattern(0,"SRC01");d.setPatternTempo(0,1345);d.setPatternSample(0,0,0);d.setPatternSample(0,9,2);d.setPatternSample(0,11,0);d.setPatternSample(0,13,1);
    d.renamePattern(1,"DST02");d.setPatternTempo(1,982);d.setPatternSample(1,0,2);

    const auto clip=d.copyPattern(0);
    check(d.pastePattern(10,clip),"Pasting pattern into another slot must succeed");
    check(d.patterns()[10].name=="SRC01" && std::abs(d.patterns()[10].tempo-134.5)<.00001 && d.patterns()[10].bars==2,"Pasted pattern must preserve name, tempo and bars");
    check(d.patterns()[10].assignments[0]==0 && d.patterns()[10].assignments[9]==2 && d.patterns()[10].assignments[11]==0 && d.patterns()[10].assignments[13]==1,"Pasted pattern must copy all sample pointers");
    auto out=d.serialize();
    check(out[0x200+10*4280+24+10]==0x55 && out[0x200+10*4280+24+20]==0xaa && out[0x200+10*4280+330+50]==0x48 && out[0x200+10*4280+1500]==0x2a,"Pasted pattern must copy full 4280 bytes including sequences and motion");
    check(std::find(d.samples()[0].patterns.begin(),d.samples()[0].patterns.end(),10)!=d.samples()[0].patterns.end(),"Sample reverse references must include pasted pattern");
    check(!d.pastePattern(10,clip),"Pasting identical pattern bytes must be a no-op");
    check(d.setPatternSample(10,0,2) && d.patterns()[10].assignments[0]==2,"Sample assignment must remain editable after pattern paste");
    d.transferSample(2,4,true);
    check(d.patterns()[10].assignments[0]==4 && d.patterns()[10].assignments[9]==4,"Moving a sample must remap pasted pattern assignments");
    check(d.undo() && d.undo(),"Undo sample move and assignment edit on pasted pattern");
    check(d.undo() && d.patterns()[10].name=="INIT" && d.patterns()[10].bars==4,"Undo pattern paste must restore target bars, name and bytes");
    check(std::find(d.samples()[0].patterns.begin(),d.samples()[0].patterns.end(),10)==d.samples()[0].patterns.end(),"Undo pattern paste must restore sample reverse references");
    check(d.redo() && d.patterns()[10].name=="SRC01" && d.patterns()[10].bars==2,"Redo pattern paste must restore pasted pattern");

    // Reset & isInitPattern
    check(!d.isInitPattern(10),"Sequenced pattern must not report as Init");
    check(d.resetPattern(10) && d.isInitPattern(10),"Reset pattern must produce an Init pattern");
    check(d.patterns()[10].name=="Init" && d.patterns()[10].bars==1 && std::abs(d.patterns()[10].tempo-120.)<.00001 && d.patterns()[10].assignments[0]==65535,"Reset pattern must clear assignments and metadata");
    check(!d.resetPattern(10),"Resetting an already Init pattern must be a no-op");
    check(d.undo() && !d.isInitPattern(10) && d.patterns()[10].name=="SRC01","Undo reset must restore exact pattern");

    // Song references and Pattern Copy / Move / Swap
    const auto refs0=d.patternSongReferences(0);
    check(refs0.size()==1 && refs0[0].song==0 && refs0[0].positions==std::vector<int>({0,2}),"Active song references must ignore inactive blank songs");
    check(d.patternSongReferences(10).empty(),"Unused pattern must have zero song references");
    const auto safeBefore=d.serialize();
    reject([&]{d.previewPatternTransfer(0,0,esx::PatternTransferMode::Copy);},"Self-transfer accepted");
    reject([&]{d.previewPatternTransfer(0,256,esx::PatternTransferMode::Move);},"Out-of-range destination accepted");
    reject([&]{d.transferPattern(0,1,esx::PatternTransferMode::Copy,false,false);},"Overwriting non-Init pattern without consent accepted");
    reject([&]{d.transferPattern(0,2,esx::PatternTransferMode::Move,true,false);},"Overwriting pattern referenced by Song without consent accepted");
    check(d.serialize()==safeBefore,"Rejected pattern transfers must leave document untouched");

    // Move 0 -> 15 (reset to Init, unused by Songs), remapping Song 0 positions 0 and 2
    d.resetPattern(15);
    const auto src0Bytes=d.copyPattern(0);
    const auto movePrev=d.previewPatternTransfer(0,15,esx::PatternTransferMode::Move);
    check(!movePrev.sourceIsInit && movePrev.destinationIsInit && movePrev.sourceSongPositions==2 && movePrev.destinationSongPositions==0,"Move preview must reflect source/dest state and song counts");
    check(d.transferPattern(0,15,esx::PatternTransferMode::Move,true,false),"Moving into clean Init slot must succeed without overwrite consent");
    check(d.isInitPattern(0) && d.copyPattern(15)==src0Bytes,"Move must put exact source bytes in destination and reset source to Init");
    const auto movedRefs=d.patternSongReferences(15);
    check(movedRefs.size()==1 && movedRefs[0].positions==std::vector<int>({0,2}) && d.patternSongReferences(0).empty(),"Move must remap active song references");
    check(d.serialize()[0x130000+528+16]==0,"Blank inactive song must never be modified during pattern move");

    // Swap 15 <-> 1, swapping Song 0 positions simultaneously (0,2: 15->1 and 1: 1->15)
    const auto dst1Bytes=d.copyPattern(1);
    check(d.transferPattern(15,1,esx::PatternTransferMode::Swap,true),"Swapping two patterns must succeed");
    check(d.copyPattern(1)==src0Bytes && d.copyPattern(15)==dst1Bytes,"Swap must exchange full 4280-byte contents");
    const auto swapped1=d.patternSongReferences(1),swapped15=d.patternSongReferences(15);
    check(swapped1.size()==1 && swapped1[0].positions==std::vector<int>({0,2}) && swapped15.size()==1 && swapped15[0].positions==std::vector<int>({1}),"Swap must exchange song references without double-remapping");
    d.markSaved();
    const auto savedSwap=d.serialize();
    auto reopened=esx::Document::parse(savedSwap);
    check(reopened.patterns()[1].name=="SRC01" && reopened.patterns()[1].bars==2 && reopened.patternSongReferences(1)[0].positions==std::vector<int>({0,2}),"Swapped patterns and songs must survive reopen");
    check(d.undo() && d.isModified() && d.redo() && !d.isModified(),"Undo/redo across swap save point must track dirty state");

    // Part clipboard, swap and reset
    const auto drumClip=d.copyPatternPart(1,0);
    const auto kbdClip=d.copyPatternPart(1,9);
    const auto stretchClip=d.copyPatternPart(1,11);
    const auto sliceClip=d.copyPatternPart(1,13);
    check(d.pastePatternPart(1,4,drumClip) && d.patterns()[1].assignments[4]==0,"Drum part must paste to another Drum slot");
    check(d.copyPatternPart(1,4)==drumClip,"Pasted Drum part must match source parameters and sequence");
    check(d.pastePatternPart(1,10,kbdClip) && d.copyPatternPart(1,10)==kbdClip,"Keyboard part must paste to Keyboard 2");
    check(d.pastePatternPart(1,12,stretchClip) && d.copyPatternPart(1,12)==stretchClip,"Stretch part must paste to Stretch 2");
    check(d.pastePatternPart(2,13,sliceClip) && d.copyPatternPart(2,13)==sliceClip,"Slice part must paste across patterns");
    const auto beforeBadPart=d.serialize();
    reject([&]{d.pastePatternPart(1,9,drumClip);},"Cross-family Drum->Keyboard paste accepted");
    reject([&]{d.pastePatternPart(1,13,stretchClip);},"Cross-family Stretch->Slice paste accepted");
    reject([&]{d.pastePatternPart(1,0,kbdClip);},"Cross-family Keyboard->Drum paste accepted");
    reject([&]{d.swapPatternParts(1,0,9);},"Cross-family part swap accepted");
    reject([&]{d.swapPatternParts(1,11,13);},"Stretch/Slice part swap accepted");
    check(d.serialize()==beforeBadPart,"Rejected part operations must be atomic");
    check(!d.swapPatternParts(1,0,0),"Self part swap must be a no-op");
    d.setPatternSample(1,2,2);
    const auto beforeDrum0=d.copyPatternPart(1,0),beforeDrum2=d.copyPatternPart(1,2);
    check(d.swapPatternParts(1,0,2) && d.copyPatternPart(1,0)==beforeDrum2 && d.copyPatternPart(1,2)==beforeDrum0,"Swapping two Drum parts must exchange sample and sequence");
    check(d.resetPatternPart(1,0) && d.patterns()[1].assignments[0]==65535,"Resetting a part must set sample Off and default bytes");
    check(d.undo() && d.copyPatternPart(1,0)==beforeDrum2,"Undo part reset must restore swapped part");
    check(d.undo() && d.copyPatternPart(1,0)==beforeDrum0 && d.copyPatternPart(1,2)==beforeDrum2,"Undo part swap must restore both parts");
}
}
namespace {
void parameterTests() {
    using P=esx::PatternParameter;
    auto raw=fixture();const auto h=0x200+5*4280;
    // Pattern 5: swing 58 %, 2 bars, reserved bit 3 set, beat 32nd, roll 4,
    // FX 1->2, last step 11, arpeggiator Dorian with reserved bits 101, center note 45.
    raw[h+10]=8;raw[h+11]=0x01|0x08|0x10|0x80;raw[h+12]=1;raw[h+13]=10;raw[h+14]=0xa2;raw[h+15]=45;
    for(int i=0;i<128;++i) raw[h+24+18+i%16]=static_cast<std::uint8_t>(i*7); // step data must survive every change
    auto d=esx::Document::parse(raw);const auto& p=d.patterns()[5];
    check(p.bars==2 && p.swing==8 && p.beat==1 && p.rollType==2 && p.fxChain==1 && p.lastStep==11 && p.arpScale==2 && p.arpCenter==45,"Header fields must decode");
    check(d.patternParameter(5,P::Swing)==58 && d.patternParameter(5,P::Length)==2 && d.patternParameter(5,P::LastStep)==11,"User-facing values");
    check(d.patterns()[0].beat==2 && d.patterns()[0].rollType==3 && d.patterns()[0].bars==4,"Out-of-range raw roll is decoded without normalization");
    // Every parameter changes only its own bits, one undo step each.
    struct Case {P parameter;int value;std::size_t byte;std::uint8_t expected;};
    for(const auto& c:std::vector<Case>{{P::Length,8,11,0x07|0x08|0x10|0x80},{P::RollType,2,11,0x01|0x08|0x10|0x80},{P::Swing,75,10,25},{P::FxChain,3,12,3},
                                        {P::LastStep,16,13,15},{P::ArpScale,30,14,0xa0|30},{P::ArpCenterNote,0,15,0},{P::Beat,0,11,0x01|0x08|0x80}}) {
        auto e=d;const bool changed=e.setPatternParameter(5,c.parameter,c.value);
        const auto out=e.serialize();auto expected=raw;expected[h+c.byte]=c.expected;
        if(c.parameter==P::RollType) {check(!changed && out==raw,"Setting the current value is a no-op");continue;}
        check(changed && out==expected,"A pattern parameter must change only its own bits");
        check(e.patternParameter(5,c.parameter)==c.value && e.isModified(),"Parameter readback");
        check(e.undo() && e.serialize()==raw && !e.isModified() && !e.canUndo(),"One undo restores the exact bytes");
        check(e.redo() && e.serialize()==expected,"Redo");
        check(esx::Document::parse(out).patternParameter(5,c.parameter)==c.value,"Value survives serialization");
    }
    // Beat across straight/triplet resets Last Step like the ESX-1; 16<->32 keeps it.
    auto e=d;e.setPatternParameter(5,P::Beat,2);
    check(e.patterns()[5].beat==2 && e.patterns()[5].lastStep==12,"Straight -> triplet resets Last Step to 12");
    check(e.undo() && e.patterns()[5].beat==1 && e.patterns()[5].lastStep==11 && e.serialize()==raw,"Beat change and Last Step reset are one undo step");
    e.setPatternParameter(5,P::Beat,0);check(e.patterns()[5].lastStep==11,"16 <-> 32 keeps Last Step");
    e=d;e.setPatternParameter(0,P::Beat,0);check(e.patterns()[0].lastStep==16,"Triplet -> straight resets Last Step to 16");
    e.setPatternParameter(0,P::Beat,3);e.setPatternParameter(0,P::Beat,2);check(e.patterns()[0].lastStep==12,"8Tri <-> 16Tri keeps Last Step");
    // Shrinking Length or Last Step masks step data without touching it.
    e=d;e.setPatternParameter(5,P::Length,1);e.setPatternParameter(5,P::LastStep,4);
    auto out=e.serialize();check(std::equal(raw.begin()+h+16,raw.begin()+h+4280,out.begin()+h+16),"Length/Last Step changes preserve all part, step, FX and motion data");
    e.setPatternParameter(5,P::Length,2);e.setPatternParameter(5,P::LastStep,11);check(e.serialize()==raw && !e.isModified(),"Restoring Length/Last Step returns identical bytes");
    // Range validation is atomic.
    for(const auto& c:std::vector<std::pair<P,int>>{{P::Length,0},{P::Length,9},{P::Beat,4},{P::RollType,3},{P::Swing,49},{P::Swing,76},{P::FxChain,4},{P::LastStep,0},{P::LastStep,17},{P::ArpScale,31},{P::ArpCenterNote,128},{P::ArpCenterNote,-1}})
        reject([&]{d.setPatternParameter(5,c.first,c.second);},"Out-of-range pattern parameter accepted");
    reject([&]{d.setPatternParameter(256,P::Length,1);},"Invalid pattern accepted");
    check(d.serialize()==raw && !d.canUndo(),"Rejected parameters leave the document unchanged");
    // Parameters travel with pattern clipboard and transfers, and mix with other history.
    e=d;e.setPatternParameter(5,P::Swing,66);e.pastePattern(7,e.copyPattern(5));
    check(e.patternParameter(7,P::Swing)==66 && e.patternParameter(7,P::LastStep)==11 && e.patterns()[7].arpCenter==45,"Pasted pattern carries its parameters");
    e.setPatternTempo(7,1337);e.setPatternParameter(7,P::Length,3);
    check(e.undo() && e.undo() && e.undo() && e.undo() && e.serialize()==raw,"Mixed parameter history unwinds exactly");
}
}
namespace {
void partStatusTests() {
    using F=esx::PatternPartFlag;
    auto raw=fixture();const auto h=0x200+9*4280;
    // Pattern 9: Drum 1 + Keyboard 2 muted; swing off on Keyboard 1; Stretch 2 on 3/4; accent on Drum 6A..7B + Audio In.
    be16(raw,h+16,0x0401);be16(raw,h+18,0x7dff);be16(raw,h+20,0x6fff);be16(raw,h+22,0x41e0);
    const auto h2=0x200+10*4280;be16(raw,h2+16,0x8000|0x7ffe); // Pattern 10: Solo mode, only Drum 1 soloed
    auto d=esx::Document::parse(raw);
    check(d.patterns()[9].partStatus==std::array<std::uint16_t,4>{0x0401,0x7dff,0x6fff,0x41e0},"Part status masks decode big-endian");
    check(d.patternPartFlag(9,F::Mute,0) && d.patternPartFlag(9,F::Mute,10) && !d.patternPartFlag(9,F::Mute,9),"Mute bits follow TABLE22 part order");
    check(!d.patternPartFlag(9,F::Swing,9) && d.patternPartFlag(9,F::Swing,14),"Swing bits, including Audio In");
    check(!d.patternPartFlag(9,F::OutputLR,12) && d.patternPartFlag(9,F::OutputLR,11),"Output bus bit: 1 = L/R, 0 = 3/4");
    check(d.patternPartFlag(9,F::Accent,5) && d.patternPartFlag(9,F::Accent,8) && d.patternPartFlag(9,F::Accent,14) && !d.patternPartFlag(9,F::Accent,4),"Accent bits");
    check(esx::patternStatusPartName(14)=="Audio In" && esx::patternStatusPartName(13)=="Slice","Status part names");
    // Each toggle flips one bit of its own mask; one undo step; bit 15 preserved.
    struct Case {F flag;int part;bool on;std::size_t field;std::uint16_t expected;};
    for(const auto& c:std::vector<Case>{{F::Mute,0,false,16,0x0400},{F::Mute,14,true,16,0x4401},{F::Swing,9,true,18,0x7fff},{F::Swing,0,false,18,0x7dfe},
                                        {F::OutputLR,12,true,20,0x7fff},{F::OutputLR,13,false,20,0x4fff},{F::Accent,4,true,22,0x41f0},{F::Accent,14,false,22,0x01e0}}) {
        auto e=d;check(e.setPatternPartFlag(9,c.flag,c.part,c.on),"Part flag change recorded");
        auto expected=raw;be16(expected,h+c.field,c.expected);
        check(e.serialize()==expected && e.patternPartFlag(9,c.flag,c.part)==c.on,"A part flag changes exactly its bit");
        check(e.undo() && e.serialize()==raw && !e.isModified(),"Part flag undo");
        check(esx::Document::parse(expected).patternPartFlag(9,c.flag,c.part)==c.on,"Part flag survives serialization");
    }
    auto e=d;check(!e.setPatternPartFlag(9,F::Mute,0,true) && !e.canUndo(),"Setting the current flag is a no-op");
    // Solo mode: reported, mute edits refused, other masks still editable.
    check(d.patternSoloMode(10) && !d.patternSoloMode(9) && d.patternPartSoloed(10,0) && !d.patternPartSoloed(10,1) && !d.patternPartFlag(10,F::Mute,1),"Solo mode decoding");
    reject([&]{e.setPatternPartFlag(10,F::Mute,1,true);},"Mute edit accepted in Solo mode");
    check(e.setPatternPartFlag(10,F::Accent,3,true) && e.patterns()[10].partStatus[0]==(0x8000|0x7ffe),"Solo mask preserved while editing other masks");
    reject([&]{e.setPatternPartFlag(9,F::Mute,15,true);},"Part 15 accepted");
    reject([&]{e.setPatternPartFlag(9,F::Mute,-1,true);},"Negative part accepted");
    reject([&]{e.setPatternPartFlag(256,F::Mute,0,true);},"Invalid pattern accepted");
    // Masks travel with pattern copies and mix with other history.
    e=d;e.setPatternPartFlag(9,F::Mute,3,true);e.pastePattern(20,e.copyPattern(9));
    check(e.patterns()[20].partStatus[0]==0x0409 && e.patterns()[20].partStatus[3]==0x41e0,"Pasted pattern carries its part status");
    e.setPatternParameter(20,esx::PatternParameter::Swing,60);
    check(e.undo() && e.undo() && e.undo() && e.serialize()==raw,"Mixed part-status history unwinds exactly");
}
void stepTests() {
    auto raw=fixture();const auto h=0x200+12*4280;
    // Pattern 12: Drum 1 four on the floor (0x11), Drum 7B step 128, Stretch 2 step 3,
    // Slice step 16, Audio In step 9, Accent on 8ths (0x55); Keyboard 2 notes on steps 1 and 17.
    for(int b=0;b<16;++b) {raw[h+24+18+b]=0x11;raw[h+1130+2+b]=0x55;}
    raw[h+24+8*34+18+15]=0x80;raw[h+910+16]=0x04;raw[h+942+16+1]=0x80;raw[h+974+12+1]=0x01;
    for(int s=0;s<128;++s) raw[h+330+18+s]=raw[h+604+18+s]=0xbc;raw[h+604+18]=60;raw[h+604+18+16]=0x7f; // 0xbc: no note, C4 kept
    raw[h+24+3*34+18+15]=0xaa;raw[h+24+3*34+17]=0x02; // Drum 4: last byte set, neighbour motion status
    auto d=esx::Document::parse(raw);
    auto steps=d.patternSteps(12,0);
    check(steps.count()==32 && steps[0] && steps[4] && steps[124] && !steps[1],"Drum step bits: byte 0 bit 0 is step 1");
    check(d.patternSteps(12,8).count()==1 && d.patternSteps(12,8)[127],"Last step of the last page");
    check(d.patternSteps(12,12)[2] && d.patternSteps(12,13)[15] && d.patternSteps(12,14)[8],"Stretch, Slice and Audio In step offsets");
    check(d.patternSteps(12,15).count()==64 && d.patternSteps(12,15)[0] && !d.patternSteps(12,15)[1],"Accent step offset");
    check(d.patternSteps(12,10).count()==2 && d.patternSteps(12,10)[0] && d.patternSteps(12,10)[16] && d.patternSteps(12,9).none(),"Keyboard rows report steps holding a note");
    check(esx::patternStepRowName(15)=="Accent" && esx::patternStepRowName(14)=="Audio In" && esx::patternStepRowName(9)=="Keyboard 1","Step row names");
    check(esx::patternRowHasNotes(9) && esx::patternRowHasNotes(10) && !esx::patternRowHasNotes(14) && esx::patternRowHasGates(14) && !esx::patternRowHasGates(15) && !esx::patternRowHasGates(0),"Rows with notes and gates");
    // A single step toggles exactly one bit, as one undo step.
    struct Case {int row,step;bool on;std::size_t offset;std::uint8_t expected;};
    for(const auto& c:std::vector<Case>{{0,1,true,24+18,0x13},{0,0,false,24+18,0x10},{8,127,false,24+8*34+18+15,0x00},{11,0,true,878+16,0x01},
                                        {12,2,false,910+16,0x00},{13,15,false,942+16+1,0x00},{14,127,true,974+12+15,0x80},{15,9,true,1130+2+1,0x57},{3,120,true,24+3*34+18+15,0xab}}) {
        auto e=d;check(e.setPatternStep(12,c.row,c.step,c.on),"Step change recorded");
        auto expected=raw;expected[h+c.offset]=c.expected;
        check(e.serialize()==expected && e.patternSteps(12,c.row)[c.step]==c.on,"A step change flips exactly its bit");
        check(esx::Document::parse(expected).patternSteps(12,c.row)[c.step]==c.on,"Step survives serialization");
        check(e.undo() && e.serialize()==raw && !e.isModified() && e.redo() && e.serialize()==expected,"Step undo and redo");
    }
    auto e=d;check(!e.setPatternStep(12,0,0,true) && !e.canUndo(),"Setting the current step is a no-op");
    check(!e.setPatternSteps(12,0,d.patternSteps(12,0)) && !e.canUndo(),"Writing an unchanged row is a no-op");
    // Whole-row edits: one undo step, only the row bytes change, neighbours preserved.
    esx::PatternSteps row;for(int s=0;s<128;s+=2) row[s]=true;
    check(e.setPatternSteps(12,3,row) && e.patternSteps(12,3)==row,"Row replacement");
    auto expected=raw;for(int b=0;b<16;++b) expected[h+24+3*34+18+b]=0x55;
    check(e.serialize()==expected && e.patterns()[12].assignments==d.patterns()[12].assignments,"Row edit changes only the 16 step bytes");
    check(e.setPatternSteps(12,3,{}) && e.patternSteps(12,3).none(),"Row clear");
    check(e.undo() && e.serialize()==expected && e.undo() && e.serialize()==raw,"Row edits undo one at a time");
    // Masked steps (past Length or Last step) stay editable and untouched by parameter changes.
    e=d;e.setPatternParameter(12,esx::PatternParameter::Length,2);e.setPatternParameter(12,esx::PatternParameter::LastStep,12);
    check(e.patternSteps(12,0)==d.patternSteps(12,0),"Length and Last step keep step data");
    // Invalid inputs are refused atomically.
    reject([&]{e.setPatternStep(12,0,128,true);},"Step 129 accepted");
    reject([&]{e.setPatternStep(12,0,-1,true);},"Negative step accepted");
    reject([&]{e.setPatternStep(12,16,0,true);},"Row 16 accepted");
    reject([&]{e.patternSteps(256,0);},"Invalid pattern accepted");
    check(e.undo() && e.undo() && e.serialize()==raw,"Refused step edits leave history untouched");
    // Steps travel with pattern and part clipboards, and mix with other history.
    e=d;e.setPatternStep(12,5,7,true);e.pastePattern(30,e.copyPattern(12));
    check(e.patternSteps(30,5)[7] && e.patternSteps(30,15)==d.patternSteps(12,15),"Pasted pattern carries its steps");
    e.pastePatternPart(30,1,e.copyPatternPart(12,0));
    check(e.patternSteps(30,1)==d.patternSteps(12,0),"Pasted Drum part carries its steps");
    e.setPatternPartFlag(30,esx::PatternPartFlag::Accent,1,true);
    check(e.undo() && e.undo() && e.undo() && e.undo() && e.serialize()==raw,"Mixed step history unwinds exactly");
}
void partParameterTests() {
    using P=esx::PartParameter;
    auto raw=fixture();const auto h=0x200+50*4280;
    // Pattern 50: reserved bits set everywhere they exist (flags b6-7, mod b3, Audio In flags b5-7).
    for(int i=0;i<9;++i) {raw[h+24+34*i+13]=0xc0;raw[h+24+34*i+14]=0x08;raw[h+24+34*i+3]=0xff;}
    for(int k=0;k<2;++k) {raw[h+330+274*k+13]=0xc0;raw[h+330+274*k+14]=0x08;raw[h+330+274*k+3]=0xff;}
    for(int j=0;j<3;++j) {raw[h+878+32*j+11]=0xc0;raw[h+878+32*j+12]=0x08;}
    raw[h+974+7]=0xe0;raw[h+974+8]=0x09;raw[h+1130]=64;
    auto d=esx::Document::parse(raw);
    // Expected byte positions from the Korg tables, written independently of the engine.
    struct Where {int byte,shift,bits;};
    auto where=[](int row,P p)->std::optional<Where>{
        const bool drum=row<9,kbd=row==9||row==10,str=row>=11&&row<14,ain=row==14;
        if(row==15) {if(p==P::Level) return Where{0,0,8};if(p==P::MotionStatus) return Where{1,0,8};return {};}
        const int flags=drum||kbd?13:str?11:7,mod=drum||kbd?14:str?12:8;
        switch(p) {
            case P::Pitch: if(drum) return Where{8,0,8};if(str) return Where{6,0,8};return {};
            case P::Glide: if(kbd) return Where{4,0,8};return {};
            case P::FilterType: return Where{drum?4:kbd?5:str?2:0,0,8};
            case P::Cutoff: return Where{drum?5:kbd?6:str?3:1,0,8};
            case P::Resonance: return Where{drum?6:kbd?7:str?4:2,0,8};
            case P::EgIntensity: return Where{drum?7:kbd?8:str?5:3,0,8};
            case P::Level: return Where{drum||kbd?9:str?7:4,0,8};
            case P::Pan: return Where{drum||kbd?10:str?8:5,0,8};
            case P::EgTime: return Where{drum||kbd?11:str?9:6,0,8};
            case P::StartPoint: if(ain) return {};return Where{drum||kbd?12:10,0,8};
            case P::FxSelect: return Where{flags,0,2};
            case P::FxSend: return Where{flags,2,1};
            case P::Roll: return Where{flags,3,1};
            case P::AmpEg: return Where{flags,4,1};
            case P::Reverse: if(ain) return {};return Where{flags,5,1};
            case P::ModDest: return Where{mod,0,3};
            case P::ModType: return Where{mod,4,3};
            case P::BpmSync: return Where{mod,7,1};
            case P::ModSpeed: return Where{drum||kbd?15:str?13:9,0,8};
            case P::ModDepth: return Where{drum||kbd?16:str?14:10,0,8};
            case P::MotionStatus: return Where{drum||kbd?17:str?15:11,0,8};
        }
        return {};
    };
    auto partBase=[](int row)->std::size_t{return row<9?24+34*row:row<11?330+274*(row-9):row<14?878+32*(row-11):row==14?974:1130;};
    int fields=0;
    for(int row=0;row<16;++row) for(int i=0;i<esx::partParameterCount;++i) {
        const auto p=static_cast<P>(i);const auto w=where(row,p);
        check(esx::patternPartHasParameter(row,p)==w.has_value(),"Parameter presence follows the Korg tables");
        if(!w) {reject([&]{d.patternPartParameter(50,row,p);},"Absent parameter read accepted");auto e=d;reject([&]{e.setPatternPartParameter(50,row,p,0);},"Absent parameter write accepted");continue;}
        const auto offset=h+partBase(row)+std::size_t(w->byte);const int mask=((1<<w->bits)-1)<<w->shift;
        check(d.patternPartParameter(50,row,p)==((raw[offset]&mask)>>w->shift),"Parameter read uses its own bits");
        const auto range=esx::patternPartParameterRange(row,p);
        // Write the highest valid value different from the current one.
        int value=range.second;if(value==d.patternPartParameter(50,row,p)) value=range.first;
        auto e=d;check(e.setPatternPartParameter(50,row,p,value) && e.patternPartParameter(50,row,p)==value,"Parameter write");
        auto expected=raw;expected[offset]=std::uint8_t((raw[offset]&~mask)|(value<<w->shift));
        check(e.serialize()==expected,"A parameter write changes only its own bits; reserved bits are kept");
        check(esx::Document::parse(expected).patternPartParameter(50,row,p)==value,"Parameter survives serialization");
        check(e.undo() && e.serialize()==raw && !e.isModified() && e.redo() && e.serialize()==expected,"Parameter undo and redo");
        check(!e.setPatternPartParameter(50,row,p,value) && e.canUndo(),"Writing the current value is a no-op");
        reject([&]{e.setPatternPartParameter(50,row,p,range.second+1);},"Value above range accepted");
        reject([&]{e.setPatternPartParameter(50,row,p,range.first-1);},"Value below range accepted");
        ++fields;
    }
    check(fields==9*20+2*20+3*20+17+2,"Every documented parameter is mapped");
    check(esx::patternPartParameterRange(14,P::ModDest)==std::pair{1,3} && esx::patternPartParameterRange(0,P::ModDest)==std::pair{0,3},"Audio In modulates Cutoff, Amp or Pan only");
    check(!esx::patternPartParameterValid(15,P::MotionStatus,1) && esx::patternPartParameterValid(15,P::MotionStatus,2) && esx::patternPartParameterValid(0,P::MotionStatus,1),"Accent motion is Off or TrigHold");
    {auto e=d;reject([&]{e.setPatternPartParameter(50,15,P::MotionStatus,1);},"Accent Smooth accepted");reject([&]{e.setPatternPartParameter(256,0,P::Level,1);},"Invalid pattern accepted");
     reject([&]{e.setPatternPartParameter(50,16,P::Level,1);},"Row 16 accepted");check(!e.canUndo() && e.serialize()==raw,"Refused parameter writes are atomic");}
    // Parameters travel with the part clipboard.
    {auto e=d;e.setPatternPartParameter(50,2,P::Cutoff,33);e.pastePatternPart(51,4,e.copyPatternPart(50,2));
     check(e.patternPartParameter(51,4,P::Cutoff)==33 && e.patternPartParameter(51,4,P::ModType)==d.patternPartParameter(50,2,P::ModType),"Pasted Drum part carries its parameters");}
}
void sliceTests() {
    auto raw=fixture();raw[0x1b0100+40+37]=4; // sample 001 SLICE: 4 slices
    const auto h=0x200+70*4280;
    // Pattern 70: Drum 2 slice 3 of SLICE, Keyboard 1 All (low bits 5) of SLICE,
    // Drum 3 slice 4 of PLAIN (not a slice sample), Drum 4 Off with All.
    be16(raw,offset(70,1),1);raw[offset(70,1)+2]=2;raw[offset(70,1)+3]=0xff;
    be16(raw,offset(70,9),1);raw[offset(70,9)+2]=0x85;
    be16(raw,offset(70,2),2);raw[offset(70,2)+2]=3;
    raw[offset(70,3)+2]=0x80;
    auto d=esx::Document::parse(raw);
    check(esx::patternPartHasSlice(0) && esx::patternPartHasSlice(10) && !esx::patternPartHasSlice(11) && !esx::patternPartHasSlice(13) && !esx::patternPartHasSlice(14) && !esx::patternPartHasSlice(15),"Slice number on Drum and Keyboard rows only");
    check(d.samples()[1].slices==4 && d.samples()[2].slices==0,"Slice count from mono header byte 37");
    check(d.patternPartSlice(70,1)==2 && d.patternPartSlice(70,9)==-1 && d.patternPartSlice(70,2)==3 && d.patternPartSlice(70,3)==-1 && d.patternPartSlice(70,0)==0,"Slice numbers read, MSB = All");
    check(d.patternPartSliceCount(70,1)==4 && d.patternPartSliceCount(70,9)==4 && d.patternPartSliceCount(70,2)==0 && d.patternPartSliceCount(70,3)==0,"Slices of the assigned sample");
    {auto e=d;check(e.setPatternPartSlice(70,1,0) && e.patternPartSlice(70,1)==0,"Slice 1 chosen");
     auto expected=raw;expected[offset(70,1)+2]=0;check(e.serialize()==expected,"A slice write changes exactly one byte");
     check(e.undo() && e.serialize()==raw && e.redo() && e.serialize()==expected,"Slice undo and redo");
     check(e.setPatternPartSlice(70,1,-1) && e.patternPartSlice(70,1)==-1,"All chosen");
     expected[offset(70,1)+2]=0x80;check(e.serialize()==expected,"All sets the MSB");}
    {auto e=d;check(e.setPatternPartSlice(70,9,3) && e.serialize()[offset(70,9)+2]==3,"Keyboard slice 4");
     check(!e.setPatternPartSlice(70,9,3),"Unchanged slice is a no-op");
     check(e.undo() && e.serialize()==raw,"Keyboard slice undo");
     check(!e.setPatternPartSlice(70,9,-1) && e.canRedo() && e.serialize()==raw,"All on All keeps the low bits and is a no-op");}
    auto e=d;
    reject([&]{e.setPatternPartSlice(70,1,4);},"Slice past the sample accepted");
    reject([&]{e.setPatternPartSlice(70,1,-2);},"Slice -2 accepted");
    reject([&]{e.setPatternPartSlice(70,2,0);},"Slice on a sample without slices accepted");
    reject([&]{e.setPatternPartSlice(70,3,-1);},"Slice on an Off part accepted");
    reject([&]{e.setPatternPartSlice(70,11,0);},"Slice on Stretch accepted");
    reject([&]{e.patternPartSlice(70,14);},"Slice read on Audio In accepted");
    reject([&]{e.setPatternPartSlice(256,1,0);},"Invalid pattern accepted");
    check(!e.canUndo() && e.serialize()==raw,"Refused slice writes are atomic");
    // Assigning a sliced sample makes the slice editable; the part clipboard carries the byte.
    check(e.setPatternSample(70,2,1) && e.patternPartSliceCount(70,2)==4 && e.setPatternPartSlice(70,2,1),"Slice after assigning a slice sample");
    check(e.pastePatternPart(70,4,e.copyPatternPart(70,2)) && e.patternPartSlice(70,4)==1,"Slice travels with the part clipboard");
}
void songTests() {
    using SP=esx::SongParameter;
    auto raw=fixture();const std::size_t s0=0x130000,s1=s0+528,s2=s0+2*528,ev=0x138400;
    // Song 0 (A.01 A.02 A.01 A.03): 3 events on positions 0, 1, 3; Song 1 (1 position): 2 events; Song 2: 1 event.
    raw[s0+10]=1;raw[s0+13]=3;raw[s0+272+1]=0xfe;be16(raw,s0+14,3);
    be16(raw,s1+14,2);std::copy_n("SECOND  ",8,raw.begin()+s2);be16(raw,s2+8,(90<<7)|5);be16(raw,s2+14,1);
    const std::uint8_t events[6][8]={{0,0x00,1,0xf7,0,0,0x53,0xe7},{1,0x13,0x40,0,5,0,0,0},{3,0x7f,2,3,0,0,0x3c,0x80},
                                     {0,0x20,1,0xf7,0,0,0x43,0xe7},{0,0x21,0x40,0,6,0,0,0},{0,0x05,2,3,0,0,0x2d,0}};
    for(int i=0;i<6;++i) std::copy_n(events[i],8,raw.begin()+ev+i*8);
    auto d=esx::Document::parse(raw);
    const auto& song=d.songs()[0];
    check(song.slot()=="01" && song.name=="SongOne" && song.length==4 && song.tempoLock && !song.muteHold && song.nextSong==3 && song.events==3,"Song header fields");
    check(song.positions.size()==4 && song.positions[1].pattern==1 && song.positions[1].noteOffset==-2 && song.positions[3].pattern==2,"Song positions with signed note offsets");
    check(d.songs()[2].name=="SECOND" && std::abs(d.songs()[2].tempo-90.5)<1e-9 && d.songs()[1].name.empty(),"Other songs");
    check(d.songEventProblem().empty() && d.songPositionEvents(0)==std::vector<int>{1,1,0,1} && d.songPositionEvents(1)==std::vector<int>{2},"Events per position");
    auto onlyBytes=[&](const esx::Document& e,std::vector<std::pair<std::size_t,std::uint8_t>> expected){
        auto want=raw;for(const auto& [o,v]:expected) want[o]=v;return e.serialize()==want;};
    {auto e=d;check(e.renameSong(0,"Live 1") && e.songs()[0].name=="Live 1" && onlyBytes(e,{{s0,'L'},{s0+1,'i'},{s0+2,'v'},{s0+3,'e'},{s0+4,' '},{s0+5,'1'},{s0+6,' '},{s0+7,' '}}),"Song rename writes the name bytes");
     check(e.undo() && e.serialize()==raw && e.redo(),"Song rename undo/redo");
     check(e.renameSong(0,"") && e.songs()[0].name.empty() && [&]{const auto b=e.serialize();return std::all_of(b.begin()+s0,b.begin()+s0+8,[](std::uint8_t c){return c==' ';});}(),"An empty song name stores spaces");
     check(!e.renameSong(1,"") && !e.renameSong(1,"   "),"Blank name on a blank song is a no-op");
     reject([&]{e.renameSong(0,"TOOLONGNAME");},"Song name of 11 characters accepted");reject([&]{e.renameSong(0,"Caffè");},"Accented song name accepted");}
    {auto e=d;check(e.setSongTempo(2,1285) && std::abs(e.songs()[2].tempo-128.5)<1e-9 && onlyBytes(e,{{s2+8,std::uint8_t(((128<<7)|5)>>8)},{s2+9,std::uint8_t(((128<<7)|5)&255)}}),"Song tempo packed as on patterns");
     check(!e.setSongTempo(2,1285),"Same tempo is a no-op");reject([&]{e.setSongTempo(2,199);},"Tempo 19.9 accepted");reject([&]{e.setSongTempo(2,3001);},"Tempo 300.1 accepted");}
    {auto e=d;check(e.setSongParameter(0,SP::TempoLock,0) && !e.songs()[0].tempoLock && onlyBytes(e,{{s0+10,0}}),"Tempo lock off");
     check(e.setSongParameter(0,SP::MuteHold,1) && e.songs()[0].muteHold,"Mute hold on");
     check(e.setSongParameter(0,SP::NextSong,64) && e.songs()[0].nextSong==64 && e.setSongParameter(0,SP::NextSong,0) && e.songs()[0].nextSong==0,"Next song 64 and Off");
     check(!e.setSongParameter(0,SP::MuteHold,1),"Unchanged switch is a no-op");
     reject([&]{e.setSongParameter(0,SP::NextSong,65);},"Next song 65 accepted");reject([&]{e.setSongParameter(0,SP::TempoLock,2);},"Tempo lock 2 accepted");
     reject([&]{e.setSongParameter(64,SP::TempoLock,1);},"Song 65 accepted");}
    {auto e=d;check(e.setSongPosition(0,2,{255,-24}) && onlyBytes(e,{{s0+16+2,255},{s0+272+2,0xe8}}) && e.songs()[0].positions[2]==esx::SongPosition{255,-24},"Position pattern and note offset");
     reject([&]{e.setSongPosition(0,4,{0,0});},"Position past the length accepted");reject([&]{e.setSongPosition(0,0,{256,0});},"Pattern 256 accepted");
     reject([&]{e.setSongPosition(0,0,{0,25});},"Note offset 25 accepted");}
    {auto e=d;check(e.insertSongPosition(0,1,{7,12}) && e.songs()[0].length==5 && e.songs()[0].positions[1]==esx::SongPosition{7,12} && e.songs()[0].positions[2].pattern==1,"Insert a position");
     const auto b=e.serialize();
     check(b[s0+11]==4 && b[ev]==0 && b[ev+8]==2 && b[ev+16]==4 && b[ev+24]==0 && b[ev+40]==0 && e.songPositionEvents(0)==std::vector<int>{1,0,1,0,1},"Insert renumbers the following events only");
     check(e.undo() && e.serialize()==raw && e.redo() && e.serialize()==b,"Insert is one undo step");
     check(e.insertSongPosition(0,5,{9,0}) && e.songs()[0].positions[5].pattern==9,"Append at the end");}
    {auto e=d;check(e.removeSongPosition(0,1) && e.songs()[0].length==3 && e.songs()[0].events==2 && e.songs()[0].positions[1].pattern==0,"Remove a position with its event");
     const auto b=e.serialize();
     check(b[s0+11]==2 && b[s0+16+3]==0 && b[s0+272+3]==0 && b[s0+15]==2,"Freed position cleared, event count updated");
     check(std::equal(raw.begin()+ev,raw.begin()+ev+8,b.begin()+ev) && b[ev+8]==2 && std::equal(raw.begin()+ev+17,raw.begin()+ev+24,b.begin()+ev+9),"Remaining events renumbered");
     check(std::equal(raw.begin()+ev+24,raw.begin()+ev+48,b.begin()+ev+16) && std::all_of(b.begin()+ev+40,b.begin()+ev+48,[](std::uint8_t c){return c==0;}),"Following songs' events packed, tail cleared");
     check(e.songs()[1].events==2 && e.songPositionEvents(1)==std::vector<int>{2} && e.songEventProblem().empty(),"Other songs keep their events");
     check(e.undo() && e.serialize()==raw,"Remove is one undo step");
     check(e.removeSongPosition(0,2) && e.serialize()[s0+15]==3 && e.songs()[0].positions[2].pattern==2,"Removing a position without events keeps the events");}
    {auto e=d;check(e.moveSongPosition(0,0,3) && e.songs()[0].positions[3].pattern==0 && e.songs()[0].positions[0]==esx::SongPosition{1,-2},"Move the first position to the end");
     const auto b=e.serialize();
     check(b[ev]==0 && b[ev+1]==0x13 && b[ev+8]==2 && b[ev+9]==0x7f && b[ev+16]==3 && b[ev+17]==0x00 && std::equal(raw.begin()+ev+24,raw.begin()+ev+48,b.begin()+ev+24),"Events follow their positions and stay sorted");
     check(e.moveSongPosition(0,3,0) && e.serialize()==raw,"Moving back restores the bytes");
     check(!e.moveSongPosition(0,1,1),"Move onto itself is a no-op");}
    {auto e=d;reject([&]{e.removeSongPosition(1,0);},"Removing the only position accepted");
     reject([&]{e.insertSongPosition(0,5,{0,0});},"Insert past the end accepted");reject([&]{e.moveSongPosition(0,0,4);},"Move past the end accepted");
     for(int i=1;i<256;++i) e.insertSongPosition(3,i,{i,0});
     check(e.songs()[3].length==256,"256 positions");reject([&]{e.insertSongPosition(3,0,{0,0});},"257th position accepted");}
    // Events on positions that do not exist: structural edits of songs with events are refused.
    {auto bad=raw;bad[ev+16]=9;auto e=esx::Document::parse(bad);
     check(!e.songEventProblem().empty() && e.songPositionEvents(0)==std::vector<int>{0,0,0,0},"Unrecognised event layout reported");
     reject([&]{e.insertSongPosition(0,0,{0,0});},"Insert with unrecognised events accepted");
     check(e.setSongPosition(0,0,{5,0}) && e.insertSongPosition(4,1,{0,0}),"Positions of songs without events stay editable");}
    // Pattern moves still update the edited positions.
    {auto e=d;e.insertSongPosition(0,0,{5,0});check(e.transferPattern(5,9,esx::PatternTransferMode::Move,true,true) && e.songs()[0].positions[0].pattern==9,"Pattern move updates an inserted position");}
}
void globalTests() {
    using G=esx::GlobalParameter;
    auto raw=fixture();const std::size_t g=0x20;
    // Factory defaults (TABLE13): protect on, Audio In stereo, all MIDI messages, bend +2, channels 1/2/10.
    const std::uint8_t head[10]={1,0x5a,0,1,0,0xff,14,0,1,9};std::copy_n(head,10,raw.begin()+g);
    for(int i=0;i<13;++i) raw[g+10+i]=std::uint8_t(36+i);for(int i=0;i<33;++i) raw[g+23+i]=std::uint8_t(40+i);
    for(int i=0;i<128;++i) raw[g+64+i]=std::uint8_t(i*2);raw[g+56]=0x77;
    auto d=esx::Document::parse(raw);
    check(d.globalParameter(G::MemoryProtect)==1 && d.globalParameter(G::ArpControl)==0 && d.globalParameter(G::AudioInMode)==1 && d.globalParameter(G::MidiClock)==0,"Global switches read");
    check(d.globalParameter(G::NoteEnable)==1 && d.globalParameter(G::ProgramChangeEnable)==1 && d.globalParameter(G::PitchBendRange)==2,"MIDI flags and signed bend range");
    check(d.globalParameter(G::Keyboard1Channel)==1 && d.globalParameter(G::Keyboard2Channel)==2 && d.globalParameter(G::DrumChannel)==10,"MIDI channels shown from 1");
    check(d.globalDrumNote(0)==36 && d.globalDrumNote(12)==48 && d.globalControlNumber(32)==72 && d.patternSetPattern(127)==254,"Note, CC and pattern set tables");
    check(esx::globalDrumNotePart(9)=="Stretch 1" && esx::globalControlName(0)=="Mod Speed" && esx::globalControlName(32)=="FX Chain","Table names");
    check(esx::globalControlNumberValid(1) && !esx::globalControlNumberValid(6) && !esx::globalControlNumberValid(32) && !esx::globalControlNumberValid(38) && esx::globalControlNumberValid(95) && !esx::globalControlNumberValid(96) && !esx::globalControlNumberValid(0),"Assignable CC numbers");
    struct Case {G parameter;int value;std::size_t byte;std::uint8_t stored;};
    for(const auto& c:std::vector<Case>{{G::MemoryProtect,0,0,0},{G::ArpControl,1,2,1},{G::AudioInMode,0,3,0},{G::MidiClock,2,4,2},{G::SysExEnable,0,5,0xfd},
                                        {G::ProgramChangeEnable,0,5,0xf7},{G::PitchBendRange,-12,6,0},{G::PitchBendRange,12,6,24},{G::Keyboard1Channel,16,7,15},{G::DrumChannel,1,9,0}}) {
        auto e=d;check(e.setGlobalParameter(c.parameter,c.value) && e.globalParameter(c.parameter)==c.value,"Global write");
        auto expected=raw;expected[g+c.byte]=c.stored;check(e.serialize()==expected,"A global write changes one byte, flags only their bit");
        check(e.undo() && e.serialize()==raw && e.redo() && e.serialize()==expected,"Global undo and redo");
    }
    auto e=d;
    check(!e.setGlobalParameter(G::NoteEnable,1) && !e.canUndo(),"Unchanged flag is a no-op");
    reject([&]{e.setGlobalParameter(G::MidiClock,3);},"Clock 3 accepted");reject([&]{e.setGlobalParameter(G::PitchBendRange,13);},"Bend 13 accepted");
    reject([&]{e.setGlobalParameter(G::DrumChannel,0);},"Channel 0 accepted");reject([&]{e.setGlobalParameter(G::DrumChannel,17);},"Channel 17 accepted");
    reject([&]{e.setGlobalDrumNote(13,0);},"Drum note 14 accepted");reject([&]{e.setGlobalDrumNote(0,128);},"Note 128 accepted");
    reject([&]{e.setGlobalControlNumber(0,6);},"CC 6 accepted");reject([&]{e.setGlobalControlNumber(33,10);},"Control 34 accepted");
    reject([&]{e.setPatternSetPattern(128,0);},"Pattern set 129 accepted");reject([&]{e.setPatternSetPattern(0,256);},"Pattern 256 accepted");
    check(!e.canUndo() && e.serialize()==raw,"Refused global writes are atomic");
    check(e.setGlobalDrumNote(11,35) && e.setGlobalControlNumber(5,74) && e.setPatternSetPattern(16,255),"Table writes");
    {auto expected=raw;expected[g+10+11]=35;expected[g+23+5]=74;expected[g+64+16]=255;check(e.serialize()==expected,"Table writes touch only their bytes; reserved bytes kept");}
    while(e.canUndo()) e.undo();check(e.serialize()==raw,"Global edits undo");
}
void effectTests() {
    using E=esx::EffectParameter;
    auto raw=fixture();const auto h=0x200+60*4280;
    // Pattern 60: FX1 Reverb, FX2 BPM Sync Delay with motion on, FX3 EQ; neighbours set.
    const std::uint8_t fx[12]={0,40,90,0, 1,45,64,1, 13,70,20,0};for(int i=0;i<12;++i) raw[h+1148+i]=fx[i];
    raw[h+1147]=0x5a;raw[h+1160]=0x12;
    auto d=esx::Document::parse(raw);
    check(d.patternEffectParameter(60,0,E::Edit1)==40 && d.patternEffectParameter(60,1,E::Type)==1 && d.patternEffectParameter(60,1,E::Motion)==1 && d.patternEffectParameter(60,2,E::Edit2)==20,"Effect bytes at 1148, 1152, 1156");
    check(esx::patternEffectTypeName(0)=="Reverb" && esx::patternEffectTypeName(13)=="EQ" && esx::patternEffectTypeName(15)=="HPF","Effect names (TABLE24)");
    check(esx::patternEffectEditName(1,1)=="Time" && esx::patternEffectEditName(8,2)=="Offset" && esx::patternEffectEditName(10,1)=="Sensitivity" && esx::patternEffectEditName(13,2)=="High Gain (12kHz)","Edit names per type");
    check(esx::patternEffectEditText(13,1,64)=="0" && esx::patternEffectEditText(13,2,127)=="+63" && esx::patternEffectEditText(8,2,1)=="-63" && esx::patternEffectEditText(8,1,1)=="1","Signed edits for EQ and Talking Mod offset");
    check(esx::patternEffectEditText(1,1,0)=="1/64" && esx::patternEffectEditText(1,1,127)=="1/1" && esx::patternEffectEditText(3,1,64)=="3/16" && esx::patternEffectEditText(2,1,64)=="64" && esx::patternEffectEditText(1,2,64)=="64","BPM Sync divisions for delay times only");
    reject([]{esx::patternEffectTypeName(16);},"Type 17 accepted");reject([]{esx::patternEffectEditName(0,3);},"Edit 3 accepted");reject([]{esx::patternEffectEditText(0,1,128);},"Edit value 128 accepted");
    struct Case {int fx;E parameter;int value;};
    for(const auto& c:std::vector<Case>{{0,E::Type,15},{0,E::Edit1,0},{1,E::Edit2,127},{1,E::Motion,0},{2,E::Type,4},{2,E::Motion,1},{2,E::Edit1,99}}) {
        auto e=d;check(e.setPatternEffectParameter(60,c.fx,c.parameter,c.value) && e.patternEffectParameter(60,c.fx,c.parameter)==c.value,"Effect write");
        auto expected=raw;expected[h+1148+std::size_t(c.fx)*4+std::size_t(c.parameter)]=std::uint8_t(c.value);
        check(e.serialize()==expected,"An effect write changes exactly one byte");
        check(e.undo() && e.serialize()==raw && e.redo() && e.serialize()==expected,"Effect undo and redo");
    }
    auto e=d;check(!e.setPatternEffectParameter(60,0,E::Edit1,40) && !e.canUndo(),"Unchanged effect value is a no-op");
    reject([&]{e.setPatternEffectParameter(60,0,E::Type,16);},"Effect type 16 accepted");
    reject([&]{e.setPatternEffectParameter(60,0,E::Edit1,128);},"Edit 128 accepted");
    reject([&]{e.setPatternEffectParameter(60,0,E::Motion,2);},"Motion 2 accepted");
    reject([&]{e.setPatternEffectParameter(60,3,E::Type,0);},"FX4 accepted");
    reject([&]{e.setPatternEffectParameter(60,-1,E::Type,0);},"FX0 accepted");
    reject([&]{e.setPatternEffectParameter(256,0,E::Type,0);},"Invalid pattern accepted");
    reject([&]{e.patternEffectParameter(60,3,E::Type);},"FX4 read accepted");
    check(!e.canUndo() && e.serialize()==raw,"Refused effect writes are atomic");
    // Effects travel with the pattern clipboard.
    e.setPatternEffectParameter(60,2,E::Type,7);e.pastePattern(61,e.copyPattern(60));
    check(e.patternEffectParameter(61,2,E::Type)==7 && e.patternEffectParameter(61,1,E::Motion)==1,"Pasted pattern carries its effects");
}
void motionTests() {
    // Motion-capable operations ("O" in the Motion Seq column of TABLE25), copied from the Korg table.
    const std::set<int> recordable{0x4,0x5,0x6,0x7,0x8,0x9,0xa,0xb,0xc,0xd,0xe,0xf,0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x24,0x25,0x26,0x27,0x28,0x29,0x2a,0x2b,0x2c,0x2d,0x2e,0x2f,0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x44,0x45,0x46,0x47,0x48,0x49,0x4a,0x4b,0x4c,0x4d,0x4e,0x4f,0x50,0x51,0x52,0x53,0x54,0x55,0x56,0x64,0x65,0x66,0x67,0x68,0x69,0x6a,0x6b,0x6c,0x6d,0x6e,0x6f,0x70,0x71,0x72,0x73,0x74,0x75,0x76,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0x8b,0x8c,0x8d,0x8e,0x8f,0x90,0x91,0x92,0x93,0x94,0x95,0x96,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xab,0xac,0xad,0xae,0xaf,0xb0,0xb1,0xb2,0xb3,0xb4,0xb5,0xb6,0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xcb,0xcc,0xcd,0xce,0xcf,0xd0,0xd1,0xd2,0xd3,0xd4,0xd5,0xd6,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xeb,0xec,0xed,0xee,0xef,0xf0,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0x104,0x105,0x106,0x107,0x108,0x109,0x10a,0x10b,0x10c,0x10d,0x10e,0x10f,0x110,0x111,0x112,0x113,0x114,0x115,0x116,0x123,0x125,0x126,0x127,0x128,0x129,0x12a,0x12b,0x12c,0x12d,0x12e,0x12f,0x130,0x131,0x132,0x133,0x134,0x135,0x136,0x143,0x145,0x146,0x147,0x148,0x149,0x14a,0x14b,0x14c,0x14d,0x14e,0x14f,0x150,0x151,0x152,0x153,0x154,0x155,0x156,0x164,0x165,0x166,0x167,0x168,0x169,0x16a,0x16b,0x16c,0x16d,0x16e,0x16f,0x170,0x171,0x172,0x173,0x174,0x175,0x176,0x184,0x185,0x186,0x187,0x188,0x189,0x18a,0x18b,0x18c,0x18d,0x18e,0x18f,0x190,0x191,0x192,0x193,0x194,0x195,0x196,0x1a4,0x1a5,0x1a6,0x1a7,0x1a8,0x1a9,0x1aa,0x1ab,0x1ac,0x1ad,0x1ae,0x1af,0x1b0,0x1b1,0x1b2,0x1b3,0x1b4,0x1b5,0x1b6,0x1c5,0x1c6,0x1c7,0x1c8,0x1ca,0x1cb,0x1cc,0x1cd,0x1ce,0x1d0,0x1d1,0x1d2,0x1d3,0x1d4,0x1d5,0x1d6,0x1e0,0x1e5,0x1e6,0x1e9,0x1ea,0x1ed,0x1ee};
    int recognised=0;
    for(int op=0;op<0x200;++op) {
        bool named=true;try {esx::patternMotionName(op);}catch(const std::runtime_error&){named=false;}
        check(named==(recordable.count(op)>0),"Recognised motion operations match TABLE25");recognised+=named;
    }
    check(recognised==289,"289 recordable parameters");
    check(esx::patternMotionName(0x2a)=="Drum 2 · Level" && esx::patternMotionName(0x146)=="Keyboard 2 · Cutoff" && esx::patternMotionName(0x1e0)=="Accent · Level" && esx::patternMotionName(0x1e9)=="FX2 · Edit 1","Motion names");
    check(esx::patternMotionRow(0x2a)==1 && esx::patternMotionRow(0x1c6)==14 && esx::patternMotionRow(0x1e0)==15 && esx::patternMotionRow(0x1e5)==-1 && esx::patternMotionEffect(0x1ee)==2 && esx::patternMotionEffect(0x146)==-1,"Motion rows and effects");
    check(esx::patternMotionValueText(0x4,64)=="0" && esx::patternMotionValueText(0x4,0)=="-64" && esx::patternMotionValueText(0xb,127)=="R63" && esx::patternMotionValueText(0x5,0x20)=="HPF" && esx::patternMotionValueText(0x5,0x7f)=="BPF+","Signed, pan and filter values (*T1-2)");
    check(esx::patternMotionValueText(0x11,0x2a)=="FX1" && esx::patternMotionValueText(0x11,0x2b)=="FX2" && esx::patternMotionValueText(0x11,0x56)=="FX3","Effect select thresholds (*T1-3)");
    check(esx::patternMotionValueText(0x12,0x0f)=="Saw" && esx::patternMotionValueText(0x12,0x10)=="Squ" && esx::patternMotionValueText(0x12,0x3f)=="S&H" && esx::patternMotionValueText(0x12,0x40)=="EG","Mod type thresholds (*T1-4)");
    check(esx::patternMotionValueText(0x15,0x60)=="Pan" && esx::patternMotionValueText(0x1d5,0x3f)=="Cutoff" && esx::patternMotionValueText(0x1d5,0x40)=="Amp" && esx::patternMotionValueText(0x1d5,0x60)=="Pan","Mod destinations (*T1-5, Audio In *T1-7)");
    check(esx::patternMotionValueText(0xe,63)=="Off" && esx::patternMotionValueText(0xe,64)=="On" && esx::patternMotionValueText(0xd,64)=="EG" && esx::patternMotionValueText(0x123,0)=="Off","On/off values");
    reject([]{esx::patternMotionValueText(0x4,128);},"Motion value 128 accepted");
    auto raw=fixture();const auto h=0x200+70*4280;
    // Pattern 70: slot 0 Drum 2 Level ramp with steps 0-3 cleared (one keeping 0x45); slot 1 FX1 Edit 2; slots 2-23 empty.
    auto slot=[&](int m){return h+1160+std::size_t(m)*130;};
    for(int m=0;m<24;++m) {raw[slot(m)]=raw[slot(m)+1]=0xff;for(int s=0;s<128;++s) raw[slot(m)+2+s]=0x80;}
    raw[slot(0)]=0x00;raw[slot(0)+1]=0x2a;for(int s=0;s<128;++s) raw[slot(0)+2+s]=std::uint8_t(s);
    for(int s=0;s<4;++s) raw[slot(0)+2+s]=0x80;raw[slot(0)+2+2]=0xc5;
    raw[slot(1)]=0x01;raw[slot(1)+1]=0xe6;for(int s=0;s<128;++s) raw[slot(1)+2+s]=std::uint8_t(127-s);
    auto d=esx::Document::parse(raw);
    auto motions=d.patternMotions(70);
    check(motions.size()==2 && motions[0].slot==0 && motions[0].operation==0x2a && motions[1].operation==0x1e6,"Used motion slots only");
    check(motions[0].values[0]==-1 && motions[0].values[2]==-1 && motions[0].values[4]==4 && motions[0].values[127]==127 && motions[1].values[0]==127,"Motion values, MSB = no value");
    auto e=d;check(e.editPatternMotion(70,0,{{0,10},{5,-1},{127,0}}),"Motion edit");
    auto expected=raw;expected[slot(0)+2]=10;expected[slot(0)+2+5]=0x85;expected[slot(0)+2+127]=0;
    check(e.serialize()==expected,"Motion edit writes only its value bytes; clearing keeps the low bits");
    check(e.undo() && e.serialize()==raw && e.redo() && e.serialize()==expected,"Motion edit is one undo step");
    e=d;check(e.editPatternMotion(70,0,{{2,0x45}}) && e.serialize()[slot(0)+2+2]==0x45 && e.patternMotions(70)[0].values[2]==0x45,"Restoring a cleared value");
    check(!e.editPatternMotion(70,0,{{2,0x45}}) && !e.editPatternMotion(70,0,{{0,-1}}),"Unchanged motion values are a no-op");
    e=d;reject([&]{e.editPatternMotion(70,2,{{0,1}});},"Edit of an empty slot accepted");
    reject([&]{e.editPatternMotion(70,24,{{0,1}});},"Slot 25 accepted");
    reject([&]{e.editPatternMotion(70,0,{{128,1}});},"Step 129 accepted");
    reject([&]{e.editPatternMotion(70,0,{{0,128}});},"Value 128 accepted");
    reject([&]{e.editPatternMotion(70,0,{{0,-2}});},"Value -2 accepted");
    reject([&]{e.editPatternMotion(70,0,{{3,1},{3,2}});},"Same step twice accepted");
    reject([&]{e.patternMotions(256);},"Invalid pattern accepted");
    check(!e.canUndo() && e.serialize()==raw,"Refused motion edits are atomic");
    e.editPatternMotion(70,1,{{9,9}});e.pastePattern(71,e.copyPattern(70));
    check(e.patternMotions(71).size()==2 && e.patternMotions(71)[1].values[9]==9,"Pasted pattern carries its motion sequences");
}
void motionSlotTests() {
    const auto ops=esx::patternMotionOperations();
    check(ops.size()==289 && std::is_sorted(ops.begin(),ops.end()) && ops.front()==0x4 && ops.back()==0x1ee,"Recordable operations list");
    auto raw=fixture();const auto h=0x200+80*4280;auto slot=[&](int m){return h+1160+std::size_t(m)*130;};
    // Pattern 80: slots 0-1 used (Drum 2 Level 0x2a, Keyboard 2 Cutoff 0x146); Drum 3 motion Off, Drum 2 Smooth, FX2 motion off.
    for(int m=0;m<24;++m) {raw[slot(m)]=raw[slot(m)+1]=0xff;for(int s=0;s<128;++s) raw[slot(m)+2+s]=0x80;}
    raw[slot(0)]=0x00;raw[slot(0)+1]=0x2a;for(int s=0;s<128;++s) raw[slot(0)+2+s]=std::uint8_t(s);
    raw[slot(1)]=0x01;raw[slot(1)+1]=0x46;for(int s=0;s<128;++s) raw[slot(1)+2+s]=std::uint8_t(s|0x80);
    raw[h+24+2*34+17]=0;raw[h+24+34+17]=1;raw[h+1148+4+3]=0;raw[h+1131]=0;
    auto d=esx::Document::parse(raw);
    // Insertion keeps the order by operation number and switches the part Motion on.
    auto e=d;check(e.addPatternMotion(80,0x46)==1,"Drum 3 Cutoff goes between Drum 2 and Keyboard 2");
    auto m=e.patternMotions(80);
    check(m.size()==3 && m[0].operation==0x2a && m[1].operation==0x46 && m[2].operation==0x146 && m[2].values[5]==-1,"Slots stay packed and ordered");
    bool empty=true;for(int s=0;s<128;++s) empty&=m[1].values[std::size_t(s)]==-1;check(empty,"A new recording has no values");
    check(e.patternPartParameter(80,2,esx::PartParameter::MotionStatus)==1,"Adding switches the part Motion to Smooth");
    {auto now=e.serialize();check(now[slot(1)]==0x00 && now[slot(1)+1]==0x46 && now[slot(1)+2]==0x80 && now[slot(2)+1]==0x46 && now[slot(2)+2+5]==0x85,"Raw slot bytes after insertion");}
    check(e.undo() && e.serialize()==raw && !e.isModified(),"Adding is one undo step, Motion switch included");
    // Part already playing motion: status unchanged. Effect edits switch the effect Motion on; Accent uses TrigHold.
    e=d;e.addPatternMotion(80,0x2b);check(e.patternPartParameter(80,1,esx::PartParameter::MotionStatus)==1 && e.patternMotions(80)[1].operation==0x2b,"Drum 2 Pan after Drum 2 Level; Smooth kept");
    e=d;check(e.addPatternMotion(80,0x1ea)==2 && e.patternEffectParameter(80,1,esx::EffectParameter::Motion)==1,"FX2 Edit 2 appended, FX2 Motion on");
    e=d;check(e.addPatternMotion(80,0x4)==0 && e.patternMotions(80)[1].operation==0x2a,"Drum 1 Pitch first");
    e=d;e.addPatternMotion(80,0x1e0);check(e.patternPartParameter(80,15,esx::PartParameter::MotionStatus)==2,"Accent Motion switched to TrigHold");
    e=d;reject([&]{e.addPatternMotion(80,0x2a);},"Duplicate recording accepted");
    reject([&]{e.addPatternMotion(80,0x17);},"Motion status recorded");
    reject([&]{e.addPatternMotion(80,0x1e4);},"FX type recorded");
    reject([&]{e.addPatternMotion(80,0x124);},"Keyboard pitch recorded");
    reject([&]{e.addPatternMotion(256,0x4);},"Invalid pattern accepted");
    check(!e.canUndo() && e.serialize()==raw,"Refused additions are atomic");
    // Full pattern: 24 recordings.
    for(int i=0;i<22;++i) e.addPatternMotion(80,ops[std::size_t(60+i)]);
    check(e.patternMotions(80).size()==24,"24 recordings");
    {const auto full=e.serialize();reject([&]{e.addPatternMotion(80,0x4);},"25th recording accepted");check(e.serialize()==full,"Refused 25th recording is atomic");}
    // Removal packs the following recordings and leaves an empty last slot.
    e=d;check(e.removePatternMotion(80,0),"Remove first recording");
    m=e.patternMotions(80);check(m.size()==1 && m[0].slot==0 && m[0].operation==0x146 && m[0].values[5]==-1,"Following recording moves up");
    {auto now=e.serialize();check(now[slot(1)]==0xff && now[slot(1)+1]==0xff && now[slot(1)+2]==0x80 && now[slot(0)+2+5]==0x85,"Freed slot is empty; moved bytes kept exactly");}
    check(e.patternPartParameter(80,1,esx::PartParameter::MotionStatus)==1,"Removing keeps the Motion switch");
    check(e.undo() && e.serialize()==raw,"Removing is one undo step");
    reject([&]{e.removePatternMotion(80,2);},"Removing an empty slot accepted");
    reject([&]{e.removePatternMotion(80,24);},"Slot 25 accepted");
    check(e.removePatternMotion(80,1) && e.removePatternMotion(80,0) && e.patternMotions(80).empty(),"All recordings removed");
    check(e.undo() && e.undo() && e.serialize()==raw,"Removals undo in order");
}
void noteTests() {
    auto raw=fixture();const auto h=0x200+40*4280;const auto k1=h+330,k2=h+604,ai=h+974;
    // Pattern 40: Keyboard 1 off steps keeping C4 (0xbc), E2 on step 1 and A3 kept on off step 2;
    // Keyboard 2 all off at A0; Audio In step 1 on. Gates 0.75 by default, a few long ones.
    for(int s=0;s<128;++s) {raw[k1+18+s]=0xbc;raw[k2+18+s]=0x95;raw[k1+146+s]=raw[k2+146+s]=raw[ai+28+s]=0x02;}
    raw[k1+18]=40;raw[k1+18+1]=0x80|57;raw[k1+146]=0x03;raw[k1+146+5]=0xff;raw[ai+12]=0x01;raw[ai+28]=0x80;
    raw[k1+17]=0x02;raw[k2]=0x81;raw[ai+11]=0x01;raw[h+1130]=0x77; // neighbours: motion status, sample MSB, accent level
    auto d=esx::Document::parse(raw);
    check(esx::patternGateSteps(0)==0.25 && esx::patternGateSteps(3)==1.0 && esx::patternGateSteps(127)==32 && esx::patternGateSteps(128)==32.5
          && esx::patternGateSteps(191)==64 && esx::patternGateSteps(192)==65 && esx::patternGateSteps(255)==128,"Gate table *T7-1");
    check(esx::patternGateLabel(2)=="0,75" && esx::patternGateLabel(3)=="1,00" && esx::patternGateLabel(128)=="32,50" && esx::patternGateLabel(255)=="128,00","Gate labels");
    check(esx::patternNoteName(0)=="C-1" && esx::patternNoteName(60)=="C4" && esx::patternNoteName(61)=="C#4" && esx::patternNoteName(127)=="G9","Note names");
    reject([]{esx::patternGateSteps(256);},"Gate 256 accepted");reject([]{esx::patternNoteName(128);},"Note 128 accepted");
    auto st=d.patternStep(40,9,0);check(st.on && st.note==40 && st.gate==3,"Keyboard step on with note and gate");
    st=d.patternStep(40,9,1);check(!st.on && st.note==57 && st.gate==2,"Off Keyboard step keeps its pitch");
    st=d.patternStep(40,14,0);check(st.on && st.note==-1 && st.gate==0x80,"Audio In step has a gate but no note");
    st=d.patternStep(40,0,0);check(st.note==-1 && st.gate==-1,"Drum step has neither note nor gate");
    // Switching a Keyboard step on or off flips only the MSB and restores the kept pitch.
    struct Byte {std::size_t offset;std::uint8_t value;};
    auto expect=[&](const std::vector<Byte>& bytes){auto x=raw;for(const auto& b:bytes) x[b.offset]=b.value;return x;};
    auto e=d;check(e.setPatternStep(40,9,1,true) && e.patternStep(40,9,1).note==57,"Keyboard step switched on");
    check(e.serialize()==expect({{k1+18+1,57}}),"Switching on clears only the MSB");
    check(e.setPatternStep(40,9,0,false) && e.serialize()==expect({{k1+18+1,57},{k1+18,0x80|40}}),"Switching off sets only the MSB");
    check(e.undo() && e.undo() && e.serialize()==raw && !e.isModified(),"Keyboard step undo");
    // Whole-row writes keep every pitch.
    e=d;esx::PatternSteps all;all.set();check(e.setPatternSteps(40,10,all),"Keyboard row switched on");
    for(int s=0;s<128;++s) check(e.patternStep(40,10,s).on && e.patternStep(40,10,s).note==0x15,"Row write keeps pitches");
    check(e.setPatternSteps(40,10,{}) && e.serialize()==raw && e.undo() && e.undo() && !e.canUndo(),"Row clear restores the original bytes");
    // Note and gate edits, one undo step each, only their bytes.
    e=d;check(e.editPatternSteps(40,9,{{2,true,64,7}}),"Note, gate and state in one edit");
    check(e.serialize()==expect({{k1+18+2,64},{k1+146+2,7}}),"Edit writes the note and gate bytes only");
    check(e.editPatternSteps(40,9,{{1,{},62,{}}}) && !e.patternStep(40,9,1).on && e.patternStep(40,9,1).note==62,"Note change on an off step keeps it off");
    check(e.editPatternSteps(40,9,{{0,{},{},255}}) && e.patternStep(40,9,0).gate==255 && e.patternStep(40,9,0).note==40,"Gate change keeps the note");
    check(!e.editPatternSteps(40,9,{{0,true,40,255}}),"Unchanged edit is a no-op");
    check(e.undo() && e.undo() && e.undo() && e.serialize()==raw,"Note edits undo one at a time");
    // Several steps in one edit (e.g. repeat a bar with notes and gates, transposition).
    e=d;std::vector<esx::PatternStepEdit> bar;for(int s=0;s<16;++s) bar.push_back({16+s,s==0,40+s,s});
    check(e.editPatternSteps(40,9,bar) && e.patternStep(40,9,16).on && e.patternStep(40,9,31).note==55 && e.patternStep(40,9,31).gate==15,"Multi-step edit");
    check(e.undo() && e.serialize()==raw && e.redo() && e.patternStep(40,9,20).note==44,"Multi-step edit is one undo step");
    // Audio In: gate edits and step state touch their own bytes; the bitmap neighbour is kept.
    e=d;check(e.editPatternSteps(40,14,{{1,true,{},9},{0,{},{},0}}),"Audio In state and gates");
    check(e.serialize()==expect({{ai+12,0x03},{ai+28+1,9},{ai+28,0}}),"Audio In edit writes the bitmap and gate bytes only");
    check(e.patternSteps(40,14)[0] && e.patternSteps(40,14)[1],"Audio In steps");
    check(esx::Document::parse(e.serialize()).patternStep(40,14,1).gate==9,"Gate survives serialization");
    // Drum and Accent rows accept state edits only.
    e=d;check(e.editPatternSteps(40,15,{{3,true,{},{}}}) && e.patternSteps(40,15)[3],"Accent state edit");
    reject([&]{e.editPatternSteps(40,0,{{0,{},60,{}}});},"Note on a Drum row accepted");
    reject([&]{e.editPatternSteps(40,14,{{0,{},60,{}}});},"Note on Audio In accepted");
    reject([&]{e.editPatternSteps(40,15,{{0,{},{},3}});},"Gate on Accent accepted");
    reject([&]{e.editPatternSteps(40,9,{{0,{},128,{}}});},"Note 128 accepted");
    reject([&]{e.editPatternSteps(40,9,{{0,{},-1,{}}});},"Negative note accepted");
    reject([&]{e.editPatternSteps(40,9,{{0,{},{},256}});},"Gate 256 accepted");
    reject([&]{e.editPatternSteps(40,9,{{128,true,{},{}}});},"Step 129 accepted");
    reject([&]{e.editPatternSteps(40,9,{{4,true,{},{}},{4,false,{},{}}});},"Same step twice accepted");
    reject([&]{e.editPatternSteps(256,9,{{0,true,{},{}}});},"Invalid pattern accepted");
    reject([&]{e.patternStep(40,9,128);},"Step 129 read accepted");
    check(e.undo() && e.serialize()==raw && !e.canUndo(),"Refused note edits are atomic");
    // Notes travel with the Keyboard part clipboard.
    e=d;e.editPatternSteps(40,9,{{5,true,72,{}}});e.pastePatternPart(41,10,e.copyPatternPart(40,9));
    check(e.patternStep(41,10,5).on && e.patternStep(41,10,5).note==72 && e.patternStep(41,10,5).gate==255,"Pasted Keyboard part carries notes and gates");
}
}
int main() {try {metadataTests();assignmentTests();mixedTests();clipboardAndTransferTests();parameterTests();partStatusTests();stepTests();noteTests();partParameterTests();sliceTests();songTests();globalTests();effectTests();motionTests();motionSlotTests();std::cout<<checks<<" pattern editing checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
