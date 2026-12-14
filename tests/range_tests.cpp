#include "esx.hpp"
#include <algorithm>
#include <functional>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
int checks=0;
void check(bool value,const char* why) {++checks;if(!value) throw std::runtime_error(why);}
void reject(const std::function<void()>& f,const char* why) {
    bool failed=false;try {f();} catch(const std::runtime_error&) {failed=true;} check(failed,why);
}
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
void rangeTests() {
    auto raw=fixture();auto d=esx::Document::parse(raw);auto full=d.wav(sample(d,0));
    check(!d.setSampleRange(0,0,7) && !d.canUndo(),"Unchanged markers must be a no-op");
    check(d.setSampleRange(0,1,6) && d.isModified(),"Moving markers must mark document dirty");
    auto expected=raw;be32(expected,0x1b0110,1);be32(expected,0x1b0114,6);
    check(d.serialize()==expected && d.originalBytes()==raw,"Range-only edit must change only marker bytes");
    check(d.wav(sample(d,0))==full && d.audioBytes()==48,"Range edits must preserve full exported PCM and memory use");
    auto preview=esx::WavAudio::parse(d.previewWav(sample(d,0)));
    check(preview.frames()==6 && preview.pcm.front()==-502 && preview.pcm.back()==754,"Preview must include both selected endpoints with ESX 0 dB headroom");
    check(sample(d,0).loop==3,"In-range loop point must be preserved");
    check(d.undo() && d.serialize()==raw && !d.isModified(),"Undo must restore all original bytes");
    check(d.redo() && d.serialize()==expected,"Redo must restore markers");
    d.markSaved();check(!d.isModified(),"Range save point must be clean");
    check(d.undo() && d.isModified(),"Undo past range save point must be dirty");
    check(d.redo() && !d.isModified(),"Redo to range save point must be clean");
    check(d.setSampleRange(0,5,6) && sample(d,0).loop==5,"Active loop before start must be clamped");
    check(d.undo() && sample(d,0).loop==3,"Undo must restore clamped loop exactly");
    check(d.setSampleRange(0,0,2) && sample(d,0).loop==2,"Active loop beyond end must be clamped");
    check(d.setSampleRange(0,0,7) && sample(d,0).loop==7,"Disabled loop must stay disabled when extending end");
    auto before=d.serialize();
    reject([&]{d.setSampleRange(0,7,6);},"Crossed markers accepted");
    reject([&]{d.setSampleRange(0,0,8);},"Out-of-range end accepted");
    reject([&]{d.setSampleRange(999,0,1);},"Missing sample accepted");
    check(d.serialize()==before,"Invalid marker edits must be atomic");
    check(d.setSampleRange(0,2,2),"A single-frame selection must be valid");
    check(esx::WavAudio::parse(d.previewWav(sample(d,0))).frames()==1,"Single-frame preview must contain one frame");
    d=esx::Document::parse(raw);d.setSampleRange(1,2,5);expected=raw;be32(expected,0x1b2918,2);be32(expected,0x1b291c,5);
    check(d.serialize()==expected && !sample(d,256).loop,"Stereo markers must use stereo offsets without a mono loop field");
    preview=esx::WavAudio::parse(d.previewWav(sample(d,256)));
    check(preview.channels==2 && preview.frames()==4 && preview.pcm[0]==-251 && preview.pcm[1]==251 && preview.pcm[6]==502 && preview.pcm[7]==-502,"Stereo preview must preserve channel alignment and ESX 0 dB headroom");
    auto reopened=esx::Document::parse(d.serialize());
    check(sample(reopened,256).start==2 && sample(reopened,256).end==5,"Markers must survive serialization and reopen");
    auto invalid=raw;be32(invalid,0x1b0110,10);auto repair=esx::Document::parse(invalid);
    reject([&]{repair.previewWav(sample(repair,0));},"Malformed input markers must not read outside PCM");
    repair.setSampleRange(0,0,7);check(repair.undo() && repair.serialize()==invalid,"Repair undo must preserve malformed original bytes");
}
void interactionTests() {
    const auto raw=fixture();esx::WavAudio audio{44100,1,{1,2,3,4,5,6,7,8,9,10}};
    auto d=esx::Document::parse(raw);d.setSampleRange(0,1,6);auto marked=d.serialize();
    d.renameSample(0,"MARKED");check(sample(d,0).start==1 && sample(d,0).end==6,"Rename must retain range");
    check(d.undo() && d.serialize()==marked,"Rename undo must retain marker edits");
    d.replaceWav(0,audio);check(sample(d,0).start==0 && sample(d,0).end==9,"Replacement must reset markers to new audio");
    check(d.undo() && d.serialize()==marked,"Replacement undo must restore marker override");
    check(d.redo() && sample(d,0).end==9,"Replacement redo must clear marker override");d.undo();
    d.transferSample(0,1,false);check(sample(d,1).start==1 && sample(d,1).end==6 && sample(d,1).loop==3,"Copy must retain effective range and loop");
    d.setSampleRange(index(d,1),2,4);check(sample(d,0).start==1 && sample(d,1).start==2,"Copied marker edits must not affect source");
    check(d.undo() && sample(d,1).start==1,"Copy range undo must restore snapshot markers");
    check(d.undo() && d.serialize()==marked,"Copy undo must preserve source override");
    d.transferSample(0,1,true);check(sample(d,1).start==1 && sample(d,1).end==6,"Move must retain effective range");
    check(d.undo() && d.serialize()==marked,"Move undo must restore source range override");
    check(d.redo() && sample(d,1).start==1,"Move redo must retain destination markers");d.undo();
    d.deleteSamples({0});check(d.samples().size()==1,"Delete marked sample");
    d.importWav(audio,"NEW",0);check(sample(d,0).start==0 && sample(d,0).end==9,"Reused slot must not inherit deleted markers");
    check(d.undo() && d.undo() && d.serialize()==marked,"Undo import/delete must restore marked sample exactly");
    d=esx::Document::parse(raw);d.importWav(audio,"NEW",1);auto imported=d.serialize();
    d.setSampleRange(index(d,1),2,7);auto importedMarked=d.serialize();
    check(esx::Document::parse(importedMarked).samples()[1].start==2,"Imported audio markers must survive repacking");
    check(d.undo() && d.serialize()==imported,"Imported range undo must preserve imported PCM");
    check(d.redo() && d.serialize()==importedMarked,"Imported range redo must restore exact bytes");
    d.transferSample(1,2,true);check(sample(d,2).start==2 && sample(d,2).end==7,"Moving marked imported audio must preserve range");
    check(d.undo() && d.serialize()==importedMarked,"Move undo must restore imported audio and range");
    d=esx::Document::parse(raw);d.setSampleRange(0,1,6);d.setSampleRange(1,2,5);auto both=d.serialize();
    d.deleteSamples({0,256});check(d.samples().empty(),"Batch delete both marked banks");
    check(d.undo() && d.serialize()==both,"Batch deletion undo must restore both marker overrides");
}
void loopTests() {
    const auto raw=fixture();auto d=esx::Document::parse(raw);
    const auto full=d.wav(sample(d,0)),preview=d.previewWav(sample(d,0));
    check(!d.setSampleLoop(0,3) && !d.canUndo() && !d.isModified(),"Unchanged loop must be a no-op");
    check(d.setSampleLoop(0,5) && d.isModified(),"Loop edit must mark the document dirty");
    auto expected=raw;be32(expected,0x1b0118,5);
    check(d.serialize()==expected && d.originalBytes()==raw,"Loop-only edit must change only the mono loop field");
    check(d.wav(sample(d,0))==full && d.previewWav(sample(d,0))==preview,"Loop edit must not change PCM or one-shot preview");
    check(d.undo() && d.serialize()==raw && !d.isModified(),"Loop undo must restore every original byte");
    check(d.redo() && d.serialize()==expected,"Loop redo must restore exact bytes");
    check(sample(esx::Document::parse(expected),0).loop==5,"Loop must survive serialization and reopen");
    d.markSaved();check(!d.isModified() && d.canUndo(),"Saving loop edits must retain clean history");
    check(d.undo() && d.isModified(),"Loop undo past save point must be dirty");
    check(d.redo() && !d.isModified(),"Loop redo to save point must be clean");
    check(d.setSampleLoop(0,7) && sample(d,0).loop==sample(d,0).end,"Loop at End must disable looping");
    check(d.setSampleLoop(0,0) && sample(d,0).loop==sample(d,0).start,"Loop at Start must be allowed");
    d.setSampleRange(0,1,6);check(sample(d,0).loop==1,"Moving Start past an edited loop must clamp the loop");
    const auto marked=d.serialize();
    reject([&]{d.setSampleLoop(0,0);},"Loop before Start accepted");
    reject([&]{d.setSampleLoop(0,7);},"Loop after End accepted");
    reject([&]{d.setSampleLoop(1,3);},"Stereo loop accepted");
    reject([&]{d.setSampleLoop(999,3);},"Loop on missing sample accepted");
    reject([&]{d.setSampleLoop(0,0xffffffff);},"Overflowed loop accepted");
    check(d.serialize()==marked,"Rejected loop edits must preserve all bytes");
    d=esx::Document::parse(raw);d.setSampleLoop(0,5);const auto looped=d.serialize();
    d.transferSample(0,1,false);check(sample(d,1).loop==5 && sample(d,0).loop==5,"Copy must preserve edited loop");
    d.setSampleLoop(index(d,1),2);check(sample(d,0).loop==5 && sample(d,1).loop==2,"Editing copied loop must not change source");
    check(d.undo() && sample(d,1).loop==5,"Undo copied loop must restore snapshot");
    check(d.undo() && d.serialize()==looped,"Undo copy must preserve source loop edit");
    d.transferSample(0,1,true);check(sample(d,1).loop==5,"Move must preserve edited loop");
    check(d.undo() && d.serialize()==looped,"Undo move must restore source loop override");
    d.deleteSamples({0});check(d.undo() && d.serialize()==looped,"Undo delete must restore loop override");
    esx::WavAudio audio{44100,1,{1,2,3,4,5,6,7,8,9,10}};
    d.replaceWav(0,audio);check(sample(d,0).loop==9,"Replacement must disable previous loop");
    check(d.undo() && d.serialize()==looped,"Undo replacement must restore edited loop");
    d.importWav(audio,"NEW",1);d.setSampleLoop(index(d,1),4);auto imported=d.serialize();
    check(sample(esx::Document::parse(imported),1).loop==4,"Imported sample loop must survive repacking");
    d.transferSample(1,2,true);check(sample(d,2).loop==4,"Move must preserve edited imported loop");
    check(d.undo() && d.serialize()==imported,"Undo imported move must restore edited loop");
    auto invalid=raw;be32(invalid,0x1b0110,8);auto bad=esx::Document::parse(invalid);
    reject([&]{bad.setSampleLoop(0,3);},"Loop edit with invalid Start/End accepted");
    check(bad.serialize()==invalid && !bad.canUndo(),"Invalid range loop rejection must be atomic");
}
void playbackTimelineTests() {
    esx::Sample s; s.channels=1;s.frames=1000;s.rate=1000;s.start=100;s.end=699;s.loop=400;
    auto near=[](double a,double b){return std::abs(a-b)<1e-8;};
    check(s.previewLoopStart()==300,"Loop offset must be relative to preview Start");
    check(near(s.previewElapsed(0),0) && near(s.previewElapsed(-1),0),"Preview begins at Start, never before it");
    check(near(s.previewElapsed(.599),.599),"First pass must include intro and loop before wrapping");
    check(near(s.previewElapsed(.6),.3),"At first End, playback must wrap to Loop rather than Start");
    check(near(s.previewElapsed(.75),.45),"Loop playback position must advance within repeated region");
    check(near(s.previewElapsed(.901),.301),"Second wrap must retain frame timing");
    check(near(s.previewElapsed(300.75),.45),"Repeated loop must stay within range over many cycles");
    s.loop=s.start;
    check(s.previewLoopStart()==0 && near(s.previewElapsed(.6),0),"Loop at Start repeats whole selected range");
    s.loop=s.end;
    check(!s.previewLoopStart() && near(s.previewElapsed(100),.6),"Off loop must stop at End");
    s.loop=50;check(!s.previewLoopStart(),"Malformed loop before Start must not be scheduled");
    s.loop=900;check(!s.previewLoopStart(),"Loop beyond End must not be scheduled");
    s.loop=400;s.channels=2;check(!s.previewLoopStart(),"Stereo has no loop playback");
    s.channels=1;s.start=s.end;s.loop=s.end;
    check(!s.previewLoopStart() && near(s.previewElapsed(1),.001),"One-frame selection must remain one-shot");
    s.start=100;s.end=1001;s.loop=400;
    check(!s.previewLoopStart() && s.previewElapsed(10)==0,"Out-of-range markers must not create a playback loop");
}
void parameterTests() {
    const auto raw=fixture();auto d=esx::Document::parse(raw);
    auto full=d.wav(sample(d,0)),preview=d.previewWav(sample(d,0));
    check(!d.setSampleStretch(0,0) && !d.setSamplePlayLevel(0,0) && !d.canUndo(),"Unchanged parameters must not create history");
    check(d.setSampleStretch(0,1) && sample(d,0).stretch==0 && d.isModified(),"Stretch step 1 must encode as raw zero");
    auto expected=raw;expected[0x1b0100+36]=0;
    check(d.serialize()==expected && d.originalBytes()==raw,"Stretch edit must change only its byte");
    check(d.wav(sample(d,0))==full && d.previewWav(sample(d,0))==preview,"Stretch metadata must preserve PCM and unprocessed preview");
    check(d.undo() && d.serialize()==raw && !d.isModified(),"Stretch undo must restore exact original");
    check(d.redo() && d.serialize()==expected,"Stretch redo must restore exact edited bytes");
    d.markSaved();check(!d.isModified() && d.canUndo(),"Parameter save point must be clean with history retained");
    check(d.undo() && d.isModified() && d.redo() && !d.isModified(),"Parameter undo/redo must track save point");
    d.setSamplePlayLevel(0,12);expected[0x1b0100+34]=1;
    check(d.serialize()==expected && sample(d,0).level==1,"Play level +12 must encode only raw level one");
    check(d.undo() && sample(d,0).level==0 && sample(d,0).stretch==0,"Level undo must retain stretch edit");
    check(d.redo() && d.serialize()==expected,"Level redo must retain stretch edit");
    auto both=d.serialize();check(!d.setSamplePlayLevel(0,12) && !d.setSampleStretch(0,1) && d.serialize()==both,"Repeated parameter values must be no-ops");
    bool encodings=true;
    for(int steps=0;steps<=128;++steps) {
        auto item=esx::Document::parse(raw);item.setSampleStretch(0,steps);
        auto bytes=item.serialize();auto reopened=esx::Document::parse(bytes);
        auto value=steps==0?255:steps-1;
        auto exact=raw;exact[0x1b0100+36]=value;
        encodings&=bytes==exact && sample(reopened,0).stretch==value;
    }
    check(encodings,"All 129 stretch choices must serialize and reopen without altering other bytes");
    d=esx::Document::parse(raw);d.setSampleStretch(1,128);d.setSamplePlayLevel(1,12);
    expected=raw;expected[0x1b2900+40]=127;expected[0x1b2900+38]=1;
    check(d.serialize()==expected && !sample(d,256).loop,"Stereo parameters must use stereo offsets only");
    check(d.wav(sample(d,256))==esx::Document::parse(raw).wav(sample(esx::Document::parse(raw),256)),"Stereo parameter edits must preserve both PCM channels");
    both=d.serialize();
    for(int bad:{-1,129,255}) reject([&]{d.setSampleStretch(0,bad);},"Invalid stretch accepted");
    for(int bad:{-12,1,6,24}) reject([&]{d.setSamplePlayLevel(0,bad);},"Invalid Play level accepted");
    reject([&]{d.setSampleStretch(999,16);},"Stretch on missing sample accepted");
    reject([&]{d.setSamplePlayLevel(999,12);},"Level on missing sample accepted");
    check(d.serialize()==both,"Invalid parameter edits must be atomic");
    auto unusual=raw;unusual[0x1b0100+36]=128;unusual[0x1b0100+34]=7;d=esx::Document::parse(unusual);
    check(d.serialize()==unusual && !d.isModified(),"Unrecognized raw parameter values must be preserved untouched");
    d.setSamplePlayLevel(0,0);expected=unusual;expected[0x1b0100+34]=0;
    check(d.serialize()==expected && sample(d,0).stretch==128,"Changing level must preserve unrecognized stretch");
    check(d.undo() && d.serialize()==unusual,"Undo must restore unrecognized level and stretch");
    d.setSampleStretch(0,16);expected=unusual;expected[0x1b0100+36]=15;
    check(d.serialize()==expected && sample(d,0).level==7,"Changing stretch must preserve unrecognized level");
    check(d.undo() && d.serialize()==unusual,"Undo stretch must restore raw reserved value");
    d=esx::Document::parse(raw);d.setSampleStretch(0,16);d.setSamplePlayLevel(0,12);auto parameters=d.serialize();
    d.setSampleRange(0,1,6);d.setSampleLoop(0,4);d.renameSample(0,"PARAM");
    check(sample(d,0).stretch==15 && sample(d,0).level==1,"Marker and name edits must preserve parameters");
    check(d.undo() && d.undo() && d.undo() && d.serialize()==parameters,"Interleaved marker/name history must return to parameter snapshot");
    d.transferSample(0,1,false);check(sample(d,1).stretch==15 && sample(d,1).level==1,"Copy must retain effective parameters");
    d.setSampleStretch(index(d,1),8);d.setSamplePlayLevel(index(d,1),0);
    check(sample(d,0).stretch==15 && sample(d,0).level==1,"Copied parameter edits must not change source");
    check(d.undo() && d.undo() && sample(d,1).stretch==15 && sample(d,1).level==1,"Undo copied edits must restore snapshot parameters");
    check(d.undo() && d.serialize()==parameters,"Undo copy must preserve source parameter overlays");
    d.transferSample(0,1,true);check(sample(d,1).stretch==15 && sample(d,1).level==1,"Move must retain effective parameters");
    check(d.undo() && d.serialize()==parameters && d.redo() && d.undo() && d.serialize()==parameters,"Move undo/redo must restore parameters exactly");
    d.deleteSamples({0});esx::WavAudio audio{44100,1,{1,2,3,4,5,6,7,8,9,10}};d.importWav(audio,"NEW",0);
    check(sample(d,0).stretch==255 && sample(d,0).level==0,"Reused slot must not inherit deleted parameters");
    check(d.undo() && d.undo() && d.serialize()==parameters,"Undo import/delete must restore prior parameters");
    d=esx::Document::parse(raw);d.setSampleStretch(0,16);d.setSamplePlayLevel(0,12);d.setSampleRange(0,1,6);both=d.serialize();
    d.replaceWav(0,audio);
    check(sample(d,0).stretch==255 && sample(d,0).level==1 && sample(d,0).start==0,"Replacement must reset stretch and markers while retaining edited level");
    check(d.undo() && d.serialize()==both && d.redo() && sample(d,0).level==1,"Replacement undo/redo must retain and restore parameter overlays");
    for(bool copied:{false,true}) {
        d=esx::Document::parse(raw);d.importWav(audio,"NEW",1);
        if(copied) d.transferSample(1,2,true);
        int n=copied?2:1;d.setSampleStretch(index(d,n),64);d.setSamplePlayLevel(index(d,n),12);both=d.serialize();
        auto replacement=audio;replacement.pcm.push_back(11);d.replaceWav(n,replacement);
        check(sample(d,n).stretch==255 && sample(d,n).level==1,"Replacing imported/copied audio must reset stretch but preserve level");
        check(d.undo() && d.serialize()==both,"Undo imported/copied replacement must restore exact parameters");
    }
    d=esx::Document::parse(raw);d.setSampleStretch(0,16);d.setSamplePlayLevel(0,12);d.setSampleStretch(1,128);d.setSamplePlayLevel(1,12);both=d.serialize();
    d.deleteSamples({0,256});check(d.samples().empty() && d.undo() && d.serialize()==both,"Batch deletion undo must restore parameters in both banks");
    d=esx::Document::parse(raw);d.setSampleStretch(0,16);d.setSamplePlayLevel(0,12);d.setSampleStretch(0,0);d.setSamplePlayLevel(0,0);
    check(d.serialize()==raw && !d.isModified(),"Returning to original parameter contents must be clean");
}
void playLevelPreviewTests() {
    esx::WavAudio input{44100,1,{0,1,-1,1000,-1000,8000,-8000,10000,-10000,32767,-32768}};
    const auto pcm=input.pcm;const auto raw=input.encode();
    auto quieter=esx::WavAudio::parse(input.encodePreview(0));
    const std::vector<std::int16_t> attenuated={0,0,0,251,-251,2010,-2010,2512,-2512,8231,-8231};
    check(quieter.pcm==attenuated,"0 dB preview must reserve ESX headroom with symmetric rounding");
    auto louder=esx::WavAudio::parse(input.encodePreview(1));
    check(louder.pcm==pcm && input.encodePreview(1)==raw,"+12 dB must restore exact WAV level without clipping or wraparound");
    check(louder.rate==input.rate && louder.channels==input.channels && louder.frames()==input.frames(),"Gain must preserve rate, channels and duration");
    check(input.pcm==pcm && input.encode()==raw,"Preview gain must never mutate input PCM");
    check(input.encodePreview(7)==input.encodePreview(0),"Unrecognized raw Play level must use safe ESX 0 dB headroom");
    check(input.encodePreview(0)==quieter.encode(),"Returning from +12 to 0 dB must restore exact headroom preview");
    esx::WavAudio stereo{48000,2,{-1000,2000,3000,-4000,10000,-10000,0,0}};
    auto stereoPreview=esx::WavAudio::parse(stereo.encodePreview(1));
    check(stereoPreview.pcm==stereo.pcm,"Stereo +12 dB must preserve both interleaved channels without clipping");
    const auto bytes=fixture();auto d=esx::Document::parse(bytes);
    d.setSampleRange(0,1,6);d.setSampleLoop(0,4);
    const auto quiet=d.previewWav(sample(d,0)),full=d.wav(sample(d,0));const auto memory=d.audioBytes();
    d.setSamplePlayLevel(0,12);const auto edited=d.serialize();d.markSaved();
    auto preview=esx::WavAudio::parse(d.previewWav(sample(d,0)));
    check(preview.pcm==std::vector<std::int16_t>{-2000,-1000,0,1000,2000,3000},"Document preview must crop inclusive markers then restore full WAV level at +12 dB");
    check(sample(d,0).previewLoopStart()==3 && preview.pcm[3]==1000 && preview.frames()==6,"Gain must preserve intro/loop offsets and both loop endpoints");
    check(d.wav(sample(d,0))==full && d.audioBytes()==memory,"WAV export and ESX memory use must remain unprocessed");
    check(d.serialize()==edited && !d.isModified() && d.originalBytes()==bytes,"Audition must not alter ESX bytes, saved state or source snapshot");
    check(d.previewWav(sample(d,0))==preview.encode(),"Repeated audition must match the first boosted preview without accumulating gain");
    check(d.undo() && sample(d,0).level==0 && d.previewWav(sample(d,0))==quiet,"One undo must restore 0 dB, without audition history entries");
    check(d.redo() && d.previewWav(sample(d,0))==preview.encode(),"Redo must restore boosted preview");
    d.setSamplePlayLevel(0,0);check(d.previewWav(sample(d,0))==quiet,"Changing Play level back to 0 must restore exact quiet preview");
    d.setSamplePlayLevel(0,12);auto fullSample=sample(d,0);fullSample.start=0;fullSample.end=fullSample.frames-1;
    auto replacement=esx::WavAudio::parse(full);
    check(d.previewWav(fullSample)==replacement.encodePreview(fullSample.level),"Replacement comparison must use identical Play level processing for current and new audio");
    d=esx::Document::parse(bytes);d.setSamplePlayLevel(1,12);d.setSampleRange(1,2,5);
    preview=esx::WavAudio::parse(d.previewWav(sample(d,256)));
    check(preview.channels==2 && preview.pcm==std::vector<std::int16_t>{-1000,1000,0,0,1000,-1000,2000,-2000},"Stereo document audition must honor range and Play level together");
    auto unknown=bytes;unknown[0x1b0100+34]=7;auto legacy=esx::Document::parse(unknown);
    check(legacy.previewWav(sample(legacy,0))==esx::Document::parse(bytes).previewWav(sample(esx::Document::parse(bytes),0)) && legacy.serialize()==unknown,"Unknown legacy level must remain untouched with default ESX headroom preview");
}
}
int main() {try {rangeTests();interactionTests();loopTests();playbackTimelineTests();parameterTests();playLevelPreviewTests();std::cout<<checks<<" marker/parameter checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
