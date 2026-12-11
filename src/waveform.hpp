#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace esx {
// Continuous frame coordinates, including both endpoints. Navigation is view
// state only; it never changes the sample's markers or playback range.
class WaveformViewport {
    std::uint32_t frames_=0;
    double first_=0,span_=0;
public:
    double extent() const {return frames_>1?double(frames_-1):0.;}
    double first() const {return first_;}
    double last() const {return first_+span_;}
    double span() const {return span_;}
    double zoomFactor() const {return span_>0?extent()/span_:1.;}
    bool full() const {return span_>=extent();}
    void reset(std::uint32_t frames,bool preserve=false) {
        const bool wasFull=full();
        frames_=frames;
        if(!preserve || wasFull || !extent()) fit();
        else {span_=std::clamp(span_,1.,extent());pan(0);}
    }
    void fit() {first_=0;span_=extent();}
    double fraction(double frame) const {return span_>0?(frame-first_)/span_:0.;}
    double frame(double fraction) const {return first_+std::clamp(fraction,0.,1.)*span_;}
    std::uint32_t roundedFrame(double fraction) const {return static_cast<std::uint32_t>(std::llround(frame(fraction)));}
    bool contains(double frame) const {return frame>=first_ && frame<=last();}
    void zoom(double factor,double anchor=.5) {
        if(!extent() || !std::isfinite(factor) || factor<=0) return;
        anchor=std::clamp(anchor,0.,1.);
        const auto fixed=frame(anchor);
        span_=std::clamp(span_/factor,1.,extent());
        first_=fixed-anchor*span_;pan(0);
    }
    void pan(double delta) {first_=std::clamp(first_+delta,0.,std::max(0.,extent()-span_));}
    void reveal(double frame) {if(!contains(frame)) {first_=frame-span_/2;pan(0);}}
};

inline std::uint32_t shiftedFrame(std::uint32_t frame,std::int64_t delta,std::uint32_t low,std::uint32_t high) {
    return static_cast<std::uint32_t>(std::clamp(std::int64_t(frame)+delta,std::int64_t(low),std::int64_t(high)));
}

// Keep exact PCM for close views and a small min/max pyramid for wide views.
// A query includes only the requested frames: neighboring transients must not
// leak into a zoomed pixel, even at cache-block boundaries.
class WaveformPeaks {
public:
    struct Peak {std::int16_t low=32767,high=-32768;};
private:
    static constexpr std::size_t blockSize=64;
    std::vector<std::vector<std::int16_t>> pcm_;
    std::vector<std::vector<std::vector<Peak>>> levels_;
    static void merge(Peak& into,Peak value) {into.low=std::min(into.low,value.low);into.high=std::max(into.high,value.high);}
public:
    void clear() {pcm_.clear();levels_.clear();}
    int channels() const {return static_cast<int>(pcm_.size());}
    std::size_t frames() const {return pcm_.empty()?0:pcm_[0].size();}
    template<class Read> void assign(int channels,std::size_t frames,Read read) {
        clear();if(channels<=0 || !frames) return;
        pcm_.assign(channels,std::vector<std::int16_t>(frames));levels_.resize(channels);
        for(int ch=0;ch<channels;++ch) {
            auto& levels=levels_[ch];levels.emplace_back((frames+blockSize-1)/blockSize);
            for(std::size_t i=0;i<frames;++i) {
                const auto value=static_cast<std::int16_t>(read(i,ch));pcm_[ch][i]=value;
                merge(levels[0][i/blockSize],{value,value});
            }
            while(levels.back().size()>1) {
                const auto count=levels.back().size();std::vector<Peak> next((count+1)/2);
                for(std::size_t i=0;i<count;++i) merge(next[i/2],levels.back()[i]);
                levels.push_back(std::move(next));
            }
        }
    }
    Peak query(int channel,std::size_t first,std::size_t last) const {
        if(channel<0 || channel>=channels() || first>last || first>=frames()) return {0,0};
        const auto end=std::min(last,frames()-1)+1;Peak result;
        auto value=[&](std::size_t i){const auto v=pcm_[channel][i];merge(result,{v,v});};
        while(first<end && first%blockSize) value(first++);
        while(end-first>=blockSize) {
            std::size_t level=0,block=first/blockSize,length=blockSize;
            while(level+1<levels_[channel].size() && block%2==0 && length*2<=end-first) {++level;block/=2;length*=2;}
            merge(result,levels_[channel][level][block]);first+=length;
        }
        while(first<end) value(first++);
        return result;
    }
};
} // namespace esx
