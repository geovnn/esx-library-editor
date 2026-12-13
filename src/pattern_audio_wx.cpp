#include "audio.hpp"
#include "pattern_playback.hpp"
#include <wx/filename.h>
#include <wx/ffile.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
// Portable preview fallback: render one cycle with the same core. Native
// streaming is currently implemented on macOS only.
struct PatternAudioPlayer::Impl {
    AudioPlayer player;
    esx::PatternPlayback data;
    wxString path;
    bool loop=false;
};
PatternAudioPlayer::PatternAudioPlayer():impl_(std::make_unique<Impl>()) {}
PatternAudioPlayer::~PatternAudioPlayer() {stop();}
void PatternAudioPlayer::stop() {impl_->player.stop();if(!impl_->path.empty()) {wxRemoveFile(impl_->path);impl_->path.clear();}}
bool PatternAudioPlayer::isPlaying() const {return impl_->player.isPlaying() && (impl_->loop || impl_->player.elapsedSeconds()*impl_->data.rate<impl_->data.cycleFrames);}
int PatternAudioPlayer::currentStep() const {return isPlaying()?impl_->data.stepAt(std::uint64_t(impl_->player.elapsedSeconds()*impl_->data.rate),impl_->loop):-1;}
const esx::PatternPlayback* PatternAudioPlayer::current() const {return impl_->player.isPlaying()?&impl_->data:nullptr;}
// The prerendered fallback can't swap data in a running stream: it renders
// the new cycle and starts again from the top.
bool PatternAudioPlayer::update(esx::PatternPlayback data,std::string& error) {
    if(!isPlaying()) {error="Nessun pattern in ascolto.";return false;}
    return play(std::move(data),impl_->loop,error);
}
bool PatternAudioPlayer::play(esx::PatternPlayback data,bool loop,std::string& error) {
    stop();
    try {
        impl_->data=std::move(data);impl_->loop=loop;
        esx::PatternRenderer renderer(impl_->data,false);
        esx::WavAudio wav;wav.rate=impl_->data.rate;wav.channels=2;
        const auto frames=std::size_t(std::ceil(impl_->data.cycleFrames));wav.pcm.reserve(frames*2);
        float left[1024],right[1024];
        for(std::size_t pos=0;pos<frames;pos+=1024) {
            const auto count=std::min<std::size_t>(1024,frames-pos);renderer.render(left,right,count);
            for(std::size_t i=0;i<count;++i) {wav.pcm.push_back(std::int16_t(std::lround(left[i]*32767)));wav.pcm.push_back(std::int16_t(std::lround(right[i]*32767)));}
        }
        auto bytes=wav.encode();impl_->path=wxFileName::CreateTempFileName("electribe-pattern-");
        wxFFile file(impl_->path,"wb");
        if(!file.IsOpened() || file.Write(bytes.data(),bytes.size())!=bytes.size()) throw std::runtime_error("Impossibile preparare il pattern.");
        file.Close();
        if(!impl_->player.play(std::filesystem::u8path(impl_->path.utf8_string()),error,loop?std::optional<std::uint32_t>{0}:std::nullopt)) {stop();return false;}
        return true;
    } catch(const std::exception& e) {error=e.what();stop();return false;}
}
