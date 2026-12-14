#include "waveform.hpp"
#include <iostream>
#include <stdexcept>

namespace {
int checks=0;
void check(bool value,const char* why) {++checks;if(!value) throw std::runtime_error(why);}
bool near(double a,double b) {return std::abs(a-b)<1e-7;}
void viewportTests() {
    esx::WaveformViewport v;
    check(v.full() && v.first()==0 && v.last()==0 && v.zoomFactor()==1,"Empty view must be finite and fitted");
    v.zoom(2);v.pan(100);check(v.roundedFrame(1)==0 && v.span()==0,"Empty navigation must remain safe");
    v.reset(1);v.zoom(100);v.pan(-10);
    check(v.first()==0 && v.last()==0 && v.roundedFrame(.5)==0,"Single-frame view must not divide by zero");
    v.reset(1001,true);check(v.full() && v.last()==1000,"Replacing a fitted one-frame view must fit the new audio");
    check(v.roundedFrame(0)==0 && v.roundedFrame(1)==1000,"Full view must include both PCM endpoints");
    v.zoom(4,.25);check(near(v.first(),187.5) && near(v.span(),250) && near(v.zoomFactor(),4),"Pointer zoom must preserve its anchored frame");
    check(near(v.frame(.25),250),"Frame beneath pointer must stay fixed when zooming");
    check(v.roundedFrame(.5)==313,"Pointer mapping must round to the nearest audio frame");
    check(near(v.fraction(250),.25) && near(v.frame(v.fraction(400)),400),"Visible frame and screen mappings must round-trip");
    check(v.roundedFrame(-10)==188 && v.roundedFrame(10)==438,"Dragging outside view must clamp to visible endpoints");
    v.pan(100);check(near(v.first(),287.5) && near(v.last(),537.5),"Panning must translate both endpoints without changing zoom");
    v.pan(1e9);check(near(v.last(),1000) && near(v.first(),750),"Right pan limit must stop at last frame");
    v.pan(-1e9);check(v.first()==0 && near(v.last(),250),"Left pan limit must stop at first frame");
    v.zoom(2,0);check(v.first()==0 && near(v.span(),125),"Left-edge zoom anchor must remain at zero");
    v.reveal(1000);check(v.last()==1000 && v.contains(1000),"An offscreen end marker must be revealable");
    const auto oldFirst=v.first();v.reveal(950);check(v.first()==oldFirst,"Revealing a visible marker must not move the view");
    v.reveal(400);check(near(v.frame(.5),400),"An offscreen marker must be centered away from sample boundaries");
    v.reset(1001,true);check(near(v.frame(.5),400) && near(v.span(),125),"Marker commits must preserve viewport state");
    v.reset(51,true);check(v.full() && v.first()==0 && v.last()==50,"Shorter replacement must clamp the old viewport safely");
    v.reset(1001);v.zoom(1e20,.5);check(v.span()==1 && near(v.zoomFactor(),1000),"Maximum zoom must expose adjacent single frames");
    check(v.roundedFrame(0)+1==v.roundedFrame(1),"Deep zoom must retain distinct adjacent frame positions");
    v.zoom(1e-20);check(v.full() && v.first()==0,"Zooming out must stop at the whole sample");
    v.zoom(0);v.zoom(-1);v.zoom(std::numeric_limits<double>::infinity());
    check(v.full() && std::isfinite(v.span()),"Invalid zoom factors must not damage the viewport");
    v.reset(12000001);bool valid=true;
    for(int i=0;i<200;++i) {
        const double anchor=(i%11)/10.,factor=i%3?1.8:.6;
        const double fixed=v.frame(anchor),nextSpan=std::clamp(v.span()/factor,1.,v.extent());
        const double expected=std::clamp(fixed-anchor*nextSpan,0.,v.extent()-nextSpan);
        v.zoom(factor,anchor);valid=valid && near(v.first(),expected) && v.first()>=0 && v.last()<=v.extent()+1e-7;
        v.pan((i%2?1:-1)*v.span()*.3);
    }
    check(valid,"Long-sample gesture sequences must preserve anchors and stay in bounds");
    v.fit();v.reset(8488,true);check(v.full() && v.last()==8487,"A fitted view must remain fitted after audio length changes");
    v.zoom(4);v.reset(0,true);check(v.full() && v.first()==0 && v.last()==0,"Clearing a zoomed view must remove all previous coordinates");
}
void peakTests() {
    esx::WaveformPeaks p;
    check(p.channels()==0 && p.frames()==0 && p.query(0,0,10).high==0,"Empty peak queries must be safe");
    std::vector<std::vector<std::int16_t>> pcm(2,std::vector<std::int16_t>(2071));
    for(int ch=0;ch<2;++ch) for(std::size_t i=0;i<pcm[ch].size();++i) pcm[ch][i]=std::int16_t((i*7919+ch*173)%65536-32768);
    pcm[0][63]=-32768;pcm[0][64]=32767;pcm[1][2070]=-32768;
    p.assign(2,2071,[&](std::size_t i,int ch){return pcm[ch][i];});
    check(p.channels()==2 && p.frames()==2071,"Peak cache must preserve stereo channel count and length");
    bool exact=true;
    for(int ch=0;ch<2;++ch) for(std::size_t a=0;a<2071;a+=13) for(std::size_t n:{1,2,63,64,65,129,511,2048,4000}) {
        const auto z=std::min<std::size_t>(2070,a+n-1);const auto got=p.query(ch,a,z);
        const auto bounds=std::minmax_element(pcm[ch].begin()+a,pcm[ch].begin()+z+1);
        exact=exact && got.low==*bounds.first && got.high==*bounds.second;
    }
    check(exact,"Multiresolution peaks must equal an independent scan for all queried ranges and tails");
    check(p.query(0,63,63).low==-32768 && p.query(0,63,63).high==-32768,"Single-frame zoom must exclude a neighboring positive transient");
    check(p.query(0,64,64).low==32767 && p.query(0,64,64).high==32767,"Single-frame zoom must exclude a neighboring negative transient");
    check(p.query(0,63,64).low==-32768 && p.query(0,63,64).high==32767,"A cache-block boundary must retain both extremes");
    check(p.query(1,2070,9999).low==-32768 && p.query(1,2070,9999).high==-32768,"Last partial block must be clamped without losing the last frame");
    check(p.query(0,20,10).high==0 && p.query(0,9999,10000).low==0,"Invalid ranges must not read past cached PCM");
    check(p.query(-1,0,1).low==0 && p.query(2,0,1).high==0,"Invalid channels must not alias valid audio");
    p.assign(1,1,[](std::size_t,int){return -1234;});
    check(p.channels()==1 && p.frames()==1 && p.query(0,0,0).low==-1234 && p.query(0,0,0).high==-1234,"Replacing stereo cache with one mono frame must remove old peaks");
    p.clear();check(p.frames()==0 && p.channels()==0,"Clear must release audio and cached levels");
    p.assign(1,0,[](std::size_t,int){return 1;});check(p.frames()==0 && p.channels()==0,"Zero-length audio must remain empty");
}
void markerStepTests() {
    check(esx::shiftedFrame(83765,1,0,308533)==83766,"Right arrow must move exactly one frame at any zoom");
    check(esx::shiftedFrame(83765,-1,0,308533)==83764,"Left arrow must move exactly one frame at any zoom");
    check(esx::shiftedFrame(181490,10,83765,308533)==181500 && esx::shiftedFrame(181490,-10,83765,308533)==181480,"Shift arrows must move ten frames");
    check(esx::shiftedFrame(0,-1,0,100)==0 && esx::shiftedFrame(100,10,0,100)==100,"Arrow limits must neither wrap nor exceed PCM");
    check(esx::shiftedFrame(50,-10,49,60)==49 && esx::shiftedFrame(50,100,49,60)==60,"Marker stepping must respect neighboring markers");
    check(esx::shiftedFrame(50,1,50,50)==50,"A one-frame selection must not allow markers to cross");
    check(esx::shiftedFrame(UINT32_MAX,10,0,UINT32_MAX)==UINT32_MAX,"Large frame coordinates must not overflow during nudges");
}
}
int main() {try {viewportTests();peakTests();markerStepTests();std::cout<<checks<<" waveform navigation checks passed\n";return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
