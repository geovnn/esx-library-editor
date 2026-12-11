#include "audio.hpp"
#include "wav.hpp"
#include <wx/sound.h>
#include <wx/timer.h>
#include <wx/stopwatch.h>
#include <cmath>
#include <algorithm>
#include <stdexcept>
struct AudioPlayer::Impl : wxEvtHandler {
    std::unique_ptr<wxSound> sound,loop;
    std::vector<std::uint8_t> loopBytes;
    wxTimer transition{this};
    wxStopWatch clock;
    bool playing=false;
    Impl() {Bind(wxEVT_TIMER,[this](wxTimerEvent&){
        if(loop) playing=loop->Play(wxSOUND_ASYNC|wxSOUND_LOOP);
    });}
};
AudioPlayer::AudioPlayer():impl_(std::make_unique<Impl>()) {}
AudioPlayer::~AudioPlayer() { stop(); }
void AudioPlayer::stop() {
    impl_->transition.Stop(); impl_->playing=false;
    if(impl_->sound || impl_->loop) wxSound::Stop();
    impl_->sound.reset(); impl_->loop.reset(); impl_->loopBytes.clear();
}
bool AudioPlayer::isPlaying() const {return impl_->playing;}
double AudioPlayer::elapsedSeconds() const {return impl_->playing?impl_->clock.Time()/1000.:0;}
bool AudioPlayer::play(const std::filesystem::path& path,std::string& error,std::optional<std::uint32_t> loopStartFrame) {
    stop(); impl_->sound=std::make_unique<wxSound>();
    try {
        int flags=wxSOUND_ASYNC; int transitionMs=0;
        if(loopStartFrame) {
            auto audio=esx::WavAudio::load(path);
            if(*loopStartFrame>=audio.frames()) throw std::runtime_error("Intervallo del loop non valido.");
            if(*loopStartFrame==0) flags|=wxSOUND_LOOP;
            else {
                transitionMs=std::max(1,int(std::ceil(audio.frames()*1000./audio.rate)));
                audio.pcm.erase(audio.pcm.begin(),audio.pcm.begin()+std::size_t(*loopStartFrame)*audio.channels);
                impl_->loopBytes=audio.encode(); impl_->loop=std::make_unique<wxSound>();
                if(!impl_->loop->Create(impl_->loopBytes.size(),impl_->loopBytes.data()))
                    throw std::runtime_error("Il sistema non riesce a preparare il loop.");
            }
        }
        if(!impl_->sound->Create(wxString::FromUTF8(path.u8string())) || !impl_->sound->Play(flags))
            throw std::runtime_error("Il sistema non riesce a riprodurre questo campione.");
        impl_->playing=true; impl_->clock.Start();
        if(transitionMs) impl_->transition.StartOnce(transitionMs);
        return true;
    } catch(const std::exception& e) {
        error=e.what(); stop(); return false;
    }
}
