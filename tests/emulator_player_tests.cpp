#include "emulator_player.hpp"
#include <wx/wx.h>
#include <wx/filename.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>
namespace {
using Clock=std::chrono::steady_clock;
int checks=0;
void check(bool value,const char* why) {++checks;if(!value) throw std::runtime_error(why);}
template<class F> void wait(F condition,int ms=3000) {
    const auto start=Clock::now();while(!condition() && Clock::now()-start<std::chrono::milliseconds(ms)) {wxTheApp->Yield();std::this_thread::sleep_for(std::chrono::milliseconds(10));}
    check(condition(),"Timed out waiting for process event");
}
class TestApp final:public wxApp {
    int result_=0;wxFrame* frame_=nullptr;
    void run() {
        auto temp=wxFileName::CreateTempFileName("emulator-player-test-");wxRemoveFile(temp);wxFileName::Mkdir(temp,0700);
        const auto root=std::filesystem::u8path(temp.utf8_string());
        struct Cleanup {std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove_all(p,e);}} cleanup{root};
        for(const auto* name:{"firmware/factory/sd/raw/esx1sd_bfs_512k.bin","firmware/factory/sd/raw/esx1sd_bds_1m_raw.bin","firmware/factory/sd/ESX0103N.BSS","firmware/factory/sd/ESX0102D.BDS","emu-sx/keymap.json"}) {auto p=root/name;std::filesystem::create_directories(p.parent_path());std::ofstream(p)<<"test asset";}
        auto doc=esx::Document::blank(esx::LibraryFormat::Esx1Sd);doc.renamePattern(0,"UNSAVED");doc.setGlobalParameter(esx::GlobalParameter::MidiClock,2);auto before=doc.serialize();
        EmulatorPlayer::Config config{std::filesystem::u8path(argv[1].utf8_string()),root};
        EmulatorPlayer player(config);std::string error;
        check(player.unavailableReason().empty(),"Fake fixture missing");check(!player.status(),"New player must be stopped");
        check(player.play(doc,0,false,true,0,error),error.c_str());check(player.state()==EmulatorPlayer::State::Loading,"Start must return asynchronously while loading");
        wait([&]{return player.state()==EmulatorPlayer::State::Playing;});check(player.status()->find("UNSAVED")!=std::string::npos,"Snapshot must include unsaved edits");
        check(doc.serialize()==before && doc.isModified(),"Playback must not alter document or dirty state");
        const auto firstStatus=*player.status();const auto pid=firstStatus.substr(firstStatus.find("pid="));
        player.stop();check(!player.status() && player.state()==EmulatorPlayer::State::Stopped,"Stop must reset immediately");
        check(!player.refresh(doc,0,error),"Stopped preview must not restart on a document refresh");
        check(player.play(doc,0,false,true,0,error),error.c_str());wait([&]{return player.state()==EmulatorPlayer::State::Playing;});
        check(player.status()->find(pid)!=std::string::npos,"Repeated Play must reuse the child session");
        check(player.refresh(doc,0,error) && player.state()==EmulatorPlayer::State::Playing,"Unchanged document must not reload the preview");
        doc.renamePattern(0,"FIRST");check(player.refresh(doc,0,error),error.c_str());
        doc.renamePattern(0,"LATEST");check(player.refresh(doc,0,error),error.c_str());
        check(player.state()==EmulatorPlayer::State::Loading,"Edits queue an asynchronous refresh");
        wait([&]{return player.state()==EmulatorPlayer::State::Playing && player.status()->find("LATEST")!=std::string::npos;});
        check(player.status()->find(pid)!=std::string::npos,"Edited snapshots reuse the helper process");
        const auto edited=doc.serialize();check(doc.undo() && player.refresh(doc,0,error),"Undo must refresh the preview");
        wait([&]{return player.state()==EmulatorPlayer::State::Playing && player.status()->find("FIRST")!=std::string::npos;});
        check(doc.redo() && player.refresh(doc,0,error),"Redo must refresh the preview");
        wait([&]{return player.state()==EmulatorPlayer::State::Playing && player.status()->find("LATEST")!=std::string::npos;});
        check(doc.serialize()==edited,"Refresh must preserve PCM, document bytes and history");
        doc.renamePattern(0,"CANCEL");check(player.refresh(doc,0,error),error.c_str());player.stop();
        for(int i=0;i<40;++i) {Yield();std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        check(player.state()==EmulatorPlayer::State::Stopped,"Stop cancels queued edits and ignores late status");
        // Rapid replacement: late status must not stop the newest request.
        for(int i=0;i<5;++i) check(player.play(doc,0,false,true,0,error),error.c_str());
        wait([&]{return player.state()==EmulatorPlayer::State::Playing;});
        for(int i=0;i<30;++i) {Yield();std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        check(player.state()==EmulatorPlayer::State::Playing,"Retired process exit stopped current playback");player.close();
        for(int index:{1,2,3}) {
            check(player.play(doc,index,false,true,0,error),error.c_str());wait([&]{return player.state()==EmulatorPlayer::State::Failed;});
            check(!player.lastError().empty() && !player.status(),"Child error/version/crash must be visible and stopped");
        }
        check(player.play(doc,5,false,true,0,error),error.c_str());wait([&]{return player.state()==EmulatorPlayer::State::Stopped;});check(player.lastError().empty(),"Natural completion must not become an error");
        check(player.play(doc,4,false,true,0,error),error.c_str());const auto start=Clock::now();player.stop();check(Clock::now()-start<std::chrono::milliseconds(100),"Cancel must not block UI on child");
        for(int i=0;i<150;++i) {Yield();std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        check(player.state()==EmulatorPlayer::State::Stopped,"Uncooperative child must be killed without an error dialog");
        player.close();
        check(player.play(doc,6,false,true,0,error),error.c_str());player.stop();
        check(player.play(doc,0,false,true,0,error),error.c_str());
        wait([&]{return player.state()==EmulatorPlayer::State::Playing;});
        check(player.status()->find("CANCEL")!=std::string::npos,"Immediate replay after cancelling boot must not wait on a superseded acknowledgement");
        player.close();
        check(!player.play(doc,256,false,true,0,error) && !error.empty(),"Invalid pattern index must be refused");
        EmulatorPlayer unavailable({root/"missing-helper",root});check(!unavailable.play(doc,0,false,true,0,error),"Missing dependency must fail before playback");
        {EmulatorPlayer closing(config);check(closing.play(doc,4,false,true,0,error),error.c_str());} // destruction while booting
        for(int i=0;i<10;++i) {Yield();std::this_thread::sleep_for(std::chrono::milliseconds(10));}
        player.close();
        wait([&]{std::ifstream log(root/"fake-sessions.txt");std::string line;while(std::getline(log,line)) if(std::filesystem::exists(line)) return false;return true;});
        std::cout<<checks<<" emulator process checks passed: snapshot, lifecycle, replacement, cancellation, errors and completion\n";
    }
public:
    bool OnInit() override {
        if(argc!=2) {std::cerr<<"Usage: emulator-player-tests fake-helper\n";return false;}
        frame_=new wxFrame(nullptr,wxID_ANY,"Emulator process tests");frame_->Show();CallAfter([this]{try{run();}catch(const std::exception& e){std::cerr<<e.what()<<'\n';result_=1;}frame_->Destroy();});return true;
    }
    int OnRun() override {wxApp::OnRun();return result_;}
};
}
wxIMPLEMENT_APP(TestApp);
