#include "audio.hpp"
#include "song_playback.hpp"
#include <atomic>
#import <AVFoundation/AVFoundation.h>
namespace {
std::uint64_t packed(esx::SongPlayhead p) {return std::uint64_t(p.song)<<23|std::uint64_t(p.position)<<15|std::uint64_t(p.pattern)<<7|std::uint64_t(p.step);}
struct SongRuntime {
    esx::SongRenderer renderer;
    std::atomic<std::uint64_t> cursor{0};
    std::atomic<bool> ended{false};
    SongRuntime(esx::SongPlayback data,bool loop):renderer(std::move(data),loop) {cursor.store(packed(renderer.cursor()));}
};
}
struct SongAudioPlayer::Impl {
    AVAudioEngine* engine=nil;
    AVAudioSourceNode* source=nil;
    std::shared_ptr<SongRuntime> runtime;
};
SongAudioPlayer::SongAudioPlayer():impl_(std::make_unique<Impl>()) {}
SongAudioPlayer::~SongAudioPlayer() {stop();}
void SongAudioPlayer::stop() {
    [impl_->engine stop];
    if(impl_->source) [impl_->engine detachNode:impl_->source];
    impl_->source=nil;impl_->engine=nil;impl_->runtime.reset();
}
bool SongAudioPlayer::isPlaying() const {return impl_->runtime && impl_->engine.isRunning && !impl_->runtime->ended.load(std::memory_order_relaxed);}
esx::SongPlayhead SongAudioPlayer::current() const {
    if(!isPlaying()) return {};
    const auto value=impl_->runtime->cursor.load(std::memory_order_relaxed);
    return {int((value>>23)&63),int((value>>15)&255),int((value>>7)&255),int(value&127)};
}
bool SongAudioPlayer::play(esx::SongPlayback data,bool loop,std::string& error) {
    stop();const int rate=data.rate;
    try {
        auto runtime=std::make_shared<SongRuntime>(std::move(data),loop);
        @autoreleasepool { @try {
            AVAudioFormat* format=[[AVAudioFormat alloc] initStandardFormatWithSampleRate:rate channels:2];
            impl_->engine=[[AVAudioEngine alloc] init];impl_->runtime=runtime;
            impl_->source=[[AVAudioSourceNode alloc] initWithFormat:format renderBlock:^OSStatus(BOOL* silence,const AudioTimeStamp*,AVAudioFrameCount count,AudioBufferList* buffers) {
                if(buffers->mNumberBuffers!=2) {*silence=YES;return kAudio_ParamError;}
                runtime->renderer.render(static_cast<float*>(buffers->mBuffers[0].mData),static_cast<float*>(buffers->mBuffers[1].mData),count);
                const bool ended=runtime->renderer.finished();
                if(!ended) runtime->cursor.store(packed(runtime->renderer.cursor()),std::memory_order_relaxed);
                runtime->ended.store(ended,std::memory_order_relaxed);*silence=NO;return noErr;
            }];
            [impl_->engine attachNode:impl_->source];[impl_->engine connect:impl_->source to:impl_->engine.mainMixerNode format:format];
            [impl_->engine prepare];NSError* problem=nil;
            if(![impl_->engine startAndReturnError:&problem]) {error=problem?problem.localizedDescription.UTF8String:"Impossibile avviare la Song.";stop();return false;}
            return true;
        } @catch(NSException* exception) {error=exception.reason?exception.reason.UTF8String:"Impossibile inizializzare il playback Song.";stop();return false;} }
    } catch(const std::exception& e) {error=e.what();stop();return false;}
}
