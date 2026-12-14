#include "emulator_player.hpp"
#include <cmath>
#include <wx/process.h>
#include <wx/filename.h>
#include <wx/stream.h>
#include <wx/utils.h>
#include <algorithm>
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
    std::vector<std::filesystem::path> snapshots;
    std::string input,diagnostics;
    bool stopping=false,finished=false,awaitingStop=false,waiting=false;
    std::uint64_t sent=0;
    Clock::time_point started=Clock::now(),stopped;
};
struct EmulatorPlayer::Request {
    std::shared_ptr<const std::vector<std::uint8_t>> bytes;
    std::uint64_t id;
    int index;
    bool song,loop,sync;
    double tube,duration;
};
EmulatorPlayer::Config EmulatorPlayer::defaults() {
    return {std::filesystem::u8path(ESX_EMULATOR_HELPER),std::filesystem::u8path(ESX_EMULATOR_ROOT)};
}
EmulatorPlayer::EmulatorPlayer(Config config):config_(std::move(config)) {
    Bind(wxEVT_TIMER,&EmulatorPlayer::poll,this);Bind(wxEVT_END_PROCESS,&EmulatorPlayer::ended,this);
}
EmulatorPlayer::~EmulatorPlayer() {
    changed_={};close();timer_.Stop();
    for(auto& run:runs_) {
        run->process->Detach();wxProcess::Kill(run->pid,wxSIGKILL,wxKILL_CHILDREN);
        removeSession(run->directory); // Detached wxProcess deletes itself on termination.
    }
}
std::string EmulatorPlayer::unavailableReason() const {
    if(config_.helper.empty() || !std::filesystem::is_regular_file(config_.helper)) return "Helper dell'emulatore non disponibile. Compila emulator/bridge.";
    for(const auto* name:{"raw/esx1sd_bfs_512k.bin","raw/esx1sd_bds_1m_raw.bin","ESX0103N.BSS","ESX0102D.BDS"})
        if(!std::filesystem::is_regular_file(config_.root/"firmware/factory/sd"/name)) return "Firmware stock SD non disponibile.";
    if(!std::filesystem::is_regular_file(config_.root/"emu-sx/keymap.json")) return "Mappa dei tasti dell'emulatore non disponibile.";
    return {};
}
void EmulatorPlayer::change(State state,const std::string& message) {
    const bool notify=state!=state_ || message!=message_;state_=state;message_=message;
    if(notify && changed_) changed_(state,message);
}
std::optional<std::string> EmulatorPlayer::status() const {
    if(state_==State::Loading) return "Sincronizzazione anteprima…";
    if(state_==State::Playing) return "Emulatore · "+message_;
    return {};
}
void EmulatorPlayer::command(const std::string& value) {
    if(!active_) return;
    auto* out=active_->process->GetOutputStream();out->Write(value.data(),value.size());
    if(!out->IsOk()) throw std::runtime_error("Comunicazione con l'emulatore interrotta.");
}
void EmulatorPlayer::stop() {
    queued_.reset();
    if(active_ && (state_==State::Playing || state_==State::Loading)) {
        try {command("STOP\t"+std::to_string(++request_)+"\n");active_->awaitingStop=true;active_->waiting=true;active_->sent=request_;active_->stopped=Clock::now();active_->started=active_->stopped;}
        catch(...) {close();}
    }
    change(State::Stopped,"");
}
void EmulatorPlayer::close() {
    queued_.reset();desiredBytes_.reset();++request_;
    if(active_) {
        auto& run=*active_;active_=nullptr;run.stopping=true;run.stopped=Clock::now();run.process->CloseOutput();
    }
    change(State::Stopped,"");
}
void EmulatorPlayer::fail(const std::string& reason) {close();error_=reason;change(State::Failed,reason);}
bool EmulatorPlayer::play(const esx::Document& doc,int index,bool song,bool loop,double tube,std::string& error) {
    return submit(doc,index,song,loop,tube,false,error);
}
bool EmulatorPlayer::refresh(const esx::Document& doc,double tube,std::string& error) {
    return update(doc,index_,song_,tube,error);
}
bool EmulatorPlayer::update(const esx::Document& doc,int index,bool song,double tube,std::string& error) {
    error.clear();if(state_!=State::Loading && state_!=State::Playing) return false;
    return submit(doc,index,song,loop_,tube,true,error);
}
bool EmulatorPlayer::submit(const esx::Document& doc,int index,bool song,bool loop,double tube,bool debounce,std::string& error) {
    error.clear();
    try {
        if(index<0 || index>=(song?int(doc.songs().size()):int(doc.patterns().size()))) throw std::runtime_error("Selezione da ascoltare non valida.");
        if(!std::isfinite(tube) || !std::isfinite(config_.volume) || config_.volume<0 || config_.volume>1) throw std::runtime_error("Livello di ascolto non valido.");
        auto reason=unavailableReason();if(!reason.empty()) throw std::runtime_error(reason);
        auto snapshot=doc;snapshot.setGlobalParameter(esx::GlobalParameter::MidiClock,0);
        auto bytes=std::make_shared<const std::vector<std::uint8_t>>(snapshot.serialize());tube=std::clamp(tube,0.,1.);
        if(debounce && desiredBytes_ && *bytes==*desiredBytes_ && index==index_ && song==song_ && tube==tube_) return true;
        double duration=0;
        if(!song && !loop) {
            const auto& pattern=snapshot.patterns()[std::size_t(index)];static constexpr double divisions[]={4,8,3,6};
            if(!std::isfinite(pattern.tempo) || pattern.tempo<20 || pattern.tempo>300 || pattern.bars<1 || pattern.bars>8 || pattern.lastStep<1 || pattern.lastStep>16 || pattern.beat<0 || pattern.beat>3) throw std::runtime_error("Tempo o lunghezza del pattern non validi.");
            duration=60./pattern.tempo/divisions[pattern.beat]*pattern.bars*pattern.lastStep;
        }
        desiredBytes_=bytes;index_=index;song_=song;loop_=loop;tube_=tube;error_.clear();
        queued_=std::make_unique<Request>(Request{bytes,++request_,index,song,loop,debounce,tube,duration});
        due_=Clock::now()+std::chrono::milliseconds(debounce?250:0);
        change(State::Loading,"Aggiornamento anteprima");timer_.Start(30);
        if(!debounce && !active_) dispatch();return true;
    } catch(const std::exception& e) {error=e.what();if(active_) fail(error);return false;}
}
void EmulatorPlayer::dispatch() {
    auto request=std::move(queued_);if(!request) return;
    std::unique_ptr<Run> fresh;
    try {
        if(!active_) {
            fresh=std::make_unique<Run>();auto temp=wxFileName::CreateTempFileName("open-electribe-emulator-");
            if(temp.empty()) throw std::runtime_error("Impossibile creare la sessione dell'emulatore.");
            wxRemoveFile(temp);if(!wxFileName::Mkdir(temp,0700)) throw std::runtime_error("Impossibile creare la directory della sessione.");
            fresh->directory=std::filesystem::u8path(temp.utf8_string());
        }
        auto& run=active_?*active_:*fresh;run.finished=false;run.awaitingStop=false;run.started=Clock::now();run.waiting=true;run.sent=request->id;
        const auto filename="preview-"+std::to_string(request->id)+".esx";const auto path=run.directory/filename;
        std::ofstream file(path,std::ios::binary);file.write(reinterpret_cast<const char*>(request->bytes->data()),std::streamsize(request->bytes->size()));file.close();
        if(!file) throw std::runtime_error("Impossibile scrivere la copia temporanea ESX.");
        run.snapshots.push_back(path);
        // Bound disk use even if the child stops responding. Superseded requests
        // may fail to read an expired file; their status cannot affect the UI.
        while(run.snapshots.size()>2) {std::error_code ec;std::filesystem::remove(run.snapshots.front(),ec);run.snapshots.erase(run.snapshots.begin());}
        if(active_) {
            command(std::string(request->sync?"SYNC\t":"PLAY\t")+std::to_string(request->id)+"\t"+(request->song?"song":"pattern")+"\t"+std::to_string(request->index)+"\t"+(request->loop?"1":"0")+"\t"+std::to_string(request->duration)+"\t"+std::to_string(request->tube)+"\t"+filename+"\n");
        } else {
            const std::vector<wxString> args={utf8(config_.helper),"--root",utf8(config_.root),"--session",utf8(run.directory),"--esx",utf8(path),"--mode",request->song?"song":"pattern","--index",std::to_string(request->index),"--loop",request->loop?"1":"0","--duration",std::to_string(request->duration),"--tube",std::to_string(request->tube),"--volume",std::to_string(config_.volume),"--request",std::to_string(request->id)};
            std::vector<std::wstring> wide;for(const auto& arg:args) wide.push_back(arg.ToStdWstring());
            std::vector<const wchar_t*> argv;for(const auto& arg:wide) argv.push_back(arg.c_str());argv.push_back(nullptr);
            run.process=new wxProcess(this);run.process->Redirect();run.pid=wxExecute(argv.data(),wxEXEC_ASYNC|wxEXEC_MAKE_GROUP_LEADER,run.process);
            if(run.pid<=0) {delete run.process;run.process=nullptr;throw std::runtime_error("Impossibile avviare l'emulatore.");}
            active_=fresh.get();runs_.push_back(std::move(fresh));
        }
    } catch(...) {if(fresh) removeSession(fresh->directory);throw;}
}
void EmulatorPlayer::line(Run& run,const std::string& value) {
    if(active_!=&run || run.stopping) return;
    std::istringstream input(value);std::string magic,version,id,state,message;
    std::getline(input,magic,'\t');std::getline(input,version,'\t');std::getline(input,id,'\t');std::getline(input,state,'\t');std::getline(input,message,'\t');
    if(magic!="ESXEMU" || version!="3") {fail("Risposta del bridge non valida o versione incompatibile.");return;}
    if(id==std::to_string(run.sent)) {run.waiting=false;if(state=="STOPPED") run.awaitingStop=false;}
    if(id!=std::to_string(request_)) return; // A late boot/finish cannot replace a newer audition.
    if(state=="ERROR") {fail(message.empty()?"Errore dell'emulatore.":message);return;}
    if(state=="LOADING" || state=="READY") change(State::Loading,message);
    else if(state=="PLAYING" || state=="SYNCED") change(State::Playing,message);
    else if(state=="FINISHED") {run.finished=true;change(State::Stopped,"");}
    else if(state=="STOPPED") {run.awaitingStop=false;if(state_!=State::Stopped) fail("L'emulatore si è fermato prima della fine del playback.");}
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
    try {if(queued_ && (!active_ || !active_->waiting) && Clock::now()>=due_) dispatch();}
    catch(const std::exception& e) {fail(e.what());}
    for(auto& run:runs_) {
        drain(*run);if(active_==run.get() && run->awaitingStop && Clock::now()-run->stopped>std::chrono::milliseconds(750)) {close();wxProcess::Kill(run->pid,wxSIGKILL,wxKILL_CHILDREN);}
        if(run->stopping && Clock::now()-run->stopped>std::chrono::milliseconds(750)) wxProcess::Kill(run->pid,wxSIGKILL,wxKILL_CHILDREN);
    }
    if(active_ && (active_->waiting || (state_==State::Loading && !queued_)) && Clock::now()-active_->started>std::chrono::seconds(70)) fail("Tempo di avvio dell'emulatore scaduto.");
}
void EmulatorPlayer::ended(wxProcessEvent& event) {
    auto it=std::find_if(runs_.begin(),runs_.end(),[&](const auto& run){return run->pid==event.GetPid();});if(it==runs_.end()) return;
    auto& run=**it;drain(run);
    if(active_==&run) {active_=nullptr;if(!run.finished || queued_) fail("Processo emulatore terminato inatteso (codice "+std::to_string(event.GetExitCode())+"). "+run.diagnostics);else change(State::Stopped,"");}
    delete run.process;removeSession(run.directory);runs_.erase(it);if(runs_.empty() && !queued_) timer_.Stop();
}
