#include "esx.hpp"
#include <algorithm>
#include <functional>
#include <iostream>
#include <fstream>
#include <iterator>
#include <random>
#include <stdexcept>

namespace {
int checks=0;
void check(bool value, const char* message) {
    ++checks; if (!value) throw std::runtime_error(message);
}
void rejected(const std::function<void()>& f, const char* message) {
    bool caught=false;
    try { f(); } catch(const std::runtime_error&) { caught=true; }
    check(caught,message);
}
void be32(std::vector<std::uint8_t>& b,std::size_t p,std::uint32_t v) {
    for (int i=3;i>=0;--i) { b[p+i]=v&255; v>>=8; }
}
void be16(std::vector<std::uint8_t>& b,std::size_t p,std::uint16_t v) { b[p]=v>>8; b[p+1]=v&255; }
void name(std::vector<std::uint8_t>& b,std::size_t p,const char* s) { std::copy(s,s+8,b.begin()+p); }
std::vector<std::uint8_t> fixture() {
    std::vector<std::uint8_t> b(esx::audioBase+96,0);
    const std::uint8_t magic[]={'K','O','R','G',0,0,0,0x71,'E','S','X',0};
    std::copy(magic,magic+12,b.begin()); std::copy(magic,magic+8,b.begin()+0x1b0000);
    std::fill(b.begin()+0x1b0100,b.begin()+0x1b3f00,255);
    be32(b,0x1b0020,1); be32(b,0x1b0024,1);
    for(int i=0;i<256;++i) {
        auto p=0x200+i*4280;
        for(int k=0;k<14;++k) {
            auto o=k<9?24+k*34:k<11?330+(k-9)*274:878+(k-11)*32;
            be16(b,p+o,65535);
        }
    }
    auto m=0x1b0100;
    std::fill(b.begin()+m,b.begin()+m+40,0);
    name(b,m,"Mono    "); be32(b,m+8,0); be32(b,m+12,24);
    be32(b,m+16,1); be32(b,m+20,3); be32(b,m+24,2); be32(b,m+28,44100);
    b[m+36]=255;
    auto s=0x1b2900;
    std::fill(b.begin()+s,b.begin()+s+44,0);
    name(b,s,"Stereo  "); be32(b,s+8,32); be32(b,s+12,56); be32(b,s+16,64); be32(b,s+20,88);
    be32(b,s+24,0); be32(b,s+28,3); be32(b,s+32,32000); b[s+40]=255;
    const std::uint16_t left[]={0x8000,0xffff,0x0000,0x7fff}, right[]={0x7fff,0x0000,0xffff,0x8000};
    for(int i=0;i<4;++i) {
        be16(b,esx::audioBase+16+2*i,left[i]);
        be16(b,esx::audioBase+48+2*i,left[i]);
        be16(b,esx::audioBase+80+2*i,right[i]);
    }
    name(b,0x200,"Test120 "); be16(b,0x208,120<<7); b[0x20b]=3;
    be16(b,0x200+24,0); be16(b,0x200+58,0); be16(b,0x200+330,256);
    name(b,0x130000,"SongOne "); be16(b,0x130008,(125<<7)|7);
    return b;
}
struct Sandbox {
    std::filesystem::path path;
    Sandbox() {
        std::random_device random;
        for(int i=0;i<32;++i) {
            path=std::filesystem::temp_directory_path()/("electribe-test-"+std::to_string(random()));
            if(std::filesystem::create_directory(path)) return;
        }
        throw std::runtime_error("Unable to create test directory");
    }
    ~Sandbox() { std::error_code ignored; std::filesystem::remove_all(path,ignored); }
};
std::vector<std::uint8_t> read(const std::filesystem::path& path) {
    std::ifstream in(path,std::ios::binary);
    if(!in) throw std::runtime_error("Unable to read test file");
    return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
void editingChecks() {
    const auto raw=fixture();
    auto doc=esx::Document::parse(raw);
    check(doc.serialize()==raw && !doc.isModified(),"An untouched document must serialize byte-for-byte identically");
    check(!doc.canUndo() && !doc.canRedo() && !doc.undo() && !doc.redo(),"Empty edit history");
    check(!doc.renameSample(0,"Mono") && !doc.isModified() && !doc.canUndo(),"Renaming to the same name must be a no-op");
    check(doc.renameSample(0,"KICK-001") && doc.isModified(),"Eight-character rename must mark the document modified");
    auto edited=doc.serialize(); auto expected=raw;
    name(expected,0x1b0100,"KICK-001");
    check(edited==expected && doc.originalBytes()==raw,"Mono rename must change only the eight name bytes, preserving the original snapshot");
    check(esx::Document::parse(edited).samples()[0].name=="KICK-001","Renamed sample must survive reopening");
    check(doc.undo() && doc.serialize()==raw && !doc.isModified(),"Undo must restore the exact original bytes and clean state");
    check(doc.redo() && doc.serialize()==edited && doc.isModified(),"Redo must restore the renamed bytes");
    doc.markSaved();
    check(!doc.isModified() && doc.canUndo(),"Saving must retain undo history");
    check(doc.undo() && doc.isModified(),"Undo past the saved state must mark the document modified");
    check(doc.redo() && !doc.isModified(),"Redo to the saved state must clear the modified indicator");
    doc.undo();
    check(doc.renameSample(0,"Other") && !doc.canRedo() && doc.isModified(),"A new branch at the same history index as a saved state must remain modified");
    doc.renameSample(0,"KICK-001");
    check(!doc.isModified(),"Returning to the saved contents through another edit must be clean");
    const auto before=doc.serialize();
    for(const std::string& input:std::vector<std::string>{"","123456789","   ","bad\nname","caf\xc3\xa8"}) {
        rejected([&]{doc.renameSample(0,input);},"Invalid name accepted");
        check(doc.serialize()==before && !doc.isModified(),"Rejected names must leave bytes and save point untouched");
    }
    rejected([&]{doc.renameSample(999,"Bad");},"Invalid sample index accepted");
    auto stereo=esx::Document::parse(raw);
    stereo.renameSample(1,"Pad"); expected=raw; name(expected,0x1b2900,"Pad     ");
    check(stereo.serialize()==expected,"Stereo rename must use the stereo header and preserve both audio channels");
    auto original=esx::Document::parse(raw);
    check(stereo.wav(stereo.samples()[1])==original.wav(original.samples()[1]),"Renaming must preserve the exported stereo PCM");
    auto nulRaw=raw; nulRaw[0x1b0104]=0; nulRaw[0x1b0105]=1; nulRaw[0x1b0106]=255;
    auto nul=esx::Document::parse(nulRaw);
    check(!nul.renameSample(0,"Mono   ") && nul.serialize()==nulRaw,"Unchanged names must retain unusual original padding");
    nul.renameSample(0,"New"); nul.undo();
    check(nul.serialize()==nulRaw,"Undo must restore original NUL padding and reserved name bytes");
    Sandbox box;
    auto source=box.path/"original.esx";
    esx::Document::parse(raw).saveCopy(source);
    auto loaded=esx::Document::load(source);
    loaded.saveCopy(box.path/"roundtrip.esx");
    check(read(box.path/"roundtrip.esx")==raw,"Actual unmodified save/reopen must preserve every byte");
    loaded.renameSample(0,"TEST-BD1");
    loaded.saveCopy(box.path/"edited.esx");
    check(loaded.isModified(),"Writing a copy must not silently move the caller's save point");
    check(read(box.path/"edited.esx")==loaded.serialize() && esx::Document::load(box.path/"edited.esx").samples()[0].name=="TEST-BD1","Edited copy must be verified and readable");
    rejected([&]{loaded.saveCopy(source,true);},"Overwriting the original must be forbidden even when overwrite is requested");
    check(read(source)==raw,"Original bytes changed during saving");
    rejected([&]{loaded.saveCopy(box.path/"roundtrip.esx");},"Existing destinations must not be overwritten without explicit consent");
    check(read(box.path/"roundtrip.esx")==raw,"A refused overwrite changed an existing destination");
    rejected([&]{loaded.saveCopy(box.path/"missing"/"failure.esx");},"Saving into a missing directory must fail");
    check(loaded.isModified(),"Failed saves must preserve unsaved changes");
    loaded.saveCopy(box.path/"roundtrip.esx",true);
    check(read(box.path/"roundtrip.esx")==loaded.serialize(),"Confirmed overwrite of a separate copy must succeed");
    std::filesystem::create_hard_link(source,box.path/"hardlink.esx");
    rejected([&]{loaded.saveCopy(box.path/"hardlink.esx",true);},"Hard-link aliases of the original must be protected");
    std::error_code symlinkError;
    std::filesystem::create_symlink(source,box.path/"symlink.esx",symlinkError);
    if(!symlinkError) rejected([&]{loaded.saveCopy(box.path/"symlink.esx",true);},"Symbolic-link aliases of the original must be protected");
    check(read(source)==raw,"Alias attempts changed the original file");
    const auto editedBeforeMove=loaded.serialize();
    const auto relocated=box.path/std::filesystem::u8path("rinominata è.esx");
    std::filesystem::rename(source,relocated);
    loaded.relocateOrigin(relocated);
    check(loaded.serialize()==editedBeforeMove && loaded.isModified() && loaded.canUndo(),"Relocating the source must retain unsaved edits and history");
    rejected([&]{loaded.saveCopy(relocated,true);},"The relocated source must remain protected");
    rejected([&]{loaded.saveCopy(box.path/"hardlink.esx",true);},"Aliases must remain protected after relocation");
    rejected([&]{loaded.relocateOrigin(box.path/"missing.esx");},"Missing relocation target accepted");
    rejected([&]{loaded.saveCopy(relocated,true);},"A failed relocation must retain source protection");
    check(read(relocated)==raw,"Relocation or refused saves changed the original bytes");
    loaded.saveCopy(source);
    check(read(source)==editedBeforeMove,"The old source name must be reusable for a separate copy after relocation");
    loaded.markSaved();
    const auto movedAgain=box.path/"moved-again.esx";
    std::filesystem::rename(relocated,movedAgain); loaded.relocateOrigin(movedAgain);
    check(!loaded.isModified() && loaded.canUndo(),"Relocation must retain a clean save point and undo history");
    auto parsed=esx::Document::parse(raw);
    rejected([&]{parsed.relocateOrigin(movedAgain);},"A memory-only document must not acquire an unrelated origin");
    bool temporaryFound=false;
    for(const auto& item:std::filesystem::directory_iterator(box.path))
        if(item.path().filename().string().find(".esx-library-editor-")==0) temporaryFound=true;
    check(!temporaryFound,"Temporary save files must be removed after completion");
}
}
int main() {
    try {
        const auto raw=fixture();
        const auto d=esx::Document::parse(raw);
        check(d.originalBytes()==raw,"Parsing must preserve every original byte, including reserved regions");
        check(d.samples().size()==2,"Mono and stereo samples must both be decoded");
        const auto& m=d.samples()[0]; const auto& s=d.samples()[1];
        check(m.slot()=="000" && s.slot()=="000S","Hardware slot numbering");
        check(m.frames==4 && m.rate==44100 && m.start==1 && m.end==3 && m.loop==2,"Mono metadata");
        check(s.frames==4 && s.channels==2 && s.rate==32000 && !s.loop,"Stereo metadata has no mono loop field");
        check(d.amplitude(m,0,0)==-32768 && d.amplitude(m,1,0)==-1 && d.amplitude(m,3,0)==32767,"Signed big-endian audio");
        check(d.amplitude(s,0,1)==32767 && d.amplitude(s,3,1)==-32768,"Right channel addressing");
        check(d.audioBytes()==24,"Stereo occupies twice the mono memory per frame");
        check(m.patterns==std::vector<int>{0} && s.patterns==std::vector<int>{0},"Repeated assignments count a pattern once");
        check(d.patterns()[0].tempo==120 && d.patterns()[0].bars==4,"Pattern tempo and length bit fields");
        check(d.songs()[0].tempo==125.7 && d.songs()[0].name=="SongOne","Song fractional tempo and name");
        auto wav=d.wav(s);
        const std::vector<std::uint8_t> expectedPcm={0,128,255,127,255,255,0,0,0,0,255,255,255,127,0,128};
        check(wav.size()==60,"Stereo RIFF length");
        check(wav[22]==2 && wav[23]==0 && wav[24]==0 && wav[25]==125,"WAV channel count and 32000 Hz little-endian rate");
        check(std::equal(expectedPcm.begin(),expectedPcm.end(),wav.begin()+44),"WAV must swap byte order and interleave L/R without changing PCM values");
        auto bad=raw; bad.resize(20);
        rejected([&]{ esx::Document::parse(bad); },"Truncated header accepted");
        bad=raw; bad[0]='X';
        rejected([&]{ esx::Document::parse(bad); },"Incorrect KORG signature accepted");
        bad=raw; be32(bad,0x1b0100+12,0x100000);
        rejected([&]{ esx::Document::parse(bad); },"Out-of-file audio accepted");
        bad=raw; be32(bad,0x1b2900+20,86);
        rejected([&]{ esx::Document::parse(bad); },"Unequal stereo channel lengths accepted");
        bad=raw; be32(bad,0x1b0100+28,0);
        rejected([&]{ esx::Document::parse(bad); },"Zero sample rate accepted");
        bad=raw; be32(bad,0x1b0020,257);
        rejected([&]{ esx::Document::parse(bad); },"Too many mono samples accepted");
        bad=raw; be32(bad,0x1b0020,0);
        check(!esx::Document::parse(bad).warnings().empty(),"Counter mismatch must be reported");
        bool rangeError=false;
        try { d.amplitude(m,4,0); } catch(const std::out_of_range&) { rangeError=true; }
        check(rangeError,"Out-of-range audio access accepted");
        editingChecks();
        std::cout << checks << " checks passed\n";
        return 0;
    } catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
