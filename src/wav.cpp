#include "wav.hpp"
#include <cmath>
#include "esx.hpp"
#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace esx {
std::vector<std::uint8_t> WavAudio::encodePreview(int playLevel) const {
    if(playLevel==1) return encode();
    auto preview=*this;
    const double gain=std::pow(10.,-12./20.);
    for(auto& value:preview.pcm) {
        const auto amplified=std::lround(double(value)*gain);
        value=static_cast<std::int16_t>(std::clamp(amplified,-32768L,32767L));
    }
    return preview.encode();
}
namespace {
constexpr std::size_t maxWavFileBytes=maxAudioBytes+1024*1024;
struct Reader {
    const std::vector<std::uint8_t>& b;
    void need(std::size_t p,std::size_t n) const {
        if(p>b.size() || n>b.size()-p) throw std::runtime_error("File WAV troncato.");
    }
    bool tag(std::size_t p,const char* s) const { need(p,4); return std::equal(s,s+4,b.begin()+p); }
    std::uint16_t u16(std::size_t p) const { need(p,2); return b[p]|(std::uint16_t(b[p+1])<<8); }
    std::uint32_t u32(std::size_t p) const { return u16(p)|(std::uint32_t(u16(p+2))<<16); }
};
}
void WavAudio::validate() const {
    if(channels!=1 && channels!=2) throw std::runtime_error("The WAV must be mono or stereo.");
    if(rate<8000 || rate>96000) throw std::runtime_error("The WAV sample rate must be between 8000 and 96000 Hz.");
    if(pcm.empty() || pcm.size()%channels) throw std::runtime_error("The WAV contains no complete audio frames.");
    if(pcm.size()>maxAudioBytes/2) throw std::runtime_error("The WAV exceeds the ESX-1 sample memory.");
}
std::vector<std::uint8_t> WavAudio::encode() const {
    validate();
    std::vector<std::uint8_t> bytes(44+pcm.size()*2,0);
    auto le16=[&](std::size_t p,std::uint16_t v){bytes[p]=v&255;bytes[p+1]=v>>8;};
    auto le32=[&](std::size_t p,std::uint32_t v){le16(p,v&65535);le16(p+2,v>>16);};
    auto tag=[&](std::size_t p,const char* s){std::copy_n(s,4,bytes.begin()+p);};
    tag(0,"RIFF");le32(4,bytes.size()-8);tag(8,"WAVE");tag(12,"fmt ");le32(16,16);
    le16(20,1);le16(22,channels);le32(24,rate);le32(28,rate*channels*2);le16(32,channels*2);le16(34,16);
    tag(36,"data");le32(40,pcm.size()*2);
    for(std::size_t i=0;i<pcm.size();++i) le16(44+i*2,static_cast<std::uint16_t>(pcm[i]));
    return bytes;
}
WavAudio WavAudio::load(const std::filesystem::path& path) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if(!in) throw std::runtime_error("Cannot open the WAV for reading.");
    auto size=in.tellg();
    if(size<12 || size>std::streamoff(maxWavFileBytes)) throw std::runtime_error("Invalid WAV size or above the import limit.");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size)); in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(bytes.data()),size)) throw std::runtime_error("Incomplete WAV read.");
    return parse(bytes);
}
WavAudio WavAudio::parse(const std::vector<std::uint8_t>& bytes) {
    Reader r{bytes};
    if(bytes.size()>maxWavFileBytes || !r.tag(0,"RIFF") || !r.tag(8,"WAVE")) throw std::runtime_error("The file is not a supported RIFF WAV.");
    auto end=std::uint64_t(r.u32(4))+8;
    if(end<12 || end>bytes.size()) throw std::runtime_error("Invalid RIFF size or truncated WAV file.");
    WavAudio audio;
    bool fmtFound=false,dataFound=false;
    std::size_t dataOffset=0,dataSize=0;
    for(std::size_t p=12;p<end;) {
        if(end-p<8) throw std::runtime_error("Incomplete WAV chunk header.");
        auto size=r.u32(p+4); auto content=p+8;
        if(size>end-content || std::uint64_t(size)+(size&1)>end-content) throw std::runtime_error("Truncated WAV chunk or missing padding.");
        if(r.tag(p,"fmt ")) {
            if(fmtFound || size<16) throw std::runtime_error("Invalid WAV format chunk.");
            fmtFound=true;
            if(r.u16(content)!=1 || r.u16(content+14)!=16) throw std::runtime_error("Import a 16-bit PCM WAV; float, compressed WAVs and other bit depths are not supported yet.");
            audio.channels=r.u16(content+2); audio.rate=r.u32(content+4);
            if(audio.channels!=1 && audio.channels!=2) throw std::runtime_error("The WAV must be mono or stereo.");
            if(audio.rate<8000 || audio.rate>96000) throw std::runtime_error("The WAV sample rate must be between 8000 and 96000 Hz.");
            if(r.u16(content+12)!=audio.channels*2 || r.u32(content+8)!=audio.rate*audio.channels*2)
                throw std::runtime_error("Invalid WAV block alignment or byte rate.");
        } else if(r.tag(p,"data")) {
            if(dataFound) throw std::runtime_error("WAVs with more than one audio chunk are not supported.");
            dataFound=true; dataOffset=content; dataSize=size;
        }
        p=content+size+(size&1);
    }
    if(!fmtFound || !dataFound || !dataSize || dataSize%(audio.channels*2)) throw std::runtime_error("The WAV does not contain a complete format and audio frames.");
    if(dataSize>maxAudioBytes) throw std::runtime_error("The WAV exceeds the ESX-1 sample memory.");
    audio.pcm.reserve(dataSize/2);
    for(std::size_t p=dataOffset;p<dataOffset+dataSize;p+=2) {
        auto v=r.u16(p); audio.pcm.push_back(static_cast<std::int16_t>(v<=32767?int(v):int(v)-65536));
    }
    audio.validate(); return audio;
}
}
