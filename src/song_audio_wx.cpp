#include "audio.hpp"
#include "song_playback.hpp"
#include <wx/sound.h>
#include <wx/filename.h>
#include <wx/ffile.h>
#include <wx/timer.h>
#include <wx/stopwatch.h>
#include <array>
#include <cmath>
// Portable fallback: one prerendered pass, then its cycle. The native macOS
// backend streams without this duration limit or a timer at the loop boundary.
namespace {
void header(wxFFile& file,std::uint32_t frames,int rate) {
    std::array<std::uint8_t,44> b{};
    const auto text=[&](int p,const char* s){std::copy_n(s,4,b.begin()+p);};
    const auto put=[&](int p,std::uint32_t v,int bytes){for(int i=0;i<bytes;++i) b[p+i]=static_cast<std::uint8_t>(v>>(8*i));};
    text(0,"RIFF");put(4,36+frames*4,4);text(8,"WAVE");text(12,"fmt ");put(16,16,4);put(20,1,2);put(22,2,2);
    put(24,rate,4);put(28,rate*4,4);put(32,4,2);put(34,16,2);text(36,"data");put(40,frames*4,4);
    if(file.Write(b.data(),b.size())!=b.size()) throw std::runtime_error("Impossibile scrivere l'anteprima Song.");
}
}
struct SongAudioPlayer::Impl : wxEvtHandler {
    std::unique_ptr<wxSound> sound,cycle;
    wxString path,cyclePath;
    wxStopWatch clock;
    wxTimer transition{this};
    esx::SongPlayback data;
    bool playing=false,loop=false;
    Impl() {Bind(wxEVT_TIMER,[this](wxTimerEvent&){if(cycle) playing=cycle->Play(wxSOUND_ASYNC|wxSOUND_LOOP);});}
};
SongAudioPlayer::SongAudioPlayer():impl_(std::make_unique<Impl>()) {}
SongAudioPlayer::~SongAudioPlayer() {stop();}
void SongAudioPlayer::stop() {
    impl_->transition.Stop();impl_->playing=false;
    if(impl_->sound || impl_->cycle) wxSound::Stop();impl_->sound.reset();impl_->cycle.reset();
    for(auto* path:{&impl_->path,&impl_->cyclePath}) if(!path->empty()) {wxRemoveFile(*path);path->clear();}
    impl_->data={};
}
bool SongAudioPlayer::isPlaying() const {return impl_->playing && (impl_->data.cycle>=0 || impl_->loop || impl_->clock.Time()*impl_->data.rate/1000.<impl_->data.frames);}
esx::SongPlayhead SongAudioPlayer::current() const {return isPlaying()?impl_->data.at(std::uint64_t(impl_->clock.Time())*impl_->data.rate/1000,impl_->loop):esx::SongPlayhead{};}
bool SongAudioPlayer::play(esx::SongPlayback data,bool loop,std::string& error) {
    stop();
    try {
        if(!(data.frames>0) || data.frames>600.*data.rate) throw std::runtime_error("L'anteprima Song su questo sistema supporta fino a 10 minuti per catena.");
        esx::SongRenderer renderer(data,loop);
        const auto frames=std::uint32_t(std::ceil(data.frames));
        const double start=data.cycle>=0?data.positions[data.cycle].start:0;
        const auto cycleStart=std::uint32_t(std::ceil(start));const bool repeat=data.cycle>=0 || loop;
        impl_->path=wxFileName::CreateTempFileName("electribe-song-");wxFFile file(impl_->path,"wb");
        if(!file.IsOpened()) throw std::runtime_error("Impossibile preparare la Song.");header(file,frames,data.rate);
        wxFFile cycle;
        if(repeat && cycleStart>0) {
            impl_->cyclePath=wxFileName::CreateTempFileName("electribe-song-loop-");
            if(!cycle.Open(impl_->cyclePath,"wb")) throw std::runtime_error("Impossibile preparare il loop Song.");header(cycle,frames-cycleStart,data.rate);
        }
        float left[1024],right[1024];std::array<std::uint8_t,4096> pcm{};
        for(std::uint32_t at=0;at<frames;at+=1024) {
            const auto count=std::min<std::uint32_t>(1024,frames-at);renderer.render(left,right,count);
            for(std::uint32_t i=0;i<count;++i) for(int ch=0;ch<2;++ch) {
                const auto value=static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround((ch?right[i]:left[i])*32767)));
                pcm[i*4+ch*2]=value&255;pcm[i*4+ch*2+1]=value>>8;
            }
            if(file.Write(pcm.data(),count*4)!=count*4) throw std::runtime_error("Impossibile scrivere la Song.");
            if(cycle.IsOpened() && at+count>cycleStart) {const auto skip=cycleStart>at?cycleStart-at:0;if(cycle.Write(pcm.data()+skip*4,(count-skip)*4)!=(count-skip)*4) throw std::runtime_error("Impossibile scrivere il loop Song.");}
        }
        file.Close();if(cycle.IsOpened()) cycle.Close();impl_->sound=std::make_unique<wxSound>();
        if(!impl_->sound->Create(impl_->path)) throw std::runtime_error("Il sistema non riesce a preparare la Song.");
        if(repeat && cycleStart>0) {impl_->cycle=std::make_unique<wxSound>();if(!impl_->cycle->Create(impl_->cyclePath)) throw std::runtime_error("Il sistema non riesce a preparare il loop Song.");}
        if(!impl_->sound->Play(wxSOUND_ASYNC|(repeat && cycleStart==0?wxSOUND_LOOP:0))) throw std::runtime_error("Il sistema non riesce a riprodurre la Song.");
        impl_->data=std::move(data);impl_->loop=loop;impl_->playing=true;impl_->clock.Start();
        if(impl_->cycle) impl_->transition.StartOnce(int(std::ceil(frames*1000./impl_->data.rate)));return true;
    } catch(const std::exception& e) {error=e.what();stop();return false;}
}
