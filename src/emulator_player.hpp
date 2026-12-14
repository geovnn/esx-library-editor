#pragma once
#include "esx.hpp"
#include <wx/event.h>
#include <wx/timer.h>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Experimental external backend. All methods and notifications use the UI
// thread. The Rust helper owns emulation and audio, isolated from the editor.
class EmulatorPlayer final : public wxEvtHandler {
public:
    enum class State {Stopped,Loading,Playing,Failed};
    struct Config {std::filesystem::path helper,root;};
    explicit EmulatorPlayer(Config config=defaults());
    ~EmulatorPlayer();
    static Config defaults();
    std::string unavailableReason() const;
    bool play(const esx::Document& doc,int index,bool song,bool loop,double tube,std::string& error);
    void stop();
    State state() const {return state_;}
    std::optional<std::string> status() const;
    const std::string& lastError() const {return error_;}
    void onChange(std::function<void(State,const std::string&)> callback) {changed_=std::move(callback);}
private:
    struct Run;
    Config config_;
    wxTimer timer_{this};
    std::vector<std::unique_ptr<Run>> runs_;
    Run* active_=nullptr;
    State state_=State::Stopped;
    std::string message_,error_;
    std::function<void(State,const std::string&)> changed_;
    void change(State state,const std::string& message);
    void drain(Run& run);
    void line(Run& run,const std::string& value);
    void fail(const std::string& reason);
    void poll(wxTimerEvent&);
    void ended(class wxProcessEvent& event);
};
