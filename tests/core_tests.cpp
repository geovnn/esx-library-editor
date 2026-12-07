#include "esx.hpp"
#include <algorithm>
#include <functional>
#include <iostream>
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
        std::cout << checks << " checks passed\n";
        return 0;
    } catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
