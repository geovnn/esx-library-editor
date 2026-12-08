#include "esx.hpp"
#include <algorithm>
#include <iostream>
#include <functional>
#include <stdexcept>

namespace {
int checks=0;
void check(bool value,const char* why) { ++checks; if(!value) throw std::runtime_error(why); }
void reject(const std::function<void()>& f,const char* why) {
    bool failed=false; try {f();} catch(const std::runtime_error&) {failed=true;} check(failed,why);
}
void be32(std::vector<std::uint8_t>& b,std::size_t p,std::uint32_t value) {
    for(int i=3;i>=0;--i){b.at(p+i)=value&255;value>>=8;}
}
void be16(std::vector<std::uint8_t>& b,std::size_t p,std::uint16_t value) { b.at(p)=value>>8;b.at(p+1)=value&255; }
std::uint32_t u32(const std::vector<std::uint8_t>& b,std::size_t p) {
    return (std::uint32_t(b.at(p))<<24)|(std::uint32_t(b.at(p+1))<<16)|(std::uint32_t(b.at(p+2))<<8)|b.at(p+3);
}
void le16(std::vector<std::uint8_t>& b,std::size_t p,std::uint16_t v){b.at(p)=v&255;b.at(p+1)=v>>8;}
void le32(std::vector<std::uint8_t>& b,std::size_t p,std::uint32_t v){le16(b,p,v&65535);le16(b,p+2,v>>16);}
void tag(std::vector<std::uint8_t>& b,std::size_t p,const char* s){std::copy_n(s,4,b.begin()+p);}
std::vector<std::uint8_t> makeWav(const esx::WavAudio& audio) {
    auto length=audio.pcm.size()*2;
    std::vector<std::uint8_t> b(44+length,0);
    tag(b,0,"RIFF");le32(b,4,36+length);tag(b,8,"WAVE");tag(b,12,"fmt ");le32(b,16,16);
    le16(b,20,1);le16(b,22,audio.channels);le32(b,24,audio.rate);le32(b,28,audio.rate*audio.channels*2);
    le16(b,32,audio.channels*2);le16(b,34,16);tag(b,36,"data");le32(b,40,length);
    for(std::size_t i=0;i<audio.pcm.size();++i)le16(b,44+i*2,static_cast<std::uint16_t>(audio.pcm[i]));
    return b;
}
std::vector<std::uint8_t> makeEsx(const std::vector<std::pair<int,esx::WavAudio>>& entries) {
    std::vector<std::uint8_t> b(esx::audioBase,0);
    const std::uint8_t magic[]={'K','O','R','G',0,0,0,0x71,'E','S','X',0};
    std::copy(magic,magic+12,b.begin());std::copy(magic,magic+8,b.begin()+0x1b0000);
    std::fill(b.begin()+0x1b0100,b.begin()+0x1b3f00,255);
    for(int p=0;p<256;++p)for(int k=0;k<14;++k)be16(b,0x200+p*4280+(k<9?24+k*34:k<11?330+(k-9)*274:878+(k-11)*32),65535);
    int mono=0,stereo=0;
    for(const auto& item:entries){
        int n=item.first;const auto& a=item.second;bool st=a.channels==2;
        std::size_t h=st?0x1b2900+(n-256)*44:0x1b0100+n*40;
        std::fill(b.begin()+h,b.begin()+h+(st?44:40),0);
        std::copy_n("Original",8,b.begin()+h);
        be32(b,h+(st?28:20),a.frames()-1);if(!st)be32(b,h+24,a.frames()-1);
        be32(b,h+(st?32:28),a.rate);b[h+(st?40:36)]=255;
        for(int ch=0;ch<a.channels;++ch){
            auto start=b.size()-esx::audioBase;auto end=start+16+a.frames()*2;
            b.resize(esx::audioBase+end+(a.frames()%2?2:4),0);
            auto p=esx::audioBase+start;be32(b,p,0x80007fff);be32(b,p+4,start);be32(b,p+8,end);
            b[p+12]=n%256;b[p+13]=st?ch+1:0;be16(b,p+14,65535);
            for(std::size_t i=0;i<a.frames();++i)be16(b,p+16+i*2,static_cast<std::uint16_t>(a.pcm[i*a.channels+ch]));
            be32(b,h+8+ch*8,start);be32(b,h+12+ch*8,end);
        }
        if(st)++stereo;else++mono;
    }
    auto end=b.size()-esx::audioBase;b.resize(b.size()+16,0);
    be32(b,b.size()-16,0x80007fff);be32(b,b.size()-12,end);be32(b,b.size()-8,0x017ffffe);be32(b,b.size()-4,0x00ffffff);
    be32(b,0x1b0020,mono);be32(b,0x1b0024,stereo);be32(b,0x1b0028,end);
    b[0xe0]=0xa7;b[0x1b0100+35]=0x5a;b[0x1b4200+37]=0x66;
    be16(b,0x200+24,1); // Slot 001 is assigned even though it is initially empty.
    return b;
}
const esx::Sample& sample(const esx::Document& doc,int number) {
    for(const auto& s:doc.samples())if(s.number==number)return s;
    throw std::runtime_error("Missing test sample");
}
void wavTests(){
    esx::WavAudio input{32000,2,{-32768,32767,-1,0,0,-1,32767,-32768}};
    auto bytes=makeWav(input);auto decoded=esx::WavAudio::parse(bytes);
    check(decoded.pcm==input.pcm && decoded.rate==32000 && decoded.channels==2,"WAV signed little-endian stereo decoding");
    for(auto rate:{8000u,44100u,96000u}){input.rate=rate;check(esx::WavAudio::parse(makeWav(input)).rate==rate,"Supported WAV rate changed");}
    auto bad=bytes;bad.resize(8);reject([&]{esx::WavAudio::parse(bad);},"Short WAV accepted");
    bad=bytes;bad[0]='X';reject([&]{esx::WavAudio::parse(bad);},"Non-RIFF input accepted");
    bad=bytes;le32(bad,4,0xffffffff);reject([&]{esx::WavAudio::parse(bad);},"Overflowed RIFF length accepted");
    bad=bytes;le16(bad,20,3);reject([&]{esx::WavAudio::parse(bad);},"Float WAV accepted");
    bad=bytes;le16(bad,34,24);reject([&]{esx::WavAudio::parse(bad);},"24-bit WAV accepted");
    bad=bytes;le16(bad,22,3);reject([&]{esx::WavAudio::parse(bad);},"Multichannel WAV accepted");
    bad=bytes;le32(bad,24,0);reject([&]{esx::WavAudio::parse(bad);},"Zero sample rate accepted");
    bad=bytes;le32(bad,28,2);reject([&]{esx::WavAudio::parse(bad);},"Invalid byte rate accepted");
    bad=bytes;le16(bad,32,1);reject([&]{esx::WavAudio::parse(bad);},"Invalid frame alignment accepted");
    bad=bytes;le32(bad,40,0xffffffff);reject([&]{esx::WavAudio::parse(bad);},"Truncated data accepted");
    bad=bytes;tag(bad,36,"JUNK");reject([&]{esx::WavAudio::parse(bad);},"WAV without data accepted");
    bad=bytes;tag(bad,12,"JUNK");reject([&]{esx::WavAudio::parse(bad);},"WAV without fmt accepted");
    auto extra=bytes;extra.insert(extra.begin()+12,10,0);tag(extra,12,"JUNK");le32(extra,16,1);extra[20]=37;le32(extra,4,extra.size()-8);
    check(esx::WavAudio::parse(extra).pcm==decoded.pcm,"Padded odd-length metadata chunk must be skipped");
    auto duplicate=bytes;duplicate.insert(duplicate.end(),bytes.begin()+12,bytes.begin()+36);le32(duplicate,4,duplicate.size()-8);
    reject([&]{esx::WavAudio::parse(duplicate);},"Duplicate fmt accepted");
    auto empty=makeWav(esx::WavAudio{44100,1,{}});reject([&]{esx::WavAudio::parse(empty);},"Empty audio accepted");
    for(auto rate:{7999u,96001u}){input.rate=rate;reject([&]{esx::WavAudio::parse(makeWav(input));},"Unsupported WAV rate accepted");}
}
void importTests(){
    esx::WavAudio mono{44100,1,{-32768,-1,0,1,32767,1234}},stereo{48000,2,{-30000,30000,-1,1,0,0,1234,-2345,32767,-32768}};
    auto raw=makeEsx({{0,{32000,1,{-32768,-1,0,32767}}},{256,{44100,2,{-20,20,-1,1,0,0,30000,-30000}}}});
    auto original=esx::Document::parse(raw);auto d=original;
    check(d.assignmentCount(1)==1 && d.assignmentCount(2)==0,"Empty slot assignment inspection");
    check(d.freeSlots(1).front()==1 && d.freeSlots(2).front()==257,"Available mono/stereo banks");
    auto automatic=original;
    check(automatic.importWav(mono,"Auto")==2,"Automatic import should prefer an unassigned empty slot");
    auto monoBefore=d.wav(sample(d,0)),stereoBefore=d.wav(sample(d,256));
    d.renameSample(0,"OldKick");
    check(d.importWav(mono,"NEW-MONO",1)==1,"Explicit mono import slot");
    check(sample(d,1).frames==6 && sample(d,1).patterns==std::vector<int>{0},"Imported metadata and existing assignments");
    check(d.wav(sample(d,1))==makeWav(mono),"Imported mono playback/export must retain exact PCM");
    d.renameSample(1,"Kick2");
    check(d.importWav(stereo,"NEW-ST",257)==257,"Explicit stereo import slot");
    d.renameSample(2,"OldPad");
    check(d.audioBytes()==original.audioBytes()+mono.pcm.size()*2+stereo.pcm.size()*2,"Stereo memory accounting");
    check(d.originalBytes()==raw && d.isModified(),"Imports must preserve the original snapshot");
    auto saved=d.serialize();auto reread=esx::Document::parse(saved);
    check(reread.samples().size()==4 && reread.warnings().empty(),"Imported ESX must reopen without warnings");
    check(reread.wav(sample(reread,0))==monoBefore && reread.wav(sample(reread,256))==stereoBefore,"Repacking must preserve every original PCM value and stereo channel");
    check(reread.wav(sample(reread,1))==makeWav(mono) && reread.wav(sample(reread,257))==makeWav(stereo),"Imported channels must survive serialized planar conversion");
    check(saved[0xe0]==0xa7 && saved[0x1b0100+35]==0x5a && saved[0x1b4200+37]==0x66,"Reserved sections and original slice bytes must survive");
    check(std::equal(raw.begin()+0x200,raw.begin()+0x1b0000,saved.begin()+0x200),"Pattern, song and unknown bytes must remain unchanged");
    check(saved[0x1b2900+44+36]==1 && saved[0x1b2900+44+37]==47,"48000 Hz tuning must be encoded as +1.47 semitones");
    check(u32(saved,0x1b0020)==2 && u32(saved,0x1b0024)==2 && u32(saved,0x1b0028)+esx::audioBase+16==saved.size(),"ESX counts and end marker offset");
    d.markSaved();check(!d.isModified(),"Imported save point");
    for(int i=0;i<5;++i)check(d.undo(),"Undo must cover mixed renames/imports");
    check(d.serialize()==raw && d.samples().size()==2 && d.isModified(),"Undo all must restore exact source bytes even across inserted indices");
    for(int i=0;i<5;++i)check(d.redo(),"Redo must cover mixed renames/imports");
    check(d.serialize()==saved && !d.isModified(),"Redo to saved imports must be clean");
    auto before=d.serialize();auto count=d.samples().size();
    reject([&]{d.importWav(mono,"Bad",0);},"Occupied target slot accepted");
    reject([&]{d.importWav(mono,"Bad",258);},"Wrong mono/stereo bank accepted");
    reject([&]{d.importWav(mono,"Long-Name",2);},"Invalid import name accepted");
    reject([&]{d.importWav({44100,2,{1,2,3}},"Bad",258);},"Incomplete stereo frames accepted");
    check(d.serialize()==before && d.samples().size()==count && !d.isModified(),"Failed imports must not change bytes, samples or the save point");
    auto branch=original;branch.importWav(mono,"Same",1);branch.markSaved();branch.undo();branch.importWav(mono,"Same",1);
    check(!branch.isModified() && !branch.canRedo(),"Reimporting identical saved contents after branching must be clean");
    auto invalid=raw;be32(invalid,0x1b0028,0);auto unsupported=esx::Document::parse(invalid);
    reject([&]{unsupported.importWav(mono,"New",1);},"Unknown audio layout accepted for repacking");
    check(unsupported.serialize()==invalid && !unsupported.canUndo(),"Rejected layout must leave the document untouched");
    std::vector<std::pair<int,esx::WavAudio>> full;
    for(int i=0;i<256;++i)full.push_back({i,{44100,1,{0}}});
    auto noSlots=esx::Document::parse(makeEsx(full));
    reject([&]{noSlots.importWav(mono,"New");},"Full mono bank accepted another mono sample");
    esx::WavAudio large{44100,1,std::vector<std::int16_t>((esx::maxAudioBytes-20)/2,0)};
    auto fullMemory=esx::Document::parse(makeEsx({{0,large}}));
    reject([&]{fullMemory.importWav(mono,"Full",1);},"PCM memory overflow accepted");
    reject([&]{fullMemory.importWav({44100,1,{1}},"Header",1);},"Chunk overhead beyond ESX file capacity accepted");
    check(!fullMemory.isModified() && !fullMemory.canUndo(),"Capacity failures must be atomic");
}
}
int main(){try{wavTests();importTests();std::cout<<checks<<" import checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
