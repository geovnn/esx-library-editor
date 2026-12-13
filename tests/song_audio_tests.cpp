#include "audio.hpp"
#include "song_playback.hpp"
#include <chrono>
#include <cmath>
#include <iostream>
#include <thread>
namespace {
void check(bool value,const char* why) {if(!value) throw std::runtime_error(why);}
esx::SongPlayback preview() {
    esx::PatternPlayback pattern;pattern.rate=48000;pattern.stepFrames=1200;pattern.cycleFrames=4800;pattern.lastStep=4;
    auto pcm=std::make_shared<esx::WavAudio>();pcm->rate=48000;
    for(int i=0;i<4800;++i) pcm->pcm.push_back(std::int16_t(std::sin(i*440.*6.28318530718/48000)*1500));
    pattern.parts[0].audio=pcm;pattern.parts[0].sample.frames=4800;pattern.parts[0].sample.end=4799;pattern.parts[0].gain=0.25;
    pattern.events={{0,0,1,INFINITY,1}};
    esx::SongPlayback song;song.frames=9600;
    song.positions={{0,0,0,1,0,4800,{{std::make_shared<const esx::PatternPlayback>(pattern),0,4800,0}}},
                    {1,0,1,-1,4800,4800,{{std::make_shared<const esx::PatternPlayback>(pattern),0,4800,0}}}};
    return song;
}
}
int main() {try {
    SongAudioPlayer player;std::string error;check(player.current().song==-1,"No cursor before play");
    for(int run=0;run<3;++run) {
        check(player.play(preview(),false,error),error.c_str());bool linked=false;
        for(int i=0;i<150 && player.isPlaying();++i) {linked|=player.current().song==1;std::this_thread::sleep_for(std::chrono::milliseconds(5));}
        check(linked,"Device cursor did not cross the Song link");check(!player.isPlaying() && player.current().song==-1,"Finite chain did not finish");player.stop();
    }
    check(player.play(preview(),true,error),error.c_str());std::this_thread::sleep_for(std::chrono::milliseconds(450));
    check(player.isPlaying() && player.current().step>=0,"User loop ended early");player.stop();
    auto cyclic=preview();cyclic.cycle=1;cyclic.positions[1].next=1;
    check(player.play(cyclic,false,error),error.c_str());std::this_thread::sleep_for(std::chrono::milliseconds(350));
    check(player.isPlaying() && player.current().song==1,"Next Song cycle with prefix failed");
    check(player.play(preview(),false,error),error.c_str());player.stop();player.stop();check(!player.isPlaying(),"Stop releases device");
    auto bad=preview();bad.positions[0].next=10;check(!player.play(std::move(bad),false,error) && !player.isPlaying(),"Malformed Song graph must fail before audio callback");
    std::cout<<"Native Song audio: clock, links, 3 completions/restarts, Loop, cyclic chain, stop and invalid graph passed\n";return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
