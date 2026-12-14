#include "esx.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
namespace {
int checks=0;
void check(bool value,const char* why) {++checks;if(!value) throw std::runtime_error(why);}
// Signatures read from ESX-1 and ESX-1SD libraries, written out here
// independently of the implementation.
const std::uint8_t esx1File[8]={0x05,0x26,0x79,0xa4,0x00,0x01,0x00,0x00},esx1SdFile[8]={0x5f,0x0f,0x40,0xb5,0x00,0x02,0x00,0x02};
const std::uint8_t esx1Samples[12]={0x87,0x14,0x6f,0x2a,'0','1','0','0','0','0','0','0'},esx1SdSamples[12]={0x09,0xd6,0x14,0x0a,'0','2','0','0','0','0','0','0'};
bool signature(const std::vector<std::uint8_t>& b,const std::uint8_t* file,const std::uint8_t* samples) {
    return std::equal(file,file+8,b.begin()+12) && std::equal(samples,samples+12,b.begin()+0x1b000c);
}
void contents(esx::LibraryFormat format) {
    using G=esx::GlobalParameter;
    auto d=esx::Document::blank(format);
    const auto& b=d.originalBytes();
    check(b.size()==esx::audioBase+16 && d.samples().empty() && d.warnings().empty() && d.audioBytes()==0,"A new library has no samples and no audio");
    check(d.format()==format && !d.isModified() && !d.canUndo(),"A new library has its model's format and nothing to save or undo");
    check(format==esx::LibraryFormat::Esx1?signature(b,esx1File,esx1Samples):signature(b,esx1SdFile,esx1SdSamples),"The file carries its model's signatures");
    check(std::equal(b.begin(),b.begin()+12,std::begin({std::uint8_t('K'),std::uint8_t('O'),std::uint8_t('R'),std::uint8_t('G'),std::uint8_t(0),std::uint8_t(0),std::uint8_t(0),std::uint8_t(0x71),std::uint8_t('E'),std::uint8_t('S'),std::uint8_t('X'),std::uint8_t(0)})),"ESX-1 magic");
    check(d.freeSlots(1).size()==256 && d.freeSlots(2).size()==128,"All 256 mono and 128 stereo slots are free");
    bool init=true,off=true;
    for(std::size_t i=0;i<256;++i) {
        init&=d.isInitPattern(i) && d.patterns()[i].name=="Init" && d.patterns()[i].tempo==120;
        for(int part=0;part<14;++part) off&=d.patterns()[i].assignments[std::size_t(part)]==65535;
    }
    check(init && off,"256 Init patterns at 120 BPM, every part Off");
    bool empty=true;
    for(const auto& s:d.songs()) empty&=s.name.empty() && s.tempo==120 && s.length==1 && s.events==0 && !s.tempoLock && !s.muteHold && s.nextSong==0 && s.positions.size()==1 && s.positions[0]==esx::SongPosition{0,0};
    check(d.songs().size()==64 && empty && d.songEventProblem().empty(),"64 empty songs without events");
    check(d.globalParameter(G::MemoryProtect)==0 && d.globalParameter(G::ArpControl)==0 && d.globalParameter(G::AudioInMode)==1 && d.globalParameter(G::MidiClock)==0,"Writable, Arp Normal, Audio In Stereo, internal clock");
    check(d.globalParameter(G::NoteEnable)==1 && d.globalParameter(G::SysExEnable)==1 && d.globalParameter(G::ControlChangeEnable)==1 && d.globalParameter(G::ProgramChangeEnable)==1,"All MIDI messages enabled");
    check(d.globalParameter(G::PitchBendRange)==2 && d.globalParameter(G::Keyboard1Channel)==1 && d.globalParameter(G::Keyboard2Channel)==2 && d.globalParameter(G::DrumChannel)==10,"Pitch bend +2, channels 1, 2 and 10");
    // TABLE27 and TABLE28 defaults of the MIDI implementation.
    const int notes[13]={0x24,0x26,0x28,0x29,0x2b,0x2a,0x2e,0x31,0x33,0x09,0x0a,0x0b,0x0c};
    const int controls[33]={89,90,87,88,82,74,71,79,83,5,10,75,7,18,86,85,19,91,81,80,12,92,93,20,13,94,95,21,24,25,26,22,23};
    bool midi=true;
    for(int i=0;i<13;++i) midi&=d.globalDrumNote(i)==notes[i];
    for(int i=0;i<33;++i) midi&=d.globalControlNumber(i)==controls[i];
    check(midi,"Drum notes and control change map at Korg's defaults");
    bool set=true;for(int slot=0;slot<128;++slot) set&=d.patternSetPattern(slot)==slot;
    check(set,"The Pattern Set plays A.01..B.64 in order");
    check(std::all_of(b.begin()+0x1b0100,b.begin()+0x1b3f00,[](std::uint8_t v){return v==0xff;}),"Empty sample slot headers");
}
}
int main() {
    try {
        contents(esx::LibraryFormat::Esx1);contents(esx::LibraryFormat::Esx1Sd);
        // The two models differ only in their signatures.
        const auto a=esx::Document::blank(esx::LibraryFormat::Esx1).originalBytes(),b=esx::Document::blank(esx::LibraryFormat::Esx1Sd).originalBytes();
        bool onlySignatures=a.size()==b.size();
        for(std::size_t i=0;i<a.size() && onlySignatures;++i)
            if(a[i]!=b[i]) onlySignatures=(i>=12 && i<20) || (i>=0x1b000c && i<0x1b0018);
        check(onlySignatures && a==esx::Document::blank(esx::LibraryFormat::Esx1).originalBytes(),"Same content for both models, and the same every time");
        auto unknown=a;unknown[12]^=1;
        check(!esx::Document::parse(unknown).format(),"An unknown signature has no format");
        // Saved, reloaded, then filled: the audio memory layout accepts imports.
        const auto folder=std::filesystem::temp_directory_path()/("esx-library-editor-new-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        std::filesystem::create_directories(folder);
        struct Cleanup {std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove_all(p,e);}} cleanup{folder};
        esx::Document::blank(esx::LibraryFormat::Esx1Sd).saveCopy(folder/"new.esx");
        auto d=esx::Document::load(folder/"new.esx");
        check(d.originalBytes()==b && d.format()==esx::LibraryFormat::Esx1Sd,"A saved new library reloads unchanged");
        bool refused=false;
        try {esx::Document::blank(esx::LibraryFormat::Esx1).saveCopy(folder/"new.esx");}catch(const std::runtime_error&) {refused=true;}
        check(refused,"Saving a new library never replaces an existing file");
        check(d.importWav({48000,1,std::vector<std::int16_t>(4800,1000)},"KICK",0)==0 && d.importWav({44100,2,std::vector<std::int16_t>(8820,-500)},"PAD",256)==256,"Import a mono and a stereo sample");
        check(d.setPatternSample(0,0,0) && d.setPatternStep(0,0,0,true),"Assign and play it in pattern A.01");
        d.saveCopy(folder/"filled.esx");
        auto filled=esx::Document::load(folder/"filled.esx");
        check(filled.samples().size()==2 && filled.warnings().empty() && filled.patterns()[0].assignments[0]==0 && filled.format()==esx::LibraryFormat::Esx1Sd,"The filled library saves and reloads with its samples");
        std::cout<<checks<<" new library checks passed\n";return 0;
    } catch(const std::exception& e) {std::cerr<<"After "<<checks<<" checks: "<<e.what()<<'\n';return 1;}
}
