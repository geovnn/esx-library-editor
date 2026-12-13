#pragma once
#include "pattern_playback.hpp"

namespace esx {
struct SongPlayhead {int song=-1,position=-1,pattern=-1,step=-1;};
// Prepared immutable chain. Links may return to an earlier song; preparation
// visits each song once. Snapshots share PCM and repeated pattern settings.
struct SongPlayback {
    struct Segment {
        std::shared_ptr<const PatternPlayback> audio;
        int firstStep=0;
        double frames=0,start=0;
    };
    struct Position {
        int song=0,position=0,pattern=0,next=-1;
        double start=0,frames=0;
        std::vector<Segment> segments;
    };
    int rate=48000,cycle=-1;
    double frames=0;
    std::vector<Position> positions;
    static SongPlayback prepare(const Document& doc,int song,int rate=48000,double tube=0);
    SongPlayhead at(std::uint64_t frame,bool loop=false) const noexcept;
};
class SongRenderer {
    SongPlayback data_;
    PatternRenderer renderer_;
    int position_=0,segment_=0;
    double boundary_=0,until_=0;
    bool loop_=false,ended_=false;
    void advance() noexcept;
public:
    explicit SongRenderer(SongPlayback data,bool loop=false);
    void render(float* left,float* right,std::size_t count) noexcept;
    bool finished() const noexcept {return ended_;}
    std::uint64_t frame() const noexcept {return renderer_.frame();}
    SongPlayhead cursor() const noexcept;
};
}
