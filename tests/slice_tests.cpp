#include "esx.hpp"
#include "pattern_playback.hpp"
#include <algorithm>
#include <functional>
#include <iostream>
#include <stdexcept>
namespace {
int checks=0;
void check(bool value,const char* why) {++checks;if(!value) throw std::runtime_error(why);}
void reject(const std::function<void()>& f,const char* why) {bool failed=false;try {f();} catch(const std::runtime_error&) {failed=true;}check(failed,why);}
void be32(std::vector<std::uint8_t>& b,std::size_t p,std::uint32_t v) {for(int i=3;i>=0;--i){b.at(p+i)=v&255;v>>=8;}}
void be16(std::vector<std::uint8_t>& b,std::size_t p,std::uint16_t v) {b.at(p)=v>>8;b.at(p+1)=v&255;}
std::vector<std::uint8_t> fixture() {
    std::vector<std::uint8_t> b(esx::audioBase,0);
    const std::uint8_t magic[]={'K','O','R','G',0,0,0,0x71,'E','S','X',0};
    std::copy(magic,magic+12,b.begin());std::copy(magic,magic+8,b.begin()+0x1b0000);
    std::fill(b.begin()+0x1b0100,b.begin()+0x1b3f00,255);
    for(int p=0;p<256;++p)for(int k=0;k<14;++k)
        be16(b,0x200+p*4280+(k<9?24+k*34:k<11?330+(k-9)*274:878+(k-11)*32),65535);
    for(int n:{0,256}) {
        bool st=n==256;int channels=st?2:1;std::size_t h=st?0x1b2900:0x1b0100;
        std::fill(b.begin()+h,b.begin()+h+(st?44:40),0);std::copy_n(st?"Stereo  ":"Mono    ",8,b.begin()+h);
        be32(b,h+(st?28:20),7);if(!st) be32(b,h+24,3);
        be32(b,h+(st?32:28),44100);b[h+(st?40:36)]=255;
        for(int ch=0;ch<channels;++ch) {
            auto a=b.size()-esx::audioBase,z=a+32;b.resize(esx::audioBase+z+4,0);
            be32(b,esx::audioBase+a,0x80007fff);be32(b,esx::audioBase+a+4,a);be32(b,esx::audioBase+a+8,z);
            b[esx::audioBase+a+12]=0;b[esx::audioBase+a+13]=st?ch+1:0;be16(b,esx::audioBase+a+14,65535);
            for(int i=0;i<8;++i) be16(b,esx::audioBase+a+16+i*2,(ch?-1:1)*(i*1000-3000));
            be32(b,h+8+ch*8,a);be32(b,h+12+ch*8,z);
        }
    }
    auto end=b.size()-esx::audioBase;b.resize(b.size()+16,0);
    be32(b,b.size()-16,0x80007fff);be32(b,b.size()-12,end);be32(b,b.size()-8,0x017ffffe);be32(b,b.size()-4,0x00ffffff);
    be32(b,0x1b0020,1);be32(b,0x1b0024,1);be32(b,0x1b0028,end);
    b[0xe0]=0xa7;b[0x1b0100+35]=0x5a;b[0x1b4200+37]=0x66;
    return b;
}
std::size_t index(const esx::Document& d,int n) {
    for(std::size_t i=0;i<d.samples().size();++i) if(d.samples()[i].number==n) return i;
    throw std::runtime_error("Missing sample");
}
const esx::Sample& sample(const esx::Document& d,int n) {return d.samples()[index(d,n)];}
std::vector<std::uint8_t> slicedFixture() {
    auto b=fixture();
    const auto h=0x1b0100,t=0x1b4200;
    for(int i=0;i<2048;++i) b[t+i]=static_cast<std::uint8_t>(i*31+17);
    b[h+37]=3;b[h+38]=0x5a;b[h+39]=8;
    for(int i=0;i<3;++i) {be32(b,t+i*16,i*3);be32(b,t+i*16+8,2);}
    for(int row:{0,1,2,3,9}) be16(b,0x200+esx::patternPartOffset(row),0);
    b[0x200+esx::patternPartOffset(0)+2]=1;
    b[0x200+esx::patternPartOffset(1)+2]=2;
    b[0x200+esx::patternPartOffset(2)+2]=0x8c; // All with nonzero low bits.
    b[0x200+esx::patternPartOffset(3)+2]=127; // Dangling, retained raw.
    b[0x200+esx::patternPartOffset(9)+2]=2;
    return b;
}
void editing() {
    const auto bytes=slicedFixture();auto doc=esx::Document::parse(bytes);
    const auto pcm=doc.wav(sample(doc,0));const auto memory=doc.audioBytes();
    check(doc.sampleSlices(sample(doc,0)).size()==3,"Read original table");
    check(!doc.setSampleSliceRange(0,0,0,1) && doc.serialize()==bytes && doc.undoDepth()==0,"Unchanged legacy boundaries must not normalize metadata or create history");
    check(doc.setSampleSliceRange(0,0,1,2),"Edit slice endpoints");
    auto expected=bytes;be32(expected,0x1b4200,1);be32(expected,0x1b4200+4,2);be32(expected,0x1b4200+12,65536);
    check(doc.serialize()==expected,"Boundary edit recalculates its tail while retaining other records and unused bytes");
    check(doc.wav(sample(doc,0))==pcm && doc.audioBytes()==memory,"Slice edit must preserve PCM and memory use");
    check(!doc.setSampleSliceRange(0,0,1,2),"Same endpoints must not create history");
    const auto depth=doc.undoDepth();
    reject([&]{doc.setSampleSliceRange(0,0,0,3);},"Reject overlap with next slice");
    reject([&]{doc.setSampleSliceRange(0,1,1,4);},"Reject overlap with preceding slice");
    reject([&]{doc.setSampleSliceRange(0,0,3,2);},"Reject inverted range");
    reject([&]{doc.setSampleSliceRange(0,0,0,8);},"Reject beyond audio");
    reject([&]{doc.setSampleSliceRange(256,0,0,1);},"Reject stereo");
    reject([&]{doc.setSampleSliceRange(1,0,0,1);},"Reject missing sample");
    reject([&]{doc.setSampleSliceRange(0,-1,0,1);},"Reject negative slice");
    check(doc.serialize()==expected && doc.undoDepth()==depth,"All invalid edits must be atomic");
    check(doc.undo() && doc.serialize()==bytes && !doc.isModified(),"Undo restores every original byte and clean state");
    check(doc.redo() && doc.serialize()==expected,"Redo restores endpoint edit");
    doc.markSaved();check(!doc.isModified(),"Slice save point clean");
    check(doc.undo() && doc.isModified(),"Undo past save point dirty");
    check(doc.redo() && !doc.isModified(),"Redo to save point clean");
    check(doc.setSampleSliceSteps(0,16),"Edit slice duration");
    auto duration=expected;duration[0x1b0100+39]=16;
    check(doc.serialize()==duration && doc.sampleSliceSteps(sample(doc,0))==16,"Duration modifies only byte 39 and updates playback mapping");
    check(!doc.setSampleSliceSteps(0,16),"Repeated duration no-op");
    reject([&]{doc.setSampleSliceSteps(0,0);},"Zero duration rejected");
    reject([&]{doc.setSampleSliceSteps(0,129);},"Excess duration rejected");
}
void structure() {
    const auto bytes=slicedFixture();auto doc=esx::Document::parse(bytes);
    const auto refs=doc.previewSliceRemap(0,0,true);
    check(refs.size()==3 && refs[0].before==1 && refs[0].after==2,"Preview lists every affected Drum/Keyboard reference");
    check(doc.splitSampleSlice(0,0,1),"Split first slice");
    auto expected=bytes;expected[0x1b0100+37]=4;
    std::copy_n(bytes.begin()+0x1b4200+16,32,expected.begin()+0x1b4200+32);
    std::copy_n(bytes.begin()+0x1b4200,16,expected.begin()+0x1b4200+16);
    be32(expected,0x1b4200+8,1);be32(expected,0x1b4200+16,1);be32(expected,0x1b4200+24,1);
    for(int at:{0x1b4200,0x1b4210}) {be32(expected,at+4,1);be32(expected,at+12,65536);}
    for(int row:{0,1,9}) ++expected[0x200+esx::patternPartOffset(row)+2];
    check(doc.serialize()==expected,"Split shifts complete records and remaps only affected references");
    check(doc.patternPartSlice(0,2)==-1 && doc.patternPartSlice(0,3)==127,"All and dangling references remain unchanged");
    auto slices=doc.sampleSlices(sample(doc,0));
    check(slices.size()==4 && slices[0].length==1 && slices[1].start==1 && slices[1].length==1,"Split neither loses nor repeats a frame");
    check(doc.undo() && doc.serialize()==bytes,"One undo restores table, flags and every reference");
    check(doc.redo() && doc.serialize()==expected,"One redo restores structural edit");
    reject([&]{doc.splitSampleSlice(0,0,0);},"Split at start rejected");
    reject([&]{doc.splitSampleSlice(0,0,1);},"Split beyond single-frame slice rejected");
    doc.undo();
    check(doc.mergeSampleSlices(0,0),"Merge across a gap");
    slices=doc.sampleSlices(sample(doc,0));
    check(slices.size()==2 && slices[0].start==0 && slices[0].length==5 && slices[1].start==6,"Merge includes the gap and keeps following positions");
    check(doc.patternPartSlice(0,0)==0 && doc.patternPartSlice(0,1)==1 && doc.patternPartSlice(0,9)==1,"References to merged and subsequent slices remapped");
    auto merged=doc.serialize();
    auto expectedMerge=bytes;expectedMerge[0x1b0100+37]=2;
    be32(expectedMerge,0x1b4200+4,5);be32(expectedMerge,0x1b4200+8,5);be32(expectedMerge,0x1b4200+12,65536);
    std::copy_n(bytes.begin()+0x1b4220,16,expectedMerge.begin()+0x1b4210);
    --expectedMerge[0x200+esx::patternPartOffset(0)+2];--expectedMerge[0x200+esx::patternPartOffset(1)+2];--expectedMerge[0x200+esx::patternPartOffset(9)+2];
    check(merged==expectedMerge,"Merge recalculates only merged metadata and preserves unused records and remapped references");
    reject([&]{doc.mergeSampleSlices(0,1);},"Merge last rejected");
    check(doc.undo() && doc.serialize()==bytes,"Undo merge restores gap, opaque metadata and references");
}
void composition() {
    auto doc=esx::Document::parse(slicedFixture());doc.splitSampleSlice(0,0,1);
    const auto edited=doc.serialize(),pcm=doc.wav(sample(doc,0));
    doc.setSampleRange(index(doc,0),1,6);doc.setSamplePlayLevel(index(doc,0),12);
    auto composite=doc.serialize();
    check(sample(doc,0).slices==4 && doc.sampleSlices(sample(doc,0))[1].start==1,"Markers and Play level retain pending slices");
    auto loaded=esx::Document::parse(composite);
    check(loaded.serialize()==composite && loaded.sampleSlices(sample(loaded,0)).size()==4 && loaded.wav(sample(loaded,0))==pcm,"Round-trip exact with unrelated edits");
    auto clip=doc.copySample(0);
    doc.pasteSamples({clip},{1});
    check(sample(doc,1).slices==4 && doc.sampleSlices(sample(doc,1))[1].start==1 && doc.wav(sample(doc,1))==pcm,"Clipboard carries edited slice metadata and PCM");
    doc.setSampleSliceRange(1,1,1,2);check(doc.sampleSlices(sample(doc,0))[1].length==1,"Editing a pasted sample leaves source alone");
    doc.undo();doc.undo();check(doc.serialize()==composite,"Undo paste restores other slice overrides");
    doc.transferSample(0,1,true);
    check(sample(doc,1).slices==4 && doc.patterns()[0].assignments[0]==1,"Move carries table and assignments");
    doc.setSampleSliceSteps(1,32);check(doc.sampleSliceSteps(sample(doc,1))==32,"Moved table remains editable");
    doc.undo();doc.undo();check(doc.serialize()==composite,"Move undo restores source override exactly");
    doc.replaceWav(0,esx::WavAudio{32000,1,{1,2,3,4,5,6,7,8,9}});
    check(!sample(doc,0).slice && doc.sampleSlices(sample(doc,0)).empty(),"Replacement clears pending slices");
    doc.undo();check(doc.serialize()==composite,"Replacement undo restores slices");
    doc.deleteSamples({0},true);doc.undo();check(doc.serialize()==composite,"Deletion undo restores slices");
    doc.transferSamples({{0,1}},esx::SampleTransferMode::Copy);
    check(sample(doc,1).slices==4,"Batch copy carries edited slices");doc.undo();
    doc.undo();doc.undo();check(doc.serialize()==edited,"Undo unrelated edits returns exact slice-only state");
}
void swapAndReplacement() {
    auto doc=esx::Document::parse(slicedFixture());doc.splitSampleSlice(0,0,1);doc.transferSample(0,1,false);
    doc.setSampleSliceRange(1,1,1,2);const auto before=doc.serialize();
    doc.transferSamples({{0,1}},esx::SampleTransferMode::Swap);
    check(doc.sampleSlices(sample(doc,0))[1].length==2 && doc.sampleSlices(sample(doc,1))[1].length==1,"Swap composes two distinct pending slice tables");
    doc.undo();check(doc.serialize()==before,"Swap undo restores both pending slice tables");
    const auto sameAudio=esx::WavAudio::parse(doc.wav(sample(doc,0)));
    check(!doc.replaceWav(0,sameAudio) && doc.serialize()==before,"Identical PCM replacement retains slices without a history entry");
}
std::uint32_t word(const std::vector<std::uint8_t>& b,std::size_t p) {
    return std::uint32_t(b.at(p))<<24|std::uint32_t(b.at(p+1))<<16|std::uint32_t(b.at(p+2))<<8|b.at(p+3);
}
std::array<std::uint32_t,3> tail(const esx::Document& d,int n,int slice=0) {
    const auto b=d.serialize();const auto at=0x1b4200+std::size_t(n)*2048+std::size_t(slice)*16;
    return {word(b,at+4),word(b,at+8),word(b,at+12)};
}
esx::Document withPcm(const std::vector<std::int16_t>& pcm) {
    // Reuse immutable initial bytes; each test still gets its own document.
    static const auto empty=esx::Document::blank(esx::LibraryFormat::Esx1Sd).serialize();
    auto d=esx::Document::parse(empty);d.importWav(esx::WavAudio{44100,1,pcm},"TAIL",0);return d;
}
void tailMetadata() {
    for(int frames:{1,88,264,528,1319}) {
        auto d=withPcm(std::vector<std::int16_t>(frames,1234));const auto before=d.serialize();
        d.createSampleSlices(0);
        check(tail(d,0)==std::array<std::uint32_t,3>{std::uint32_t(frames),std::uint32_t(frames),65536},"Short region has no tail interval and unity Q16");
        check(d.undo() && d.serialize()==before,"Short metadata creation is a single undoable edit");
    }
    for(auto value:{0,5000,-32768,32767}) {
        auto d=withPcm(std::vector<std::int16_t>(1320,std::int16_t(value)));d.createSampleSlices(0);
        check(tail(d,0)==std::array<std::uint32_t,3>{923,1320,65536},"Threshold and flat/silent/full-scale tie select last candidate with unity gain");
    }
    auto pcm=std::vector<std::int16_t>(2048,2000);std::fill(pcm.end()-264,pcm.end(),500);
    auto d=withPcm(pcm);d.createSampleSlices(0);
    check(tail(d,0)==std::array<std::uint32_t,3>{1287,2048,16384},"Tail peak one quarter of loop peak gives exact Q16 quarter");
    const auto complete=d.serialize(),audio=d.wav(sample(d,0));const auto depth=d.undoDepth();
    check(!d.setSampleSliceRange(0,0,0,2047) && d.serialize()==complete && d.undoDepth()==depth,"Repeated endpoints do not recalculate or add undo");
    d.setSampleSliceRange(0,0,1,2047);
    check(tail(d,0)==std::array<std::uint32_t,3>{1287,2047,16384},"Tail coordinates are relative to changed start");
    check(d.wav(sample(d,0))==audio,"Metadata calculations do not alter PCM");
    d.undo();check(d.serialize()==complete,"Range undo restores every metadata byte");
    d.splitSampleSlice(0,0,1024);
    check(tail(d,0)==std::array<std::uint32_t,3>{1024,1024,65536} && tail(d,0,1)==std::array<std::uint32_t,3>{1024,1024,65536},"Both short split halves get recalculated metadata");
    const auto split=d.serialize();d.mergeSampleSlices(0,0);
    auto merged=complete;std::copy_n(split.begin()+0x1b4210,16,merged.begin()+0x1b4210);
    check(d.serialize()==merged,"Merge regenerates the active record and preserves the former last unused record");
    d.undo();check(d.serialize()==split,"Merged metadata and count undo together");d.undo();
    auto clip=d.copySample(0);d.pasteSamples({clip},{1});const auto copied=d.serialize();
    d.setSampleSliceRange(1,0,1,2047);
    check(tail(d,1)==std::array<std::uint32_t,3>{1287,2047,16384} && tail(d,0)==std::array<std::uint32_t,3>{1287,2048,16384},"Recalculation reads copied imported PCM and isolates source");
    d.undo();check(d.serialize()==copied,"Copied metadata undo exact");
    auto moved=withPcm(pcm);moved.createSampleSlices(0);moved.transferSample(0,1,true);moved.setSampleSliceRange(1,0,1,2047);
    check(tail(moved,1)==std::array<std::uint32_t,3>{1287,2047,16384},"Recalculation reads moved imported PCM");
    // A single low sample balances the two sides at its position; later
    // candidates see it on only one side. This fixes a non-flat search result.
    pcm[1224]=1000;auto dip=withPcm(pcm);dip.createSampleSlices(0);
    check(tail(dip,0)==std::array<std::uint32_t,3>{1224,2048,16384},"Loop search finds balanced neighbourhood, not simply half the duration");
    std::transform(pcm.begin(),pcm.end(),pcm.begin(),[](auto v){return std::int16_t(-v);});
    auto negative=withPcm(pcm);negative.createSampleSlices(0);
    check(tail(negative,0)==tail(dip,0),"Loop and gain calculations are polarity invariant");
    std::fill(pcm.begin(),pcm.end(),2000);std::fill(pcm.end()-264,pcm.end(),0);
    auto silentTail=withPcm(pcm);silentTail.createSampleSlices(0);
    check(tail(silentTail,0)==std::array<std::uint32_t,3>{1287,2048,0},"A zero tail with nonzero loop peak gives Q16 zero without division error");
    std::fill(pcm.begin(),pcm.end(),500);std::fill(pcm.end()-264,pcm.end(),2000);
    auto louder=withPcm(pcm);louder.createSampleSlices(0);
    check(tail(louder,0)[2]==65536,"Tail gain never exceeds unity when the end is louder");
    // Prefix/suffix outside markers must not influence loop or gain peaks.
    pcm.assign(2248,32767);std::fill(pcm.begin()+100,pcm.begin()+2148,2000);std::fill(pcm.begin()+1884,pcm.begin()+2148,500);
    auto marked=withPcm(pcm);marked.setSampleRange(0,100,2147);marked.createSampleSlices(0);
    check(tail(marked,0)==std::array<std::uint32_t,3>{1287,2048,16384},"Only selected raw PCM contributes; outside loud samples are excluded");
    marked.setSamplePlayLevel(0,12);check(!marked.setSampleSliceRange(0,0,100,2147) && tail(marked,0)[2]==16384,"Play level and unchanged boundaries preserve tail ratio");
    // The loop search interval is bounded even for long regions.
    for(int frames:{1321,16384,16385,200000}) {
        auto large=withPcm(std::vector<std::int16_t>(frames,2000));large.createSampleSlices(0);const auto t=tail(large,0);
        check(t[0]<t[1] && t[1]-t[0]<=8192 && t[2]==65536,"Long regions retain a bounded, nonempty loop interval");
    }
}
void saveTailEdits(const std::filesystem::path& source,const std::filesystem::path& destination) {
    auto doc=esx::Document::load(source);const auto original=doc.serialize();const auto region=doc.sampleSlices(sample(doc,102))[0];
    doc.splitSampleSlice(102,0,region.start+region.length/2);const auto split=doc.serialize();
    doc.setSampleSliceRange(102,1,region.start+region.length/2+1,region.start+region.length-1);
    doc.mergeSampleSlices(102,0);const auto edited=doc.serialize();
    doc.saveCopy(destination,true);auto reopened=esx::Document::load(destination);
    check(reopened.serialize()==edited,"Saved metadata and remapped references reopen byte for byte");
    check(std::equal(original.begin()+esx::audioBase,original.end(),edited.begin()+esx::audioBase),"Saved edits preserve all PCM blocks and audio headers");
    check(doc.undo() && doc.undo() && doc.serialize()==split,"Undo across saved point restores split metadata");
    check(doc.undo() && doc.serialize()==original,"One undo per operation restores untouched source table and references");
    check(doc.redo() && doc.redo() && doc.redo() && doc.serialize()==edited,"Redo reproduces saved metadata exactly");
    check(esx::Document::load(source).serialize()==original,"Source fixture remains unchanged on disk");
}
void realFile(const std::filesystem::path& path) {
    auto doc=esx::Document::load(path);const auto original=doc.serialize();const auto samples=doc.samples();int edited=0,total=0;
    for(const auto& sample:samples) {
        const auto regions=doc.sampleSlices(sample);total+=int(regions.size());
        if(regions.empty()) continue;
        const auto region=regions[0];
        if(region.length<2 || sample.slices>=128) continue;
        auto expected=original;const auto table=std::size_t(0x1b4200+sample.number*2048);
        doc.setSampleSliceRange(sample.number,0,region.start+1,region.start+region.length-1);
        const auto changed=doc.serialize();std::copy_n(changed.begin()+table,16,expected.begin()+table);
        check(changed==expected,"Factory boundary edit must preserve every byte outside the selected record");
        const auto field=[&](std::size_t at){return std::uint32_t(changed[at])<<24|std::uint32_t(changed[at+1])<<16|std::uint32_t(changed[at+2])<<8|changed[at+3];};
        check(field(table)==region.start+1 && field(table+8)==region.length-1 && field(table+4)<=field(table+8) && field(table+12)<=65536,"Factory edited record retains requested endpoints and bounded tail metadata");
        check(doc.undo() && doc.serialize()==original,"Factory boundary undo must restore the file exactly");
        const auto refs=doc.previewSliceRemap(sample.number,0,true);
        doc.splitSampleSlice(sample.number,0,region.start+region.length/2);
        const auto split=doc.serialize();
        check(split.size()==original.size() && std::equal(original.begin()+esx::audioBase,original.end(),split.begin()+esx::audioBase),"Factory split must retain every PCM block and audio header");
        for(const auto& ref:refs) check(doc.patternPartSlice(ref.pattern,ref.row)==ref.after,"Factory split must follow previewed pattern remap");
        auto loaded=esx::Document::parse(split);check(loaded.serialize()==split,"Factory edited table must round-trip exactly");
        doc.mergeSampleSlices(sample.number,0);check(doc.sampleSlices(doc.samples()[index(doc,sample.number)])[0].length==region.length,"Merging split factory regions restores their audible span");
        doc.undo();doc.undo();check(doc.serialize()==original && !doc.isModified(),"Undo structural factory edits must restore every byte and clean state");
        ++edited;
    }
    for(int pattern=0;pattern<256;++pattern) {auto prepared=esx::PatternPlayback::prepare(doc,pattern);check(prepared.cycleFrames>0,"Factory patterns still prepare after slice edit/undo");}
    std::cout<<edited<<" factory sliced samples / "<<total<<" slices checked; source never written\n";
}
void creation() {
    auto doc=esx::Document::parse(fixture());
    doc.setSampleRange(index(doc,0),1,6);const auto before=doc.serialize();
    check(doc.createSampleSlices(0,16),"Create initial slice");
    const auto regions=doc.sampleSlices(sample(doc,0));
    check(regions.size()==1 && regions[0].start==1 && regions[0].length==6 && doc.sampleSliceSteps(sample(doc,0))==16,"Initial slice follows sample markers");
    check(!doc.createSampleSlices(0),"Creation on sliced sample no-op");
    doc.undo();check(doc.serialize()==before,"Undo creation restores entire previously unused table");
    esx::WavAudio audio{44100,1,{}};for(int i=0;i<256;++i) audio.pcm.push_back(i*50);
    const int n=doc.importWav(audio,"NEW");const auto imported=doc.serialize();
    doc.createSampleSlices(n);check(sample(doc,n).slice && sample(doc,n).slices==1,"Imported mono sample can receive slices");
    for(int i=0;i<127;++i) check(doc.splitSampleSlice(n,i,i+1),"Split up to hardware capacity");
    check(sample(doc,n).slices==128 && doc.sampleSlices(sample(doc,n)).size()==128,"Exactly 128 slices supported");
    const auto maximum=doc.serialize();
    reject([&]{doc.splitSampleSlice(n,127,129);},"129th slice rejected");
    check(doc.serialize()==maximum,"Capacity rejection preserves state");
    auto loaded=esx::Document::parse(maximum);check(sample(loaded,n).slices==128 && loaded.wav(sample(loaded,n))==audio.encode(),"Import plus slice edit survives repacking");
    for(int i=0;i<128;++i) check(doc.undo(),"Undo every split and creation");
    check(doc.serialize()==imported && !sample(doc,n).slice,"Undo all slice edits retains original import");
    doc.redo();doc.deleteSamples({n});doc.undo();check(sample(doc,n).slice,"Undo deletion of newly sliced import restores table");
}
}
int main(int argc,char** argv) {try {editing();structure();composition();creation();swapAndReplacement();tailMetadata();if(argc>1) realFile(std::filesystem::u8path(argv[1]));if(argc>2) saveTailEdits(std::filesystem::u8path(argv[1]),std::filesystem::u8path(argv[2]));std::cout<<checks<<" slice checks passed\n";return 0;} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
