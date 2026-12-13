#include "audio.hpp"
#include "pattern_playback.hpp"
#include <atomic>
#import <AVFoundation/AVFoundation.h>

namespace {
struct PatternRuntime {
    esx::PatternRenderer renderer;
    std::atomic<std::uint64_t> frame{0};
    std::atomic<int> step{0};
    std::atomic<bool> ended{false};
    // Mailbox to the audio thread: pending holds data to swap in; the
    // callback leaves the data it retires in retired, which the UI thread
    // frees. The callback takes pending only once retired is empty, so it
    // never frees memory itself.
    std::atomic<esx::PatternPlayback*> pending{nullptr},retired{nullptr};
    explicit PatternRuntime(esx::PatternPlayback data,bool repeat):renderer(std::move(data),repeat) {}
    ~PatternRuntime() {delete pending.load();delete retired.load();}
};
}
struct PatternAudioPlayer::Impl {
    AVAudioEngine* engine=nil;
    AVAudioSourceNode* source=nil;
    std::shared_ptr<PatternRuntime> runtime;
    std::optional<esx::PatternPlayback> posted;
    int rate=0;
    void collect() {if(runtime) delete runtime->retired.exchange(nullptr,std::memory_order_acq_rel);}
};
PatternAudioPlayer::PatternAudioPlayer():impl_(std::make_unique<Impl>()) {}
PatternAudioPlayer::~PatternAudioPlayer() {stop();}
void PatternAudioPlayer::stop() {
    [impl_->engine stop];
    if(impl_->source) [impl_->engine detachNode:impl_->source];
    impl_->source=nil;impl_->engine=nil;impl_->runtime.reset();impl_->posted.reset();
}
bool PatternAudioPlayer::isPlaying() const {
    return impl_->runtime && impl_->engine.isRunning && !impl_->runtime->ended.load(std::memory_order_relaxed);
}
int PatternAudioPlayer::currentStep() const {
    impl_->collect();
    if(!isPlaying()) return -1;
    return impl_->runtime->step.load(std::memory_order_relaxed);
}
const esx::PatternPlayback* PatternAudioPlayer::current() const {return impl_->posted?&*impl_->posted:nullptr;}
bool PatternAudioPlayer::update(esx::PatternPlayback data,std::string& error) {
    if(!isPlaying()) {error="Nessun pattern in ascolto.";return false;}
    try {
        esx::PatternRenderer::validate(data);
        if(data.rate!=impl_->rate) throw std::runtime_error("Frequenza del playback cambiata durante l'ascolto.");
        impl_->collect();
        impl_->posted=data;
        auto next=std::make_unique<esx::PatternPlayback>(std::move(data));
        // An update the callback hasn't taken yet is simply superseded.
        delete impl_->runtime->pending.exchange(next.release(),std::memory_order_acq_rel);
        return true;
    } catch(const std::exception& e) {error=e.what();return false;}
}
bool PatternAudioPlayer::play(esx::PatternPlayback data,bool loop,std::string& error) {
    stop();
    const int rate=data.rate;
    std::shared_ptr<PatternRuntime> runtime;
    try {
        impl_->posted=data;impl_->rate=rate;
        runtime=std::make_shared<PatternRuntime>(std::move(data),loop);
    } catch(const std::exception& e) {error=e.what();stop();return false;}
    @autoreleasepool {
        @try {
            AVAudioFormat* format=[[AVAudioFormat alloc] initStandardFormatWithSampleRate:rate channels:2];
            impl_->engine=[[AVAudioEngine alloc] init];
            impl_->runtime=runtime;
            impl_->source=[[AVAudioSourceNode alloc] initWithFormat:format renderBlock:^OSStatus(BOOL* silence,const AudioTimeStamp*,AVAudioFrameCount count,AudioBufferList* buffers) {
                // Format is planar Float32 stereo. No locks, allocations, file
                // access or UI work in this callback; runtime is retained by it.
                if(buffers->mNumberBuffers!=2) { *silence=YES;return kAudio_ParamError; }
                if(!runtime->retired.load(std::memory_order_acquire))
                    if(auto* next=runtime->pending.exchange(nullptr,std::memory_order_acq_rel)) {
                        runtime->renderer.replace(*next);
                        runtime->retired.store(next,std::memory_order_release);
                    }
                runtime->renderer.render(static_cast<float*>(buffers->mBuffers[0].mData),static_cast<float*>(buffers->mBuffers[1].mData),count);
                runtime->frame.store(runtime->renderer.frame(),std::memory_order_relaxed);
                runtime->step.store(runtime->renderer.step(),std::memory_order_relaxed);
                runtime->ended.store(runtime->renderer.finished(),std::memory_order_relaxed);*silence=NO;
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
