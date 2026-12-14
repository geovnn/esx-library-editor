#pragma once
#include "esx.hpp"
#include <wx/event.h>
#include <wx/timer.h>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// UI-thread controller. The external process owns firmware, emulation and audio.
class EmulatorPlayer final : public wxEvtHandler {
public:
    enum class State {Stopped,Loading,Playing,Failed};
    struct Config {std::filesystem::path helper,root;double volume=0.65;};
    explicit EmulatorPlayer(Config config=defaults());
    ~EmulatorPlayer();
    static Config defaults();
    std::string unavailableReason() const;
    bool play(const esx::Document& doc,int index,bool song,bool loop,double tube,std::string& error);
    bool update(const esx::Document& doc,int index,bool song,double tube,std::string& error);
    bool refresh(const esx::Document& doc,double tube,std::string& error);
    void stop(); // Pause the private machine; retain it for the next audition.
    void close(); // Release the private session (backend/document/window changes).
    State state() const {return state_;}
    std::optional<std::string> status() const;
    const std::string& lastError() const {return error_;}
    void onChange(std::function<void(State,const std::string&)> callback) {changed_=std::move(callback);}
private:
    struct Run;
    struct Request;
    Config config_;
    wxTimer timer_{this};
    std::vector<std::unique_ptr<Run>> runs_;
    Run* active_=nullptr;
    std::unique_ptr<Request> queued_;
    std::shared_ptr<const std::vector<std::uint8_t>> desiredBytes_;
    std::chrono::steady_clock::time_point due_;
    std::uint64_t request_=0;
    int index_=0;
    bool song_=false,loop_=false;
    double tube_=0;
    State state_=State::Stopped;
    std::string message_,error_;
    std::function<void(State,const std::string&)> changed_;
    bool submit(const esx::Document& doc,int index,bool song,bool loop,double tube,bool debounce,std::string& error);
    void dispatch();
    void command(const std::string& value);
    void change(State state,const std::string& message);
    void drain(Run& run);
    void line(Run& run,const std::string& value);
    void fail(const std::string& reason);
    void poll(wxTimerEvent&);
    void ended(class wxProcessEvent& event);
};
