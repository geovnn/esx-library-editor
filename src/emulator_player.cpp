#include "emulator_player.hpp"
#include <cmath>
#include <wx/process.h>
#include <wx/filename.h>
#include <wx/stream.h>
#include <wx/utils.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>

#ifndef ESX_EMULATOR_HELPER
#define ESX_EMULATOR_HELPER ""
#endif
#ifndef ESX_EMULATOR_ROOT
#define ESX_EMULATOR_ROOT ""
#endif
namespace {
using Clock=std::chrono::steady_clock;
wxString utf8(const std::filesystem::path& path) {return wxString::FromUTF8(path.u8string());}
void removeSession(const std::filesystem::path& path) {std::error_code ec;std::filesystem::remove_all(path,ec);}
}
struct EmulatorPlayer::Run {
    wxProcess* process=nullptr;
    long pid=0;
    std::filesystem::path directory;
    std::string input,diagnostics;
    bool stopping=false,finished=false;
    Clock::time_point started=Clock::now(),stopped;
};
EmulatorPlayer::Config EmulatorPlayer::defaults() {
    return {std::filesystem::u8path(ESX_EMULATOR_HELPER),std::filesystem::u8path(ESX_EMULATOR_ROOT)};
}
EmulatorPlayer::EmulatorPlayer(Config config):config_(std::move(config)) {
    Bind(wxEVT_TIMER,&EmulatorPlayer::poll,this);
    Bind(wxEVT_END_PROCESS,&EmulatorPlayer::ended,this);
}
EmulatorPlayer::~EmulatorPlayer() {
    changed_={};stop();timer_.Stop();
    for(auto& run:runs_) {
        run->process->Detach();
        wxProcess::Kill(run->pid,wxSIGKILL,wxKILL_CHILDREN);
        // wxProcess deletes itself when its detached termination event arrives.
        removeSession(run->directory);
    }
}
std::string EmulatorPlayer::unavailableReason() const {
    if(config_.helper.empty() || !std::filesystem::is_regular_file(config_.helper)) return "Helper dell'emulatore non disponibile. Compila il bridge dello spike.";
    for(const auto* name:{"raw/esx1sd_bfs_512k.bin","raw/esx1sd_bds_1m_raw.bin","ESX0103N.BSS","ESX0102D.BDS"})
        if(!std::filesystem::is_regular_file(config_.root/"firmware/factory/sd"/name)) return "Firmware stock SD non disponibile nella directory dello spike.";
    if(!std::filesystem::is_regular_file(config_.root/"emu-sx/keymap.json")) return "Mappa dei tasti dell'emulatore non disponibile.";
    return {};
}
void EmulatorPlayer::change(State state,const std::string& message) {
    const bool notify=state!=state_ || message!=message_;state_=state;message_=message;
    if(notify && changed_) changed_(state,message);
}
std::optional<std::string> EmulatorPlayer::status() const {
    if(state_==State::Loading) return "Avvio emulatore…";
    if(state_==State::Playing) return "Emulatore · "+message_;
    return {};
}
void EmulatorPlayer::stop() {
    if(active_) {
        auto& run=*active_;active_=nullptr;run.stopping=true;run.stopped=Clock::now();
        // Close stdin: EOF cancels even a boot or an encoder selection.
        run.process->CloseOutput();
    }
    change(State::Stopped,"");
}
void EmulatorPlayer::fail(const std::string& reason) {
    stop();error_=reason;change(State::Failed,reason);
}
bool EmulatorPlayer::play(const esx::Document& doc,int index,bool song,bool loop,double tube,std::string& error) {
    stop();error_.clear();error=unavailableReason();if(!error.empty()) return false;
    if(index<0 || index>=(song?int(doc.songs().size()):int(doc.patterns().size()))) {error="Selezione da ascoltare non valida.";return false;}
    auto run=std::make_unique<Run>();
    try {
        auto temp=wxFileName::CreateTempFileName("open-electribe-emulator-");
        if(temp.empty()) throw std::runtime_error("Impossibile creare la sessione temporanea dell'emulatore.");
        wxRemoveFile(temp);if(!wxFileName::Mkdir(temp,0700)) throw std::runtime_error("Impossibile creare la directory della sessione.");
        run->directory=std::filesystem::u8path(temp.utf8_string());
        auto snapshot=doc;snapshot.setGlobalParameter(esx::GlobalParameter::MidiClock,0);
        auto bytes=snapshot.serialize();const auto path=run->directory/"preview.esx";
        std::ofstream file(path,std::ios::binary);file.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));file.close();
        if(!file) throw std::runtime_error("Impossibile scrivere la copia temporanea ESX.");
        double duration=0;
        if(!song && !loop) {
            const auto& pattern=snapshot.patterns()[std::size_t(index)];
            static constexpr double divisions[]={4,8,3,6};
            if(!std::isfinite(pattern.tempo) || pattern.tempo<20 || pattern.tempo>300 || pattern.bars<1 || pattern.bars>8 || pattern.lastStep<1 || pattern.lastStep>16 || pattern.beat<0 || pattern.beat>3)
                throw std::runtime_error("Tempo o lunghezza del pattern non validi.");
            duration=60./pattern.tempo/divisions[pattern.beat]*pattern.bars*pattern.lastStep;
        }
        const std::vector<wxString> args={utf8(config_.helper),"--root",utf8(config_.root),"--session",temp,"--esx",utf8(path),"--mode",song?"song":"pattern","--index",std::to_string(index),"--loop",loop?"1":"0","--duration",wxString::FromUTF8(std::to_string(duration)),"--tube",wxString::FromUTF8(std::to_string(std::clamp(tube,0.,1.))),"--volume","0.65"};
        std::vector<std::wstring> wide;for(const auto& arg:args) wide.push_back(arg.ToStdWstring());
        std::vector<const wchar_t*> argv;for(const auto& arg:wide) argv.push_back(arg.c_str());argv.push_back(nullptr);
        run->process=new wxProcess(this);run->process->Redirect();
        run->pid=wxExecute(argv.data(),wxEXEC_ASYNC|wxEXEC_MAKE_GROUP_LEADER,run->process);
        if(run->pid<=0) {delete run->process;run->process=nullptr;throw std::runtime_error("Impossibile avviare il processo dell'emulatore.");}
        active_=run.get();runs_.push_back(std::move(run));change(State::Loading,"Avvio emulatore");timer_.Start(30);return true;
    } catch(const std::exception& e) {if(run) removeSession(run->directory);error=e.what();return false;}
}
void EmulatorPlayer::line(Run& run,const std::string& value) {
    if(active_!=&run || run.stopping) return;
    std::istringstream input(value);std::string magic,version,state,message;
    std::getline(input,magic,'\t');std::getline(input,version,'\t');std::getline(input,state,'\t');std::getline(input,message,'\t');
    if(magic!="ESXEMU" || version!="1") {fail("Risposta del bridge non valida o versione incompatibile.");return;}
    if(state=="ERROR") {fail(message.empty()?"Errore dell'emulatore.":message);return;}
    if(state=="LOADING" || state=="READY") change(State::Loading,message);
    else if(state=="PLAYING") change(State::Playing,message);
    else if(state=="FINISHED") {run.finished=true;change(State::Stopped,"");}
    else if(state=="STOPPED") {if(!run.finished) fail("L'emulatore si è fermato prima della fine del playback.");}
    else fail("Stato del bridge non riconosciuto.");
}
void EmulatorPlayer::drain(Run& run) {
    char chunk[1024];std::size_t budget=65536;
    while(run.process->IsInputAvailable() && budget) {
        auto* stream=run.process->GetInputStream();stream->Read(chunk,std::min(sizeof(chunk),budget));const auto n=stream->LastRead();if(!n) break;budget-=n;run.input.append(chunk,n);
        std::size_t end=0;while((end=run.input.find('\n'))!=std::string::npos) {auto value=run.input.substr(0,end);run.input.erase(0,end+1);line(run,value);}
        if(run.input.size()>8192) {run.input.clear();if(active_==&run) fail("Risposta del bridge troppo lunga.");}
    }
    budget=16384;
    while(run.process->IsErrorAvailable() && budget) {
        auto* stream=run.process->GetErrorStream();stream->Read(chunk,std::min(sizeof(chunk),budget));const auto n=stream->LastRead();if(!n) break;budget-=n;run.diagnostics.append(chunk,n);if(run.diagnostics.size()>4096) run.diagnostics.erase(0,run.diagnostics.size()-4096);
    }
}
void EmulatorPlayer::poll(wxTimerEvent&) {
    for(auto& run:runs_) {
        drain(*run);
        if(run->stopping && Clock::now()-run->stopped>std::chrono::milliseconds(750)) wxProcess::Kill(run->pid,wxSIGKILL,wxKILL_CHILDREN);
    }
    if(active_ && state_==State::Loading && Clock::now()-active_->started>std::chrono::seconds(70)) fail("Tempo di avvio dell'emulatore scaduto.");
}
void EmulatorPlayer::ended(wxProcessEvent& event) {
    auto it=std::find_if(runs_.begin(),runs_.end(),[&](const auto& run){return run->pid==event.GetPid();});if(it==runs_.end()) return;
    auto& run=**it;drain(run);
    if(active_==&run) {
        active_=nullptr;
        if(!run.finished) {error_="Processo emulatore terminato inatteso (codice "+std::to_string(event.GetExitCode())+"). "+run.diagnostics;change(State::Failed,error_);}
        else change(State::Stopped,"");
    }
    delete run.process;removeSession(run.directory);runs_.erase(it);if(runs_.empty()) timer_.Stop();
}
