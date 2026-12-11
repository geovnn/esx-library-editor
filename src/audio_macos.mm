#include "audio.hpp"
#import <AVFoundation/AVFoundation.h>

// AVAudioPlayer supports long samples and immediate stop. The wxSound macOS
// implementation uses system alert sounds and doesn't offer those guarantees.
struct AudioPlayer::Impl {
    AVAudioPlayer* player=nil;
    AVAudioEngine* engine=nil;
    AVAudioPlayerNode* node=nil;
};
AudioPlayer::AudioPlayer():impl_(std::make_unique<Impl>()) {}
AudioPlayer::~AudioPlayer() { stop(); }
void AudioPlayer::stop() {
    [impl_->player stop]; impl_->player=nil;
    [impl_->node stop]; [impl_->engine stop];
    impl_->node=nil; impl_->engine=nil;
}
bool AudioPlayer::isPlaying() const {
    return impl_->node?(impl_->node.isPlaying && impl_->engine.isRunning):impl_->player.isPlaying;
}
double AudioPlayer::elapsedSeconds() const {
    if(!impl_->node) return impl_->player.currentTime;
    AVAudioTime* rendered=impl_->node.lastRenderTime;
    AVAudioTime* time=rendered?[impl_->node playerTimeForNodeTime:rendered]:nil;
    return time && time.sampleRate>0?double(time.sampleTime)/time.sampleRate:0;
}
bool AudioPlayer::play(const std::filesystem::path& path,std::string& error,std::optional<std::uint32_t> loopStartFrame) {
    stop();
    @autoreleasepool {
      @try {
        auto utf8=path.u8string();
        NSString* filename=[NSString stringWithUTF8String:utf8.c_str()];
        NSError* problem=nil;
        if(loopStartFrame) {
            // Schedule the intro once, followed by a native repeating PCM buffer.
            // Both are queued before playback; the UI timer never restarts audio.
            AVAudioFile* file=[[AVAudioFile alloc] initForReading:[NSURL fileURLWithPath:filename] error:&problem];
            if(!file || file.length<=*loopStartFrame || file.length>UINT32_MAX) {
                error=problem?problem.localizedDescription.UTF8String:"Intervallo del loop non valido."; return false;
            }
            AVAudioPCMBuffer* intro=nil;
            if(*loopStartFrame) {
                intro=[[AVAudioPCMBuffer alloc] initWithPCMFormat:file.processingFormat frameCapacity:*loopStartFrame];
                if(!intro || ![file readIntoBuffer:intro frameCount:*loopStartFrame error:&problem] || intro.frameLength!=*loopStartFrame) {
                    error=problem?problem.localizedDescription.UTF8String:"Impossibile preparare l'inizio del campione."; return false;
                }
            }
            auto count=static_cast<AVAudioFrameCount>(file.length-*loopStartFrame);
            AVAudioPCMBuffer* loop=[[AVAudioPCMBuffer alloc] initWithPCMFormat:file.processingFormat frameCapacity:count];
            if(!loop || ![file readIntoBuffer:loop frameCount:count error:&problem] || loop.frameLength!=count) {
                error=problem?problem.localizedDescription.UTF8String:"Impossibile preparare l'audio del loop."; return false;
            }
            impl_->engine=[[AVAudioEngine alloc] init]; impl_->node=[[AVAudioPlayerNode alloc] init];
            [impl_->engine attachNode:impl_->node];
            [impl_->engine connect:impl_->node to:impl_->engine.mainMixerNode format:file.processingFormat];
            if(intro) [impl_->node scheduleBuffer:intro completionHandler:nil];
            [impl_->node scheduleBuffer:loop atTime:nil options:AVAudioPlayerNodeBufferLoops completionHandler:nil];
            [impl_->engine prepare];
            if(![impl_->engine startAndReturnError:&problem]) {
                error=problem?problem.localizedDescription.UTF8String:"Impossibile avviare il player del loop."; stop(); return false;
            }
            [impl_->node play]; return true;
        }
        impl_->player=[[AVAudioPlayer alloc] initWithContentsOfURL:[NSURL fileURLWithPath:filename] error:&problem];
        if(!impl_->player || ![impl_->player prepareToPlay] || ![impl_->player play]) {
            error=problem ? problem.localizedDescription.UTF8String : "Impossibile avviare l'audio sul dispositivo di uscita.";
            stop(); return false;
        }
      } @catch(NSException* exception) {
          error=exception.reason?exception.reason.UTF8String:"Impossibile inizializzare il motore audio macOS.";
          stop(); return false;
      }
    }
    return true;
}
