#include "audio.hpp"
#include "pattern_playback.hpp"
#include <atomic>
#import <AVFoundation/AVFoundation.h>

namespace {
struct PatternRuntime {
    esx::PatternRenderer renderer;
    std::atomic<std::uint64_t> frame{0};
    std::atomic<bool> ended{false};
    bool loop;
    PatternRuntime(esx::PatternPlayback data,bool repeat):renderer(std::move(data),repeat),loop(repeat) {}
};
}
struct PatternAudioPlayer::Impl {
    AVAudioEngine* engine=nil;
    AVAudioSourceNode* source=nil;
    std::shared_ptr<PatternRuntime> runtime;
};
PatternAudioPlayer::PatternAudioPlayer():impl_(std::make_unique<Impl>()) {}
PatternAudioPlayer::~PatternAudioPlayer() {stop();}
void PatternAudioPlayer::stop() {
    [impl_->engine stop];
    if(impl_->source) [impl_->engine detachNode:impl_->source];
    impl_->source=nil;impl_->engine=nil;impl_->runtime.reset();
}
bool PatternAudioPlayer::isPlaying() const {
    return impl_->runtime && impl_->engine.isRunning && !impl_->runtime->ended.load(std::memory_order_relaxed);
}
int PatternAudioPlayer::currentStep() const {
    if(!isPlaying()) return -1;
    const auto& rt=*impl_->runtime;
    return rt.renderer.data().stepAt(rt.frame.load(std::memory_order_relaxed),rt.loop);
}
bool PatternAudioPlayer::play(esx::PatternPlayback data,bool loop,std::string& error) {
    stop();
    @autoreleasepool {
        @try {
            const int rate=data.rate;
            auto runtime=std::make_shared<PatternRuntime>(std::move(data),loop);
            AVAudioFormat* format=[[AVAudioFormat alloc] initStandardFormatWithSampleRate:rate channels:2];
            impl_->engine=[[AVAudioEngine alloc] init];
            impl_->runtime=runtime;
            impl_->source=[[AVAudioSourceNode alloc] initWithFormat:format renderBlock:^OSStatus(BOOL* silence,const AudioTimeStamp*,AVAudioFrameCount count,AudioBufferList* buffers) {
                // Format is planar Float32 stereo. No locks, allocations, file
                // access or UI work in this callback; runtime is retained by it.
                if(buffers->mNumberBuffers!=2) { *silence=YES;return kAudio_ParamError; }
                runtime->renderer.render(static_cast<float*>(buffers->mBuffers[0].mData),static_cast<float*>(buffers->mBuffers[1].mData),count);
                runtime->frame.store(runtime->renderer.frame(),std::memory_order_relaxed);
                const bool ended=runtime->renderer.finished();
                runtime->ended.store(ended,std::memory_order_relaxed);*silence=NO;
                return noErr;
            }];
            [impl_->engine attachNode:impl_->source];
            [impl_->engine connect:impl_->source to:impl_->engine.mainMixerNode format:format];
            [impl_->engine prepare];
            NSError* problem=nil;
            if(![impl_->engine startAndReturnError:&problem]) {
                error=problem?problem.localizedDescription.UTF8String:"Impossibile avviare l'ascolto del pattern.";stop();return false;
            }
            return true;
        } @catch(NSException* exception) {
            error=exception.reason?exception.reason.UTF8String:"Impossibile inizializzare l'ascolto del pattern.";stop();return false;
        }
    }
}
