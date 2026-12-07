#include "audio.hpp"
#import <AVFoundation/AVFoundation.h>

// AVAudioPlayer supports long samples and immediate stop. The wxSound macOS
// implementation uses system alert sounds and doesn't offer those guarantees.
struct AudioPlayer::Impl { AVAudioPlayer* player=nil; };
AudioPlayer::AudioPlayer():impl_(std::make_unique<Impl>()) {}
AudioPlayer::~AudioPlayer() { stop(); }
void AudioPlayer::stop() {
    [impl_->player stop]; impl_->player=nil;
}
bool AudioPlayer::play(const std::filesystem::path& path,std::string& error) {
    stop();
    @autoreleasepool {
        auto utf8=path.u8string();
        NSString* filename=[NSString stringWithUTF8String:utf8.c_str()];
        NSError* problem=nil;
        impl_->player=[[AVAudioPlayer alloc] initWithContentsOfURL:[NSURL fileURLWithPath:filename] error:&problem];
        if(!impl_->player || ![impl_->player prepareToPlay] || ![impl_->player play]) {
            error=problem ? problem.localizedDescription.UTF8String : "Impossibile avviare l'audio sul dispositivo di uscita.";
            stop(); return false;
        }
    }
    return true;
}
