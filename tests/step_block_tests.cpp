#include "esx.hpp"
#include <algorithm>
#include <functional>
#include <iostream>
#include <stdexcept>
namespace {
int checks=0;
void check(bool value,const char* why) {++checks;if(!value) throw std::runtime_error(why);}
void reject(const std::function<void()>& f,const char* why) {bool failed=false;try {f();}catch(const std::runtime_error&) {failed=true;}check(failed,why);}
void be16(std::vector<std::uint8_t>& b,std::size_t p,unsigned v) {b.at(p)=v>>8;b.at(p+1)=v&255;}
void be32(std::vector<std::uint8_t>& b,std::size_t p,unsigned v) {for(int i=3;i>=0;--i){b.at(p+i)=v&255;v>>=8;}}
// Independent TABLE6..10/23 offsets, not obtained from the implementation.
constexpr int offsets[]={42,76,110,144,178,212,246,280,314,348,622,894,926,958,986,1132};
int gateOffset(int row) {return row==9?476:row==10?750:1002;}
esx::Document fixture() {
    std::vector<std::uint8_t> b(esx::audioBase+16,0);
    const std::uint8_t magic[]={'K','O','R','G',0,0,0,0x71,'E','S','X',0};
    std::copy(magic,magic+12,b.begin());std::copy(magic,magic+8,b.begin()+0x1b0000);
    std::fill(b.begin()+0x1b0100,b.begin()+0x1b3f00,255);
    for(int p=0;p<256;++p) {
        const auto base=0x200+p*4280;be16(b,base+8,120<<7);b[base+11]=2;b[base+13]=15;
        for(int part=0;part<14;++part) be16(b,base+esx::patternPartOffset(part),65535);
        for(int row=0;row<16;++row) {
            if(row==9 || row==10) {
                for(int s=0;s<128;++s) b[base+offsets[row]+s]=std::uint8_t(((s+row+p)%2?128:0)|((s*3+row+p)%128));
            } else for(int i=0;i<16;++i) b[base+offsets[row]+i]=std::uint8_t((i*37+row*11+p)%256);
            if(row==9 || row==10 || row==14) for(int s=0;s<128;++s) b[base+gateOffset(row)+s]=std::uint8_t((s*7+row+p)%256);
        }
    }
    be32(b,esx::audioBase,0x80007fff);be32(b,esx::audioBase+8,0x017ffffe);be32(b,esx::audioBase+12,0x00ffffff);
    return esx::Document::parse(std::move(b));
}
std::vector<std::uint8_t> expectedPaste(std::vector<std::uint8_t> bytes,int pattern,int row,int step,const esx::StepBlock& block,int lastStep=16) {
    const auto base=0x200+pattern*4280;
    for(std::size_t r=0;r<block.rows.size();++r) {
        const int target=row+int(r);int s=step;
        for(const auto& cell:block.rows[r].steps) {
            while(s%16>=lastStep) ++s;
            if(target==9 || target==10) bytes.at(base+offsets[target]+s)=std::uint8_t(cell.note|(cell.on?0:128));
            else {auto& byte=bytes.at(base+offsets[target]+s/8);const auto bit=std::uint8_t(1u<<(s%8));byte=cell.on?std::uint8_t(byte|bit):std::uint8_t(byte&~bit);}
            if(target==9 || target==10 || target==14) bytes.at(base+gateOffset(target)+s)=std::uint8_t(cell.gate);
            ++s;
        }
    }
    return bytes;
}
void same(const esx::StepBlock& a,const esx::StepBlock& b) {
    check(a.rows.size()==b.rows.size() && a.width()==b.width(),"Block dimensions changed");
    for(std::size_t r=0;r<a.rows.size();++r) for(int s=0;s<a.width();++s) {
        const auto& x=a.rows[r].steps[std::size_t(s)];const auto& y=b.rows[r].steps[std::size_t(s)];
        check(x.on==y.on && x.note==y.note && x.gate==y.gate,"State, hidden note or gate not preserved by clipboard");
    }
}
void tests() {
    auto d=fixture();const auto before=d.serialize();d.markSaved();
    const auto mixed=d.copyPatternStepBlock(0,{8,15,2,6});
    check(mixed.rows.size()==8 && mixed.width()==5,"Mixed block shape must match the rectangle");
    check(mixed.rows[1].kind==esx::StepBlockRowKind::Keyboard && mixed.rows[6].kind==esx::StepBlockRowKind::AudioIn,"Rows must retain their data format");
    check(d.serialize()==before && !d.isModified() && !d.canUndo(),"Copy must not edit or create history");
    check(d.pastePatternStepBlock(1,8,10,mixed),"Paste into another pattern must edit");
    const auto expected=expectedPaste(before,1,8,10,mixed);
    check(d.serialize()==expected,"Paste changed bytes outside step state, notes and gates");
    same(mixed,d.copyPatternStepBlock(1,{8,15,10,14}));
    check(d.undo() && !d.canUndo() && d.serialize()==before && !d.isModified(),"A multi-row paste must undo in one step to the original bytes");
    check(d.redo() && d.serialize()==expected,"Redo must restore the exact paste");d.markSaved();
    check(!d.pastePatternStepBlock(1,8,10,mixed) && !d.isModified(),"Pasting identical data must be a no-op");
    check(d.undo() && d.isModified() && d.redo() && !d.isModified(),"Paste must respect the save point");
    auto clean=fixture();const auto original=clean.serialize();
    auto clearExpected=original;
    for(int r=8;r<=15;++r) for(int s=2;s<=6;++s) {
        const auto pos=0x200+offsets[r]+((r==9 || r==10)?s:s/8);
        clearExpected[pos]=(r==9 || r==10)?std::uint8_t(clearExpected[pos]|128):std::uint8_t(clearExpected[pos]&~(1u<<(s%8)));
    }
    check(clean.clearPatternStepBlock(0,{8,15,2,6}) && clean.serialize()==clearExpected,"Clear must preserve notes, gates, adjacent bits and all other data");
    check(!clean.clearPatternStepBlock(0,{8,15,2,6}),"Clearing an empty block must be a no-op");
    check(clean.undo() && !clean.canUndo() && clean.serialize()==original,"Clear must undo as one entry");
    auto drum=clean.copyPatternStepBlock(0,{0,2,0,3});
    check(clean.pastePatternStepBlock(0,3,14,drum),"Trigger block must span a bar boundary");
    check(clean.serialize()==expectedPaste(original,0,3,14,drum),"Cross-bar paste altered unrelated bits");
    same(drum,clean.copyPatternStepBlock(0,{3,5,14,17}));
    clean.undo();
    const auto single=clean.copyPatternStepBlock(0,{0,0,0,3});
    for(int row:{5,11,12,13,15}) {
        const auto old=clean.serialize();clean.pastePatternStepBlock(0,row,20,single);
        check(clean.serialize()==expectedPaste(old,0,row,20,single),"Trigger rows must be compatible including Stretch, Slice and Accent");clean.undo();
    }
    const auto stable=clean.serialize();
    for(int row:{0,7,9,13,14,15}) {
        reject([&]{clean.pastePatternStepBlock(0,row,0,mixed);},"Mixed incompatible or overflowing rows were accepted");
        check(clean.serialize()==stable,"Rejected paste must be atomic");
    }
    const auto key=clean.copyPatternStepBlock(0,{9,9,0,5});
    reject([&]{clean.pastePatternStepBlock(0,0,0,key);},"Keyboard data pasted to triggers");
    reject([&]{clean.pastePatternStepBlock(0,14,0,key);},"Keyboard data pasted to Audio In");
    reject([&]{clean.pastePatternStepBlock(0,10,46,key);},"Paste silently truncated at pattern end");
    reject([&]{clean.copyPatternStepBlock(0,{-1,2,0,2});},"Negative source row accepted");
    reject([&]{clean.copyPatternStepBlock(0,{0,16,0,2});},"Source row overflow accepted");
    reject([&]{clean.copyPatternStepBlock(0,{2,0,0,2});},"Reversed row bounds accepted");
    reject([&]{clean.copyPatternStepBlock(256,{0,0,0,2});},"Missing pattern accepted");
    reject([&]{clean.copyPatternStepBlock(0,{0,0,-1,2});},"Negative source step accepted");
    reject([&]{clean.copyPatternStepBlock(0,{0,0,0,48});},"Source beyond Length accepted");
    reject([&]{clean.pastePatternStepBlock(0,0,0,{});},"Empty clipboard accepted");
    auto malformed=key;malformed.rows[0].steps[0].note=128;
    reject([&]{clean.pastePatternStepBlock(0,9,0,malformed);},"Invalid note accepted");
    malformed=key;malformed.rows[0].steps[0].gate=256;
    reject([&]{clean.pastePatternStepBlock(0,9,0,malformed);},"Invalid gate accepted");
    malformed=drum;malformed.rows[1].steps.pop_back();
    reject([&]{clean.pastePatternStepBlock(0,0,0,malformed);},"Ragged clipboard accepted");
    check(clean.serialize()==stable && !clean.canUndo(),"Validation failures must not edit bytes or undo history");
    clean.setPatternParameter(0,esx::PatternParameter::LastStep,12);clean.markSaved();const auto maskedBefore=clean.serialize();
    auto cross=clean.copyPatternStepBlock(0,{9,10,10,18});
    check(cross.width()==5,"Copy must skip masked columns across bars");
    check(clean.pastePatternStepBlock(0,9,27,cross),"Paste must skip masked columns across bars");
    check(clean.serialize()==expectedPaste(maskedBefore,0,9,27,cross,12),"Paste changed masked notes or gates");
    check(clean.undo() && clean.serialize()==maskedBefore,"Masked cross-bar paste must undo atomically");
    reject([&]{clean.clearPatternStepBlock(0,{0,0,12,16});},"A masked endpoint was accepted");
    reject([&]{clean.pastePatternStepBlock(0,9,47,cross);},"Paste onto a masked endpoint was accepted");
    check(clean.serialize()==maskedBefore,"Rejected masked edits changed bytes");
    auto other=fixture();check(other.pastePatternStepBlock(2,9,4,cross),"Clipboard must be independent of its source document");
    auto reopened=esx::Document::parse(other.serialize());same(cross,reopened.copyPatternStepBlock(2,{9,10,4,8}));
    // Largest rectangle: all rows and all 128 storage steps, one history entry.
    auto full=fixture();full.setPatternParameter(0,esx::PatternParameter::Length,8);full.setPatternParameter(1,esx::PatternParameter::Length,8);
    full=esx::Document::parse(full.serialize());const auto fullBefore=full.serialize();const auto all=full.copyPatternStepBlock(0,{0,15,0,127});
    check(all.rows.size()==16 && all.width()==128,"Maximum block shape is wrong");
    check(full.pastePatternStepBlock(1,0,0,all) && full.serialize()==expectedPaste(fullBefore,1,0,0,all),"Maximum paste must change only its step fields");
    check(full.undo() && !full.canUndo() && full.serialize()==fullBefore,"Maximum paste must undo in one entry");
    // Overlap reads from an owned snapshot: no propagation from the destination.
    auto overlap=fixture();const auto snap=overlap.copyPatternStepBlock(0,{9,10,0,7});const auto old=overlap.serialize();
    overlap.pastePatternStepBlock(0,9,2,snap);
    check(overlap.serialize()==expectedPaste(old,0,9,2,snap),"Overlapping paste must use an immutable snapshot");
}
}
int main(int argc,char** argv) {
    try {
        tests();
        if(argc==3) {
            auto d=esx::Document::load(std::filesystem::u8path(argv[1]));const auto before=d.serialize();
            const auto clip=d.copyPatternStepBlock(0,{7,10,0,3});d.pastePatternStepBlock(255,7,8,clip);
            check(d.serialize()==expectedPaste(before,255,7,8,clip),"Factory paste failed independent full-file comparison");
            d.saveCopy(std::filesystem::u8path(argv[2]));const auto reopened=esx::Document::load(std::filesystem::u8path(argv[2]));
            check(reopened.serialize()==d.serialize(),"Saved block edits must reopen byte-identically");
        }
        std::cout<<checks<<" step block checks passed\n";return 0;
    } catch(const std::exception& e) {std::cerr<<"After "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
}
