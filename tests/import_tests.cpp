#include "esx.hpp"
#include <algorithm>
#include <iostream>
#include <functional>
#include <stdexcept>

namespace {
int checks=0; const char* lastCheck="";
void check(bool value,const char* why) { ++checks; lastCheck=why; if(!value) throw std::runtime_error(why); }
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

void replacementTests() {
    esx::WavAudio mono{44100,1,{-32768,-1,0,32767}},stereo{44100,2,{-20,20,-1,1,0,0,30000,-30000}};
    esx::WavAudio nextMono{22050,1,{-7000,0,7000}},nextStereo{32000,2,{-30000,20000,-2,3,111,-222,1234,-2345,32000,-32000}};
    check(nextStereo.encode()==makeWav(nextStereo),"Preview WAV must encode exact signed interleaved stereo PCM");
    auto raw=makeEsx({{0,mono},{256,stereo}});
    be16(raw,0x200+24,0);be16(raw,0x200+330,256);be16(raw,0x200+4280+24,0);
    be32(raw,0x1b0100+16,1);be32(raw,0x1b0100+24,2);
    raw[0x1b0100+34]=1;raw[0x1b0100+36]=15;raw[0x1b0100+37]=1;
    auto d=esx::Document::parse(raw);auto original=d;
    check(!d.replaceWav(0,mono) && d.serialize()==raw && !d.canUndo(),"Identical original audio must be a no-op, preserving trims and padding");
    auto oldName=sample(d,0).name;auto oldStereo=d.wav(sample(d,256));
    check(d.replacementAudioBytes(0,nextMono)==d.audioBytes()-2,"Replacement must reclaim the old sample's memory");
    check(d.replaceWav(0,nextMono),"Existing mono slot must be replaceable");
    check(d.samples().size()==2 && sample(d,0).name==oldName && sample(d,0).slot()=="000","Replacement must preserve count, name and slot");
    const auto& m=sample(d,0);
    check(m.frames==3 && m.rate==22050 && m.start==0 && m.end==2 && m.loop==2 && m.stretch==255 && !m.slice && m.level==1,"Replacement must reset dependent markers and preserve level");
    check(m.patterns==std::vector<int>({0,1}) && d.assignmentCount(0)==2,"Replacement must keep existing pattern references");
    check(d.wav(m)==makeWav(nextMono) && d.wav(sample(d,256))==oldStereo,"Replacement must affect only the selected PCM");
    auto first=d.serialize();auto reopened=esx::Document::parse(first);
    check(reopened.samples().size()==2 && reopened.warnings().empty(),"Replaced file must reopen without warnings or duplicate slots");
    check(reopened.wav(sample(reopened,0))==makeWav(nextMono),"Odd-length mono PCM must survive repacking");
    check(std::equal(raw.begin(),raw.begin()+0x1b0000,first.begin()),"All pattern, song and global bytes must remain identical");
    check(std::equal(raw.begin()+0x1b0100,raw.begin()+0x1b0108,first.begin()+0x1b0100),"Original name padding must remain exact");
    check(first[0x1b0100+34]==1 && first[0x1b0100+35]==0x5a,"Play level and reserved header byte must survive replacement");
    check(std::all_of(first.begin()+0x1b4200,first.begin()+0x1b4200+2048,[](auto b){return b==0;}),"Previous slice markers must be cleared");
    check(first[0x1b0100+32]==0x8c && first[0x1b0100+33]==0,"22050 Hz pitch encoding must be -12 semitones");
    d.markSaved();check(!d.isModified(),"Replacement save point");
    check(d.undo() && d.serialize()==raw && d.isModified(),"Undo must restore exact original PCM, trims, level and slice bytes");
    check(d.redo() && d.serialize()==first && !d.isModified(),"Redo to saved replacement must be clean");
    check(!d.replaceWav(0,nextMono) && d.serialize()==first && !d.isModified(),"Identical replacement must be a no-op");
    check(d.replaceWav(256,nextStereo),"Existing stereo slot must be replaceable");
    auto both=d.serialize();auto reread=esx::Document::parse(both);
    check(reread.samples().size()==2 && sample(reread,256).slot()=="000S" && sample(reread,256).patterns==std::vector<int>{0},"Stereo slot and references must remain stable");
    check(reread.wav(sample(reread,256))==makeWav(nextStereo) && reread.wav(sample(reread,0))==makeWav(nextMono),"Stereo channel order and the prior mono replacement must survive");
    check(both[0x1b2900+36]==0x85 && both[0x1b2900+37]==0x37,"32000 Hz pitch encoding must be -5.55 semitones");
    check(u32(both,0x1b0020)==1 && u32(both,0x1b0024)==1 && u32(both,0x1b0028)+esx::audioBase+16==both.size(),"Replacement must preserve counts and update EOF");
    d.undo();check(d.serialize()==first,"Undo stereo replacement must keep mono replacement");
    auto before=d.serialize();
    for(int n:{-1,1,257,384}) reject([&]{d.replaceWav(n,nextMono);},"Missing/out-of-range replacement slot accepted");
    reject([&]{d.replaceWav(0,nextStereo);},"Stereo-to-mono replacement accepted");
    reject([&]{d.replaceWav(256,nextMono);},"Mono-to-stereo replacement accepted");
    reject([&]{d.replaceWav(0,{44100,1,{}});},"Empty replacement accepted");
    reject([&]{d.replaceWav(256,{44100,2,{1,2,3}});},"Incomplete replacement frame accepted");
    check(d.serialize()==before && d.canRedo() && !d.isModified(),"Rejected replacements must retain redo and the saved state");
    check(!d.replaceWav(0,nextMono) && d.canRedo(),"No-op replacement must retain redo");
    d.replaceWav(0,{48000,1,{1,2,3,4,5,6}});
    check(!d.canRedo() && d.isModified(),"New replacement must discard redo and dirty the document");
    d.undo();d.undo();check(d.serialize()==raw,"Undo a branch must recover exact original bytes");
    d.replaceWav(0,nextMono);check(!d.isModified(),"Returning to identical saved replacement after branching must be clean");
    auto imported=original;imported.importWav(mono,"NEW",1);auto importedBytes=imported.serialize();
    imported.renameSample(1,"KEEP");auto named=imported.serialize();
    imported.replaceWav(1,nextMono);
    check(imported.samples().size()==3 && sample(imported,1).name=="KEEP","Replacing an imported slot must not insert another sample");
    imported.replaceWav(1,{48000,1,{9,8,7,6,5}});
    imported.undo();check(imported.wav(sample(imported,1))==makeWav(nextMono),"Undo replacement-of-replacement must restore prior override");
    imported.undo();check(imported.serialize()==named,"Undo imported replacement must restore its renamed audio");
    imported.undo();check(imported.serialize()==importedBytes,"Rename and replacement history must compose");
    imported.undo();check(imported.serialize()==raw && imported.samples().size()==2 && !imported.isModified(),"Undo import plus replacements must remove only the imported slot");
    for(int i=0;i<4;++i) imported.redo();
    check(imported.samples().size()==3 && imported.wav(sample(imported,1))==makeWav(esx::WavAudio{48000,1,{9,8,7,6,5}}),"Redo all mixed audio edits must retain one sample per slot");
    auto rename=original;rename.renameSample(0,"NEWNAME");auto renamed=rename.serialize();rename.replaceWav(0,nextMono);rename.undo();
    check(rename.serialize()==renamed,"Replacement undo must preserve a preceding rename");
    auto bad=raw;bad[esx::audioBase]=0;auto unsupported=esx::Document::parse(bad);
    reject([&]{unsupported.replaceWav(0,nextMono);},"Corrupt original chunk accepted when its PCM is replaced");
    check(unsupported.serialize()==bad && !unsupported.canUndo() && !unsupported.isModified(),"Unsupported layouts must fail atomically");
    std::vector<std::pair<int,esx::WavAudio>> entries;
    for(int n=0;n<256;++n) entries.push_back({n,{44100,1,{0}}});
    auto full=esx::Document::parse(makeEsx(entries));
    check(full.freeSlots(1).empty() && full.replaceWav(37,nextMono) && full.samples().size()==256,"Replacement must work with a full slot bank");
    esx::WavAudio large{44100,1,std::vector<std::int16_t>((esx::maxAudioBytes-20)/2,0)};
    auto capacity=esx::Document::parse(makeEsx({{0,large}}));
    check(capacity.replaceWav(0,nextMono) && capacity.audioBytes()==6,"Replacement must free capacity before charging new audio");
    esx::WavAudio tooLarge{44100,1,std::vector<std::int16_t>(esx::maxAudioBytes/2,1)};
    auto capacityBefore=capacity.serialize();reject([&]{capacity.replaceWav(0,tooLarge);},"Replacement chunk overhead beyond capacity accepted");
    check(capacity.serialize()==capacityBefore && capacity.canUndo(),"Capacity rejection must preserve replacement history");
}

void deletionTests(){
    const esx::WavAudio mono{32000,1,{-32768,17,32767}},stereo{48000,2,{-30000,30000,-1,1,0,0,2345,-3456,32767,-32768}};
    auto raw=makeEsx({{0,mono},{1,mono},{7,mono},{256,stereo}});
    be16(raw,0x200+58,256);be16(raw,0x200+92,1); // Repeated part references in one pattern.
    raw[0x1b0100+34]=1;raw[0x1b0100+37]=1; // +12 dB and a slice marker.
    auto parsed=esx::Document::parse(raw);
    for(const auto& s:parsed.samples())for(int ch=0;ch<s.channels;++ch)
        raw[s.pcmOffset[ch]+s.frames*2]=0xa0+s.number%16+ch; // Preserve nonzero padding.
    auto original=esx::Document::parse(raw),d=original;
    auto preview=d.previewDeletion({256,1,1});
    check(preview.numbers==std::vector<int>({1,256}),"Deletion preview must deduplicate stable hardware slots");
    check(preview.patterns==std::vector<int>{0},"Deletion preview must count each affected pattern once");
    check(preview.audioBytes==26 && preview.storageBytes==80,"Deletion memory includes both stereo planes and exact chunk padding");
    check(d.serialize()==raw && !d.isModified() && !d.canUndo(),"Preview must be read-only");
    check(!d.deleteSamples({}) && d.previewDeletion({}).numbers.empty(),"Empty deletion must be a no-op");
    reject([&]{d.previewDeletion({0,999});},"Invalid slot accepted by preview");
    reject([&]{d.deleteSamples({0,999},true);},"Partially valid batch accepted");
    reject([&]{d.deleteSamples({0,1});},"Assigned sample deleted without explicit consent");
    check(d.serialize()==raw && !d.isModified() && !d.canUndo(),"Rejected batches must leave every sample and history intact");
    check(d.deleteSamples({0}),"Unassigned original sample deletion failed");
    auto one=d.serialize();auto r=esx::Document::parse(one);
    check(r.samples().size()==3 && d.audioBytes()==original.audioBytes()-6,"Single deletion memory and count");
    check(r.samples()[0].number==1 && r.samples()[1].number==7 && r.samples()[2].number==256,"Survivors must never be renumbered");
    check(r.wav(sample(r,1))==original.wav(sample(original,1)) && r.wav(sample(r,256))==original.wav(sample(original,256)),"Deleting mono must preserve other mono and stereo audio");
    check(u32(one,0x1b0100+8)==0xffffffff && u32(one,0x1b0100+12)==0 && one[0x1b0100+36]==128,"Deleted mono header must use the factory empty convention");
    check(std::all_of(one.begin()+0x1b4200,one.begin()+0x1b4200+2048,[](auto x){return x==0;}),"Deleted mono slice table must be cleared");
    check(raw.size()-one.size()==24,"Deleted mono chunk and padding must be reclaimed");
    check(d.undo() && d.serialize()==raw && !d.isModified() && !d.canUndo(),"One undo must restore original metadata, slice, padding and clean state exactly");
    check(d.redo() && d.serialize()==one,"Single deletion redo");
    d.markSaved();check(!d.isModified(),"Deleted save point");
    check(d.undo() && d.isModified(),"Undo past deletion save point must be modified");
    check(!d.deleteSamples({}) && d.canRedo(),"Empty deletion must preserve redo");
    reject([&]{d.deleteSamples({1});},"Unconfirmed deletion after undo accepted");
    check(d.canRedo() && d.serialize()==raw,"Refused deletion must preserve redo and bytes");
    check(d.deleteSamples({0,0}) && !d.isModified() && !d.canRedo(),"A new deletion branch identical to the saved contents must be clean");
    d=original;
    check(d.deleteSamples({256,1,1},true),"Confirmed mixed-bank batch failed");
    auto batch=d.serialize();r=esx::Document::parse(batch);
    check(r.samples().size()==2 && r.samples()[0].number==0 && r.samples()[1].number==7,"Mixed deletion must remove only requested slots");
    check(u32(batch,0x1b0020)==2 && u32(batch,0x1b0024)==0 && batch.size()+80==raw.size(),"Mixed deletion counters and exact file shrink");
    check(u32(batch,0x1b2900+8)==0xffffffff && u32(batch,0x1b2900+16)==0xffffffff,"Both deleted stereo starts must be absent");
    check(std::equal(raw.begin()+0x200,raw.begin()+0x1b0000,batch.begin()+0x200),"Pattern, song and global bytes must not change, even for assigned deletions");
    check(d.patterns()[0].assignments==original.patterns()[0].assignments && d.assignmentCount(1)==1 && d.assignmentCount(256)==1,"References to empty slots must remain visible and deduplicated");
    check(d.undo() && d.serialize()==raw && !d.canUndo(),"An entire mixed batch must undo in one operation");
    check(d.redo() && d.serialize()==batch && !d.canRedo(),"An entire mixed batch must redo in one operation");
    auto free=d.freeSlots(2);check(free.front()==256,"A deleted stereo slot must become available");
    d=original;d.deleteSamples({0,1,7,256},true);
    auto empty=d.serialize();r=esx::Document::parse(empty);
    check(empty.size()==esx::audioBase+16 && r.samples().empty() && r.audioBytes()==0 && r.warnings().empty(),"Deleting all samples must create a valid empty library");
    check(r.freeSlots(1).size()==256 && r.freeSlots(2).size()==128,"Empty library bank capacity");
    check(u32(empty,empty.size()-16)==0x80007fff && u32(empty,empty.size()-12)==0 && u32(empty,empty.size()-8)==0x017ffffe && u32(empty,empty.size()-4)==0x00ffffff,"Empty library EOF marker");
    check(r.serialize()==empty,"Empty library roundtrip must be identical");
    d.importWav(mono,"NEW",0);auto imported=d.serialize();
    check(sample(d,0).level==0 && !sample(d,0).slice,"Import into a deleted original slot must reset original level and slice");
    check(imported[0x1b0100+35]==0,"Reused deleted slots must not inherit original reserved metadata");
    d.replaceWav(0,{22050,1,{1,2,3,4}});d.undo();
    check(d.serialize()==imported,"Replacement undo in a reused original slot must retain fresh-import identity");
    d.deleteSamples({0});check(d.serialize()==empty,"Deleting a reused original slot must not resurrect its original PCM");
    d.undo();check(d.serialize()==imported,"Undo deletion restores the imported override in a reused slot");
    d.undo();check(d.serialize()==empty,"Undo import after deleting originals must retain tombstones");
    d.undo();check(d.serialize()==raw && !d.isModified(),"Undo all-sample deletion must restore original contents exactly");
    d=original;d.importWav(stereo,"NEW-ST",257);auto newSample=d.serialize();d.markSaved();
    d.deleteSamples({257});check(d.serialize()==raw && d.isModified(),"Deleting an imported-only sample must restore the untouched source bytes");
    check(d.undo() && d.serialize()==newSample && !d.isModified(),"Undo imported-only deletion restores its save point");
    check(d.undo() && d.serialize()==raw,"Undo the import after undoing its deletion");
    d=original;
    std::vector<std::vector<std::uint8_t>> snapshots{raw};
    d.renameSample(0,"RENAMED");snapshots.push_back(d.serialize());
    d.replaceWav(0,{22050,1,{1,2,3,4,5}});snapshots.push_back(d.serialize());
    d.deleteSamples({0,256},true);snapshots.push_back(d.serialize());d.markSaved();
    d.importWav(stereo,"REUSED",256);snapshots.push_back(d.serialize());
    d.renameSample(d.samples().size()-1,"PAD");snapshots.push_back(d.serialize());
    d.deleteSamples({1,256},true);snapshots.push_back(d.serialize());
    for(std::size_t n=snapshots.size()-1;n>0;--n) {
        check(d.undo() && d.serialize()==snapshots[n-1],"Undo across mixed rename/replace/delete/reimport edits must restore each exact state");
        check(d.isModified()==(n-1!=3),"Mixed-history deletion save point tracking");
    }
    for(std::size_t n=1;n<snapshots.size();++n)check(d.redo() && d.serialize()==snapshots[n],"Mixed-history redo byte preservation");
    auto bad=raw;bad[esx::audioBase]=0;auto unsupported=esx::Document::parse(bad);
    reject([&]{unsupported.deleteSamples({0,1,7,256},true);},"Deleting all audio must not bypass validation of corrupt original chunks");
    check(unsupported.serialize()==bad && !unsupported.isModified() && !unsupported.canUndo(),"Unsupported-layout deletion must fail atomically");
    auto noncontiguous=raw;be32(noncontiguous,0x1b0100+8,4);be32(noncontiguous,0x1b0100+12,26);
    auto gap=esx::Document::parse(noncontiguous);
    reject([&]{gap.deleteSamples({0});},"Unsupported chunk layout accepted for deletion");
    check(gap.originalBytes()==noncontiguous && !gap.canUndo(),"Layout rejection changed the source snapshot or history");
}

}
namespace {
void transferTests() {
    auto raw=makeEsx({{0,{32000,1,{-32768,-1,0,2345,32767,111}}},
                      {3,{44100,1,{91,92,93}}},{256,{48000,2,{-20,20,-1,1,0,0,30000,-30000,9,-9}}}});
    auto offset=[](int p,int k){return 0x200+p*4280+(k<9?24+k*34:k<11?330+(k-9)*274:878+(k-11)*32);};
    be16(raw,offset(0,0),0);be16(raw,offset(0,9),0);be16(raw,offset(1,13),0);
    be16(raw,offset(2,10),256);be16(raw,offset(2,11),256);be16(raw,offset(3,0),5);
    auto h=0x1b0100;be32(raw,h+16,1);be32(raw,h+20,4);be32(raw,h+24,2);
    raw[h+34]=1;raw[h+36]=7;raw[h+37]=1;raw[h+38]=2;raw[h+39]=3;
    for(int n=0;n<2048;++n) raw[0x1b4200+n]=static_cast<std::uint8_t>(n*17+3);
    auto a=esx::audioBase+u32(raw,h+8);raw[a+14]=0x12;raw[a+15]=0x34;raw[a+28]=0x5a;
    auto sh=0x1b2900;be32(raw,sh+24,1);be32(raw,sh+28,3);raw[sh+38]=1;raw[sh+39]=0x75;raw[sh+40]=137;raw[sh+43]=0xa1;
    auto base=esx::Document::parse(raw);auto d=base;
    auto p=d.previewTransfer(0,2,false);
    check(p.audioBytesAfter==d.audioBytes()+12 && p.sourcePatterns==std::vector<int>({0,1}),"Copy preview must show PCM memory and unique source patterns");
    check(p.assignmentsToUpdate==0 && p.destinationPatterns.empty(),"Copy must keep source references");
    check(d.serialize()==raw && !d.canUndo(),"Preview must leave bytes/history untouched");
    d.transferSample(0,2,false);auto copied=d.serialize();auto reread=esx::Document::parse(copied);
    check(d.samples().size()==4 && d.audioBytes()==base.audioBytes()+12,"Copy sample count and memory");
    check(d.wav(sample(d,2))==base.wav(sample(base,0)) && reread.wav(sample(reread,2))==base.wav(sample(base,0)),"Copy playback/export/reopen PCM");
    check(sample(d,2).start==1 && sample(d,2).end==4 && sample(d,2).loop==2 && sample(d,2).stretch==7 && sample(d,2).slice && sample(d,2).level==1,"Copy must retain loop/stretch/slice/level in memory");
    check(sample(d,2).patterns.empty() && sample(d,0).patterns==std::vector<int>({0,1}),"Copy assignments must stay on the original");
    auto target=0x1b0100+2*40;
    check(std::equal(raw.begin()+h+16,raw.begin()+h+40,copied.begin()+target+16),"Copy must retain raw metadata, tuning and reserved bytes");
    check(std::equal(raw.begin()+0x1b4200,raw.begin()+0x1b4200+2048,copied.begin()+0x1b4200+2*2048),"Copy must duplicate the complete slice table");
    auto ca=esx::audioBase+u32(copied,target+8);
    check(copied[ca+12]==2 && copied[ca+14]==0x12 && copied[ca+15]==0x34 && copied[ca+28]==0x5a,"Copy must update block slot and preserve flags/padding");
    check(std::equal(raw.begin()+0x200,raw.begin()+0x1b0000,copied.begin()+0x200),"Copy must preserve all pattern/song bytes");
    d.markSaved();check(!d.isModified(),"Copy save point");
    check(d.undo() && d.serialize()==raw && d.isModified(),"One copy undo restores exact original and saved-state distinction");
    check(d.redo() && d.serialize()==copied && !d.isModified(),"Copy redo must return to saved state");
    p=d.previewTransfer(0,4,true);
    check(p.assignmentsToUpdate==3 && p.sourcePatterns.size()==2 && p.audioBytesBefore==p.audioBytesAfter,"Move preview counts parts and leaves memory unchanged");
    d.transferSample(0,4,true);auto moved=d.serialize();auto movedDoc=esx::Document::parse(moved);
    check(d.samples().size()==4 && d.audioBytes()==reread.audioBytes(),"Move preserves count and audio memory");
    check(d.patterns()[0].assignments[0]==4 && d.patterns()[0].assignments[9]==4 && d.patterns()[1].assignments[13]==4,"Move must rewrite all source part references");
    check(sample(d,4).patterns==std::vector<int>({0,1}) && d.assignmentCount(0)==0 && d.assignmentCount(4)==2,"Move must refresh both assignment directions");
    check(movedDoc.patterns()[0].assignments[9]==4 && movedDoc.wav(sample(movedDoc,4))==base.wav(sample(base,0)),"Moved references and PCM must survive serialization");
    check(std::all_of(moved.begin()+0x1b4200,moved.begin()+0x1b4200+2048,[](auto x){return x==0;}),"Move must clear the old original slice table");
    check(d.undo() && d.serialize()==copied && !d.isModified(),"One move undo restores exact saved copy and references");
    check(d.redo() && d.serialize()==moved,"One move redo restores exact result");
    auto before=d.serialize();auto history=d.canRedo();
    for(auto invalid:std::vector<std::pair<int,int>>{{99,6},{4,3},{4,4},{4,256},{4,-1},{4,384}}) {
        reject([&]{d.transferSample(invalid.first,invalid.second,false);},"Invalid transfer accepted");
        check(d.serialize()==before && d.canRedo()==history,"Rejected transfer must leave bytes/history intact");
    }
    p=d.previewTransfer(4,5,true);check(p.destinationPatterns==std::vector<int>{3},"Assigned empty target must be reported");
    reject([&]{d.transferSample(4,5,true);},"Assigned empty target requires consent");
    check(d.serialize()==before,"Refused target must be atomic");
    d.transferSample(4,5,true,true);
    check(d.assignmentCount(4)==0 && sample(d,5).patterns==std::vector<int>({0,1,3}),"Move into assigned target merges unique references after consent");
    check(d.undo() && d.serialize()==before,"Assigned target move undo");
    d.transferSample(256,257,false);auto stereo=d.serialize();auto sr=esx::Document::parse(stereo);
    check(d.wav(sample(d,257))==base.wav(sample(base,256)) && sr.wav(sample(sr,257))==base.wav(sample(base,256)),"Stereo copy retains separate unequal channels");
    check(std::equal(raw.begin()+sh+24,raw.begin()+sh+44,stereo.begin()+sh+44+24),"Stereo copy raw metadata and reserved bytes");
    d.transferSample(256,258,true);
    check(d.patterns()[2].assignments[10]==258 && d.patterns()[2].assignments[11]==258,"Stereo move updates every reference");
    check(sample(d,258).start==1 && sample(d,258).end==3 && sample(d,258).stretch==137,"Stereo move metadata");
    check(d.undo() && d.serialize()==stereo,"Stereo move undo");
    // Operations remain composable with previous-version edits.
    d=base;d.transferSample(0,2,false);auto c=d.serialize();
    auto index=std::find_if(d.samples().begin(),d.samples().end(),[](const auto& s){return s.number==2;})-d.samples().begin();
    d.renameSample(index,"RENAMED");auto named=d.serialize();d.transferSample(2,6,true);
    check(sample(d,6).name=="RENAMED" && sample(d,6).loop==2,"Moving a renamed copy retains metadata");
    check(d.undo() && d.serialize()==named,"Undo moved copy");
    d.replaceWav(2,{22050,1,{-1,1,2}});auto replaced=d.serialize();
    check(sample(d,2).start==0 && sample(d,2).stretch==255 && sample(d,2).level==1,"Replacement of copied sample resets markers and retains level");
    auto rh=0x1b0100+2*40;check(replaced[rh+35]==raw[h+35],"Replacement of copy preserves reserved metadata");
    check(d.undo() && d.serialize()==named,"Undo replacement restores copied markers/slice/flags exactly");
    d.deleteSamples({2});check(d.samples().size()==base.samples().size(),"Deletion of a copy");
    check(d.undo() && d.serialize()==named,"Undo copy deletion");
    d.undo();check(d.serialize()==c,"Undo copy rename");d.undo();check(d.serialize()==raw,"Undo copy restores original");
    d=base;d.deleteSamples({3});d.transferSample(0,3,false);auto reused=d.serialize();
    check(sample(d,3).slice && sample(d,3).loop==2,"Copy to a deleted original slot must use the source's metadata");
    check(d.undo() && d.redo() && d.serialize()==reused,"Deleted-target copy history");
    d.deleteSamples({3},true);d.importWav({44100,1,{1,2,3}},"FRESH",3);
    check(!sample(d,3).slice && sample(d,3).level==0,"Reimport after deleting copy must not inherit copied metadata");
    d=base;d.importWav({22050,1,{1,2,3,4}},"IMPORTED",2);d.transferSample(2,6,true);
    check(sample(d,6).name=="IMPORTED" && sample(d,6).rate==22050 && d.assignmentCount(2)==0,"Move an imported sample");
    check(d.undo() && sample(d,2).name=="IMPORTED","Undo imported sample move");
    d=base;d.replaceWav(0,{22050,1,{-1,1,2}});auto repl=d.serialize();d.transferSample(0,6,false);
    check(sample(d,6).start==0 && sample(d,6).stretch==255 && sample(d,6).level==1,"Copy the effective replaced sample");
    check(d.undo() && d.serialize()==repl,"Undo replacement copy");
    d=base;d.transferSample(0,2,true);d.transferSample(2,4,true);auto chain=d.serialize();
    check(d.assignmentCount(0)==0 && d.assignmentCount(2)==0 && d.assignmentCount(4)==2,"Chained moves update current references");
    d.markSaved();d.undo();check(d.isModified(),"Undo chained move past saved state");d.redo();check(!d.isModified() && d.serialize()==chain,"Redo chained move to save point");
    d.undo();d.transferSample(2,6,true);check(!d.canRedo() && d.isModified(),"Transfer branch clears redo");
    d=base;d.transferSample(0,2,true);d.transferSample(2,0,true);
    check(d.serialize()==raw,"Moving back to the original slot restores all bytes");
    check(!d.isModified(),"A move back to identical contents must be clean");
    d=base;d.transferSample(0,2,false);auto savedCopy=d.serialize();d.markSaved();d.deleteSamples({2});d.transferSample(0,2,false);
    check(d.serialize()==savedCopy && !d.isModified(),"Recreating the identical saved copy must be clean");
    // A copy must account for chunk overhead as well as PCM; a move fits.
    esx::WavAudio big{44100,1,std::vector<std::int16_t>(esx::maxAudioBytes/2-20,1)};
    auto full=esx::Document::parse(makeEsx({{0,big}}));auto fullBytes=full.serialize();
    reject([&]{full.previewTransfer(0,2,false);},"Capacity overflow in copy preview");
    reject([&]{full.transferSample(0,2,false);},"Capacity overflow in copy operation");
    check(!full.canUndo() && full.serialize()==fullBytes,"Capacity rejection must preserve exact original");
    full.transferSample(0,2,true);check(full.audioBytes()==big.pcm.size()*2,"Move must work near capacity");
    check(full.undo() && full.serialize()==fullBytes,"Near-capacity move undo");
    esx::WavAudio overheadAudio{44100,1,std::vector<std::int16_t>(esx::maxAudioBytes/2-22,1)};
    auto overhead=esx::Document::parse(makeEsx({{0,{44100,1,{1}}},{3,overheadAudio}}));
    check(overhead.audioBytes()+2<esx::maxAudioBytes,"Overhead boundary fixture must have enough PCM capacity");
    reject([&]{overhead.transferSample(0,2,false);},"Copy must reject chunk/padding overflow even when PCM fits");
    check(!overhead.canUndo() && !overhead.isModified(),"Chunk overhead rejection must not change history/state");
    d=base;d.transferSample(0,2,false);d.undo();reject([&]{d.transferSample(0,3,false);},"Occupied target accepted with pending redo");
    check(d.canRedo() && d.redo() && d.samples().size()==4,"A failed transfer must preserve the pending redo branch");
    auto odd=raw;be32(odd,esx::audioBase,0);auto unsupported=esx::Document::parse(odd);
    reject([&]{unsupported.transferSample(0,2,false);},"Unrecognized original chunks must be rejected");
    check(unsupported.serialize()==odd && !unsupported.canUndo(),"Unsupported layout rejection must be atomic");
}
}

namespace {
void batchTests() {
    using Mode=esx::SampleTransferMode;
    auto raw=makeEsx({{0,{32000,1,{-32768,-1,0,2345,32767,111}}},
                      {3,{44100,1,{91,92,93}}},{256,{48000,2,{-20,20,-1,1,0,0,30000,-30000,9,-9}}},{257,{22050,2,{5,-5,6,-6}}}});
    auto offset=[](int p,int k){return 0x200+p*4280+(k<9?24+k*34:k<11?330+(k-9)*274:878+(k-11)*32);};
    be16(raw,offset(0,0),0);be16(raw,offset(0,9),0);be16(raw,offset(1,13),0);be16(raw,offset(1,1),3);
    be16(raw,offset(2,10),256);be16(raw,offset(2,11),257);be16(raw,offset(3,0),5);
    auto h=0x1b0100;be32(raw,h+16,1);be32(raw,h+20,4);be32(raw,h+24,2);
    raw[h+34]=1;raw[h+36]=7;raw[h+37]=1;raw[h+38]=2;raw[h+39]=3;
    for(int n=0;n<2048;++n) raw[0x1b4200+n]=static_cast<std::uint8_t>(n*17+3);
    auto base=esx::Document::parse(raw);
    // Planning: free slots from the first destination, ascending sources.
    auto plan=base.planSampleTransfer({3,0},1);
    check(plan==std::vector<std::pair<int,int>>({{0,1},{3,2}}),"Batch plan fills free slots in order");
    check(base.planSampleTransfer({0},4)==std::vector<std::pair<int,int>>({{0,4}}),"Single plan uses the chosen slot");
    reject([&]{base.planSampleTransfer({0,256},1);},"Mixed mono/stereo batch accepted");
    reject([&]{base.planSampleTransfer({0,3},255);},"Batch beyond the bank accepted");
    reject([&]{base.planSampleTransfer({0},256);},"Destination in the other bank accepted");
    // Multiple copy equals sequential copies and is one undo step.
    auto seq=base;seq.transferSample(0,1,false,true);seq.transferSample(3,2,false);auto sequential=seq.serialize();
    auto d=base;auto p=d.previewSampleBatch(plan,Mode::Copy);
    check(p.audioBytesAfter==base.audioBytes()+12+6 && p.assignmentsToUpdate==0,"Batch copy memory preview");
    check(p.sourcePatterns==std::vector<int>({0,1}) && p.destinationPatterns==std::vector<int>({}),"Batch copy pattern preview");
    check(d.serialize()==raw && !d.canUndo(),"Batch preview leaves document unchanged");
    d.transferSamples(plan,Mode::Copy);
    check(d.serialize()==sequential,"Batch copy must equal sequential copies byte for byte");
    check(d.undo() && d.serialize()==raw && !d.canUndo(),"One undo restores the whole batch copy");
    check(d.redo() && d.serialize()==sequential,"Batch copy redo");
    // Multiple move equals sequential moves and remaps every reference.
    seq=base;seq.transferSample(0,1,true,true);seq.transferSample(3,2,true);sequential=seq.serialize();
    d=base;p=d.previewSampleBatch(plan,Mode::Move);
    check(p.assignmentsToUpdate==4 && p.audioBytesAfter==p.audioBytesBefore,"Batch move preview");
    d.transferSamples(plan,Mode::Move);
    check(d.serialize()==sequential,"Batch move must equal sequential moves byte for byte");
    check(d.patterns()[0].assignments[0]==1 && d.patterns()[1].assignments[1]==2 && d.patterns()[1].assignments[13]==1,"Batch move remaps all references");
    check(d.undo() && d.serialize()==raw,"One undo restores the whole batch move");
    // Destination consent and invalid plans are atomic.
    reject([&]{d.transferSamples({{0,5}},Mode::Copy);},"Assigned empty destination requires consent");
    reject([&]{d.transferSamples({{0,3}},Mode::Copy);},"Occupied copy destination accepted");
    reject([&]{d.transferSamples({{0,3}},Mode::Move);},"Occupied move destination outside the batch accepted");
    reject([&]{d.transferSamples({{0,1},{3,1}},Mode::Copy);},"Duplicate destination accepted");
    reject([&]{d.transferSamples({{0,256}},Mode::Copy);},"Cross-bank destination accepted");
    reject([&]{d.transferSamples({},Mode::Copy);},"Empty batch accepted");
    check(d.serialize()==raw && !d.canUndo() && d.canRedo(),"Rejected batches leave bytes and history intact");
    // Swap exchanges audio, metadata and slice data, and references follow the sound.
    d=base;p=d.previewSampleBatch({{0,3}},Mode::Swap);
    check(p.assignmentsToUpdate==4 && p.audioBytesAfter==p.audioBytesBefore && p.destinationPatterns.empty(),"Swap preview");
    check(p.sourcePatterns==std::vector<int>({0,1}),"Swap preview lists patterns of both slots");
    d.transferSamples({{0,3}},Mode::Swap);auto swapped=d.serialize();auto sr=esx::Document::parse(swapped);
    check(d.wav(sample(d,3))==base.wav(sample(base,0)) && d.wav(sample(d,0))==base.wav(sample(base,3)),"Swap exchanges audio");
    check(sr.wav(sample(sr,3))==base.wav(sample(base,0)) && sr.wav(sample(sr,0))==base.wav(sample(base,3)),"Swapped audio survives serialization");
    check(sample(d,3).loop==2 && sample(d,3).stretch==7 && sample(d,3).slice && sample(d,3).level==1,"Swap moves metadata with the sound");
    check(std::equal(raw.begin()+h+8+8,raw.begin()+h+40,swapped.begin()+h+3*40+16),"Swap preserves raw header bytes");
    check(std::equal(raw.begin()+0x1b4200,raw.begin()+0x1b4200+2048,swapped.begin()+0x1b4200+3*2048),"Swap moves the slice table");
    check(sr.patterns()[0].assignments[0]==3 && sr.patterns()[0].assignments[9]==3 && sr.patterns()[1].assignments[1]==0,"Swap exchanges references");
    check(sr.patterns()[3].assignments[0]==5,"Swap leaves unrelated references");
    check(d.undo() && d.serialize()==raw && !d.isModified(),"Swap undo restores the original");
    check(d.redo() && d.serialize()==swapped,"Swap redo");
    d.transferSamples({{3,0}},Mode::Swap);check(d.serialize()==raw && !d.isModified(),"Swapping back restores identical bytes");
    d=base;d.transferSamples({{0,3},{3,0}},Mode::Move);check(d.serialize()==swapped,"A cyclic batch move equals a swap");
    d=base;d.transferSamples({{256,257}},Mode::Swap);auto ss=esx::Document::parse(d.serialize());
    check(ss.wav(sample(ss,257))==base.wav(sample(base,256)) && ss.patterns()[2].assignments[10]==257 && ss.patterns()[2].assignments[11]==256,"Stereo swap");
    reject([&]{base.previewSampleBatch({{0,1}},Mode::Swap);},"Swap with an empty slot accepted");
    reject([&]{base.previewSampleBatch({{0,256}},Mode::Swap);},"Cross-bank swap accepted");
    reject([&]{base.previewSampleBatch({{0,3},{256,257}},Mode::Swap);},"Swap of more than one pair accepted");
    // Swap composes with earlier edits of both slots.
    d=base;auto i3=std::find_if(d.samples().begin(),d.samples().end(),[](const auto& s){return s.number==3;})-d.samples().begin();
    d.renameSample(i3,"THREE");d.replaceWav(0,{22050,1,{7,8}});auto edited=d.serialize();
    d.transferSamples({{0,3}},Mode::Swap);
    check(sample(d,0).name=="THREE" && sample(d,3).rate==22050 && sample(d,3).frames==2,"Swap carries renamed and replaced samples");
    check(d.undo() && d.serialize()==edited,"Undo swap after other edits");
    // Clipboard: snapshots paste into the same or another library.
    auto clip=base.copySample(0);
    check(clip.metadata.number==0 && clip.header.size()==40 && clip.slice.size()==2048 && clip.blocks[1].empty(),"Mono clip contents");
    auto stereoClip=base.copySample(256);check(stereoClip.header.size()==44 && stereoClip.slice.empty() && !stereoClip.blocks[1].empty(),"Stereo clip contents");
    reject([&]{base.copySample(1);},"Copying an empty slot accepted");
    d=base;auto targets=d.planPaste({clip,stereoClip},4);
    check(targets==std::vector<int>({4,258}),"Paste plan starts at the selection and skips occupied/assigned slots");
    check(d.planPaste({clip},5)==std::vector<int>({6}),"Paste plan skips slots referenced by patterns");
    check(d.planPaste({clip},255)==std::vector<int>({255}) && d.planPaste({clip,clip},255)==std::vector<int>({255,1}),"Paste plan wraps around the bank");
    d.pasteSamples({clip,stereoClip},targets);
    check(d.wav(sample(d,4))==base.wav(sample(base,0)) && d.wav(sample(d,258))==base.wav(sample(base,256)),"Paste restores audio");
    seq=base;seq.transferSample(0,4,false);seq.transferSample(256,258,false);
    check(d.serialize()==seq.serialize(),"Paste in the same library equals copy");
    check(d.undo() && d.serialize()==raw,"One undo removes all pasted samples");
    reject([&]{d.pasteSamples({clip},{5});},"Paste into an assigned slot needs consent");
    reject([&]{d.pasteSamples({clip},{3});},"Paste into an occupied slot accepted");
    reject([&]{d.pasteSamples({clip},{256});},"Mono paste into stereo bank accepted");
    reject([&]{d.pasteSamples({clip},{});},"Paste without destinations accepted");
    auto broken=clip;broken.blocks[0].pop_back();reject([&]{d.pasteSamples({broken},{4});},"Malformed clip accepted");
    check(d.serialize()==raw && d.canRedo(),"Rejected pastes are atomic");
    d.pasteSamples({clip},{5},true);check(sample(d,5).patterns==std::vector<int>({3}),"Consented paste into assigned slot");
    // Paste into another library, then edit the source: the clip is independent.
    auto other=esx::Document::parse(makeEsx({{10,{44100,1,{1,2,3}}}}));auto otherRaw=other.serialize();
    other.pasteSamples({clip,stereoClip},other.planPaste({clip,stereoClip}));
    auto pasted=esx::Document::parse(other.serialize());
    check(pasted.samples().size()==3 && pasted.wav(sample(pasted,0))==base.wav(sample(base,0)) && pasted.wav(sample(pasted,256))==base.wav(sample(base,256)),"Cross-library paste");
    check(sample(pasted,0).loop==2 && sample(pasted,0).stretch==7 && sample(pasted,0).slice && sample(pasted,0).name=="Original","Cross-library paste keeps metadata");
    check(std::equal(raw.begin()+0x1b4200,raw.begin()+0x1b4200+2048,other.serialize().begin()+0x1b4200),"Cross-library paste keeps the slice table");
    check(other.undo() && other.serialize()==otherRaw,"Cross-library paste undo");
    esx::WavAudio big{44100,1,std::vector<std::int16_t>(esx::maxAudioBytes/2-20,1)};
    auto full=esx::Document::parse(makeEsx({{0,big}}));
    reject([&]{full.pasteSamples({clip},{2});},"Paste beyond capacity accepted");
    reject([&]{full.transferSamples({{0,2}},Mode::Copy);},"Batch copy beyond capacity accepted");
    full.transferSamples({{0,2}},Mode::Move);check(full.audioBytes()==big.pcm.size()*2,"Batch move near capacity");
}
}

int main(int argc,char** argv){try{if(argc==2 && std::string(argv[1])=="--batch-only") batchTests(); else if(argc==2 && std::string(argv[1])=="--transfer-only") transferTests(); else if(argc==2 && std::string(argv[1])=="--replacement-only") replacementTests(); else if(argc==2 && std::string(argv[1])=="--deletion-only") deletionTests(); else {wavTests();importTests();} std::cout<<checks<<" audio checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<"after \""<<lastCheck<<"\": "<<e.what()<<'\n';return 1;}}
