#include "esx.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace esx {
double Sample::previewElapsed(double elapsed) const {
    const double duration=rangeSeconds();
    if(elapsed<duration) return std::max(0.,elapsed);
    if(auto offset=previewLoopStart()) {
        const double intro=double(*offset)/rate,repeat=duration-intro;
        return intro+std::fmod(elapsed-duration,repeat);
    }
    return duration;
}
void Document::captureRangeChange(Edit& change,std::optional<SampleRange> after) {
    auto before=ranges_.find(change.number);
    if(before!=ranges_.end()) change.beforeRange=before->second;
    change.afterRange=after; change.changesRange=true;
}
bool Document::setSampleRange(std::size_t index,std::uint32_t start,std::uint32_t end) {
    if(index>=samples_.size()) throw std::runtime_error("Campione non trovato.");
    const auto& sample=samples_[index];
    if(start>end || end>=sample.frames) throw std::runtime_error("I marker devono rispettare 0 <= Inizio <= Fine < lunghezza del campione.");
    if(start==sample.start && end==sample.end) return false;
    auto loop=sample.loop;
    if(loop) loop=*loop<sample.end?std::clamp(*loop,start,end):end;
    return commitRange(sample,SampleRange{start,end,loop});
}
bool Document::setSampleLoop(std::size_t index,std::uint32_t loop) {
    if(index>=samples_.size()) throw std::runtime_error("Campione non trovato.");
    const auto& sample=samples_[index];
    if(sample.channels!=1 || !sample.loop) throw std::runtime_error("Inizio loop è disponibile solo per i campioni mono.");
    if(sample.start>sample.end || sample.end>=sample.frames || loop<sample.start || loop>sample.end)
        throw std::runtime_error("Inizio loop deve essere compreso fra Inizio e Fine. Alla posizione Fine il loop è disattivato.");
    if(loop==*sample.loop) return false;
    return commitRange(sample,SampleRange{sample.start,sample.end,loop});
}
bool Document::commitRange(const Sample& sample,SampleRange range) {
    Edit edit{sample.number,names_.at(sample.number),names_.at(sample.number),{},{},false,false,{},{}};
    captureRangeChange(edit,range);
    history_.resize(historyPosition_); history_.push_back({{edit},{}}); ++historyPosition_;
    applyEdit(edit,true); rebuildSamples();
    return true;
}
std::vector<std::uint8_t> Document::previewWav(const Sample& sample) const {
    if(sample.start>sample.end || sample.end>=sample.frames) throw std::runtime_error("Punti inizio/fine fuori dall'audio: correggi i marker prima dell'ascolto.");
    WavAudio audio; audio.rate=sample.rate; audio.channels=sample.channels;
    audio.pcm.reserve((std::size_t(sample.end)-sample.start+1)*sample.channels);
    for(std::size_t frame=sample.start;frame<=sample.end;++frame)
        for(int ch=0;ch<sample.channels;++ch) audio.pcm.push_back(amplitude(sample,frame,ch));
    return audio.encodePreview(sample.level);
}
} // namespace esx
