#include "esx.hpp"
#include <stdexcept>

namespace esx {
void Document::captureParameterChange(Edit& change,std::optional<SampleParameters> after) {
    auto before=parameters_.find(change.number);
    if(before!=parameters_.end()) change.beforeParameters=before->second;
    change.afterParameters=after; change.changesParameters=true;
}
bool Document::commitParameters(const Sample& sample,SampleParameters parameters) {
    Edit edit{sample.number,names_.at(sample.number),names_.at(sample.number),{},{},false,false,{},{}};
    captureParameterChange(edit,parameters);
    history_.resize(historyPosition_); history_.push_back({{edit},{}}); ++historyPosition_;
    applyEdit(edit,true); rebuildSamples(); return true;
}
bool Document::setSampleStretch(std::size_t index,int steps) {
    if(index>=samples_.size()) throw std::runtime_error("Campione non trovato.");
    if(steps<0 || steps>128) throw std::runtime_error("Stretch step deve essere Off oppure un valore da 1 a 128.");
    const auto& sample=samples_[index]; const auto raw=static_cast<std::uint8_t>(steps==0?255:steps-1);
    if(sample.stretch==raw) return false;
    auto existing=parameters_.find(sample.number);
    auto next=existing==parameters_.end()?SampleParameters{}:existing->second;
    next.stretch=raw; return commitParameters(sample,next);
}
bool Document::setSamplePlayLevel(std::size_t index,int decibels) {
    if(index>=samples_.size()) throw std::runtime_error("Campione non trovato.");
    if(decibels!=0 && decibels!=12) throw std::runtime_error("Play level deve essere 0 dB oppure +12 dB.");
    const auto& sample=samples_[index]; const auto raw=static_cast<std::uint8_t>(decibels==12?1:0);
    if(sample.level==raw) return false;
    auto existing=parameters_.find(sample.number);
    auto next=existing==parameters_.end()?SampleParameters{}:existing->second;
    next.level=raw; return commitParameters(sample,next);
}
} // namespace esx
