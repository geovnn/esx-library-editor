#include "audio.hpp"
#include "pattern_playback.hpp"
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <thread>
namespace {
void check(bool value,const char* why) {if(!value) throw std::runtime_error(why);}
esx::PatternPlayback preview() {
    esx::PatternPlayback data;data.rate=48000;data.stepFrames=2400;data.cycleFrames=9600;data.lastStep=4;
    auto pcm=std::make_shared<esx::WavAudio>();pcm->rate=48000;
    for(int i=0;i<2400;++i) pcm->pcm.push_back(std::int16_t(std::sin(i*440.*6.28318530718/48000)*1500));
    data.parts[0].audio=pcm;data.parts[0].sample.frames=2400;data.parts[0].sample.end=2399;data.parts[0].gain=0.25;
    data.events={{0,0,1,INFINITY,1}};return data;
}
}
int main() {
    try {
        PatternAudioPlayer player;std::string error;
        check(!player.isPlaying() && player.currentStep()==-1,"New backend must be stopped");
        for(int repeat=0;repeat<3;++repeat) {
            check(player.play(preview(),true,error),error.c_str());
            check(player.isPlaying(),"Audio engine did not run");
            bool advanced=false;
            for(int i=0;i<30 && !advanced;++i) {std::this_thread::sleep_for(std::chrono::milliseconds(10));advanced=player.currentStep()>0;}
            check(advanced,"Device callback did not advance the playback clock");
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            check(player.isPlaying(),"Loop ended unexpectedly");
            player.stop();check(!player.isPlaying() && player.currentStep()==-1,"Stop did not release playback");
        }
        check(player.play(preview(),false,error),error.c_str());
        for(int i=0;i<100 && player.isPlaying();++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        check(!player.isPlaying() && player.currentStep()==-1,"Finite playback did not finish");player.stop();player.stop();
        check(player.play(preview(),true,error),error.c_str());
        check(player.play(preview(),false,error),error.c_str());
        player.stop();
        // Live updates: swapped in by the callback, retired data freed here;
        // the clock keeps running, also through a burst of updates.
        check(!player.update(preview(),error),"Update without playback must be refused");
        check(player.play(preview(),true,error) && player.current(),error.c_str());
        for(int i=0;i<30 && player.currentStep()<1;++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        const int before=player.currentStep();
        for(int i=0;i<200;++i) {check(player.update(preview(),error),error.c_str());if(i%20==0) std::this_thread::sleep_for(std::chrono::milliseconds(5));}
        check(player.isPlaying() && player.currentStep()>=0,"Playback must survive a burst of updates");
        bool moved=false;
        for(int i=0;i<60 && !moved;++i) {std::this_thread::sleep_for(std::chrono::milliseconds(10));moved=player.currentStep()!=before;}
        check(moved,"The clock must keep advancing after updates");
        auto bad=preview();bad.events[0].part=esx::patternPlaybackParts;
        check(!player.update(std::move(bad),error) && player.isPlaying(),"Invalid data must be refused without stopping playback");
        player.stop();check(!player.current(),"Stop must release the posted data");
        std::cout<<"Native audio device: start, clock, 3 loops/stops, completion, restart, replacement and live updates passed\n";return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
