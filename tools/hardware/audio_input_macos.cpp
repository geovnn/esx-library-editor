#include "audio_input.hpp"

#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <mach/mach_time.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <mutex>
#include <stdexcept>

namespace esx::hw {

namespace {

void require(OSStatus status, const char* what) {
    if (status != noErr) throw std::runtime_error(std::string(what) + " (CoreAudio " + std::to_string(status) + ").");
}

std::string text(CFStringRef s) {
    if (!s) return {};
    char buffer[512];
    const bool ok = CFStringGetCString(s, buffer, sizeof buffer, kCFStringEncodingUTF8);
    return ok ? buffer : "?";
}

std::string stringProperty(AudioObjectID id, AudioObjectPropertySelector selector) {
    AudioObjectPropertyAddress a{selector, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    CFStringRef s = nullptr;
    UInt32 size = sizeof s;
    if (AudioObjectGetPropertyData(id, &a, 0, nullptr, &size, &s) != noErr || !s) return {};
    auto out = text(s);
    CFRelease(s);
    return out;
}

int inputChannels(AudioObjectID id) {
    AudioObjectPropertyAddress a{kAudioDevicePropertyStreamConfiguration, kAudioObjectPropertyScopeInput, kAudioObjectPropertyElementMain};
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize(id, &a, 0, nullptr, &size) != noErr || size == 0) return 0;
    std::vector<std::uint8_t> buffer(size);
    auto* list = reinterpret_cast<AudioBufferList*>(buffer.data());
    if (AudioObjectGetPropertyData(id, &a, 0, nullptr, &size, list) != noErr) return 0;
    int n = 0;
    for (UInt32 i = 0; i < list->mNumberBuffers; ++i) n += int(list->mBuffers[i].mNumberChannels);
    return n;
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

const mach_timebase_info_data_t& timebase() {
    static const mach_timebase_info_data_t info = [] {
        mach_timebase_info_data_t i;
        mach_timebase_info(&i);
        return i;
    }();
    return info;
}

}  // namespace

std::vector<AudioDevice> audioInputs() {
    AudioObjectPropertyAddress a{kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
    UInt32 size = 0;
    require(AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &a, 0, nullptr, &size), "Elenco dei dispositivi audio non disponibile");
    std::vector<AudioObjectID> ids(size / sizeof(AudioObjectID));
    require(AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, nullptr, &size, ids.data()), "Elenco dei dispositivi audio non disponibile");
    std::vector<AudioDevice> out;
    for (auto id : ids) {
        const int inputs = inputChannels(id);
        if (inputs <= 0) continue;
        AudioObjectPropertyAddress r{kAudioDevicePropertyNominalSampleRate, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
        Float64 rate = 0;
        UInt32 rs = sizeof rate;
        AudioObjectGetPropertyData(id, &r, 0, nullptr, &rs, &rate);
        out.push_back({stringProperty(id, kAudioObjectPropertyName), stringProperty(id, kAudioDevicePropertyDeviceUID), inputs, rate});
    }
    return out;
}

std::uint64_t hostNow() { return mach_absolute_time(); }
double hostToSeconds(std::int64_t ticks) { return double(ticks) * timebase().numer / timebase().denom * 1e-9; }
std::int64_t secondsToHost(double seconds) { return std::int64_t(seconds * 1e9 * timebase().denom / timebase().numer); }

struct AudioRecorder::State {
    AudioDevice device;
    int channels = 2;
    AudioQueueRef queue = nullptr;
    std::atomic<bool> running{false};
    std::mutex mutex;
    std::vector<float> samples;
    std::uint64_t firstHost = 0;
    double nextSample = -1;
    int gaps = 0;

    static void input(void* self, AudioQueueRef q, AudioQueueBufferRef buffer, const AudioTimeStamp* time, UInt32, const AudioStreamPacketDescription*) {
        auto& s = *static_cast<State*>(self);
        const auto* data = static_cast<const float*>(buffer->mAudioData);
        const auto count = buffer->mAudioDataByteSize / sizeof(float);
        {
            std::lock_guard<std::mutex> lock(s.mutex);
            if (s.samples.empty() && count) {
                // Only a buffer with a host time can start the recording.
                if (time && (time->mFlags & kAudioTimeStampHostTimeValid)) s.firstHost = time->mHostTime;
            }
            if (s.firstHost) {
                if (time && (time->mFlags & kAudioTimeStampSampleTimeValid)) {
                    if (s.nextSample >= 0 && std::abs(time->mSampleTime - s.nextSample) > 0.5) ++s.gaps;
                    s.nextSample = time->mSampleTime + double(count / std::size_t(s.channels));
                }
                s.samples.insert(s.samples.end(), data, data + count);
            }
        }
        if (s.running) AudioQueueEnqueueBuffer(q, buffer, 0, nullptr);
    }
};

AudioRecorder::AudioRecorder(const std::string& wanted) : state_(std::make_unique<State>()) {
    std::vector<AudioDevice> exact, partial;
    for (const auto& d : audioInputs()) {
        if (d.name == wanted) exact.push_back(d);
        else if (lower(d.name).find(lower(wanted)) != std::string::npos) partial.push_back(d);
    }
    const auto& found = exact.empty() ? partial : exact;
    if (found.size() != 1) {
        std::string message = found.empty() ? "Nessun ingresso audio contiene \"" + wanted + "\"." : "Più ingressi audio contengono \"" + wanted + "\":";
        for (const auto& d : found) message += "\n  " + d.name;
        throw std::runtime_error(message + "\nUsa il comando audio-inputs per l'elenco.");
    }
    auto& s = *state_;
    s.device = found[0];
    s.channels = std::min(2, s.device.inputs);
    AudioStreamBasicDescription format{};
    format.mSampleRate = s.device.rate;
    format.mFormatID = kAudioFormatLinearPCM;
    format.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    format.mChannelsPerFrame = UInt32(s.channels);
    format.mBitsPerChannel = 32;
    format.mBytesPerFrame = format.mBytesPerPacket = UInt32(4 * s.channels);
    format.mFramesPerPacket = 1;
    require(AudioQueueNewInput(&format, State::input, &s, nullptr, kCFRunLoopCommonModes, 0, &s.queue), "Impossibile aprire l'ingresso audio");
    CFStringRef uid = CFStringCreateWithCString(nullptr, s.device.uid.c_str(), kCFStringEncodingUTF8);
    const auto status = AudioQueueSetProperty(s.queue, kAudioQueueProperty_CurrentDevice, &uid, sizeof uid);
    CFRelease(uid);
    if (status != noErr) {
        AudioQueueDispose(s.queue, true);
        require(status, "Impossibile scegliere il dispositivo audio");
    }
    const auto bytes = UInt32(1024 * format.mBytesPerFrame);
    for (int i = 0; i < 16; ++i) {
        AudioQueueBufferRef b = nullptr;
        require(AudioQueueAllocateBuffer(s.queue, bytes, &b), "Impossibile preparare i buffer audio");
        require(AudioQueueEnqueueBuffer(s.queue, b, 0, nullptr), "Impossibile preparare i buffer audio");
    }
}

AudioRecorder::~AudioRecorder() {
    if (state_->queue) {
        state_->running = false;
        AudioQueueStop(state_->queue, true);
        AudioQueueDispose(state_->queue, true);
    }
}

const AudioDevice& AudioRecorder::device() const { return state_->device; }
int AudioRecorder::channels() const { return state_->channels; }

void AudioRecorder::start() {
    state_->running = true;
    require(AudioQueueStart(state_->queue, nullptr), "Impossibile avviare la registrazione (permesso del microfono?)");
}

void AudioRecorder::stop() {
    state_->running = false;
    AudioQueueStop(state_->queue, true);
}

const std::vector<float>& AudioRecorder::samples() const { return state_->samples; }
std::uint64_t AudioRecorder::firstHostTime() const { return state_->firstHost; }
int AudioRecorder::gaps() const { return state_->gaps; }

}  // namespace esx::hw
