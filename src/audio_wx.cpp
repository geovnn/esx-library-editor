#include "audio.hpp"
#include <wx/sound.h>
struct AudioPlayer::Impl { std::unique_ptr<wxSound> sound; };
AudioPlayer::AudioPlayer():impl_(std::make_unique<Impl>()) {}
AudioPlayer::~AudioPlayer() { stop(); }
void AudioPlayer::stop() {
    if(impl_->sound) { wxSound::Stop(); impl_->sound.reset(); }
}
bool AudioPlayer::play(const std::filesystem::path& path,std::string& error) {
    stop(); impl_->sound=std::make_unique<wxSound>();
    if(!impl_->sound->Create(wxString::FromUTF8(path.u8string())) || !impl_->sound->Play(wxSOUND_ASYNC)) {
        error="Il sistema non riesce a riprodurre questo campione."; stop(); return false;
    }
    return true;
}
